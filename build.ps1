param(
    [switch]$Tests,
    [switch]$NativeOnly
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$outputRoot = Join-Path $repositoryRoot 'bin'

function Resolve-BuildTool {
    param([string]$Name, [string[]]$FallbackPaths)

    $command = Get-Command $Name -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    foreach ($path in $FallbackPaths) {
        if (Test-Path -LiteralPath $path) { return $path }
    }
    throw "Missing build tool: $Name"
}

function Invoke-NativeBuild {
    param(
        [string[]]$Sources,
        [string]$Output,
        [string[]]$Arguments
    )

    & $script:gpp $Sources @Arguments -o $Output
    if ($LASTEXITCODE -ne 0) {
        throw "Native build failed with exit code ${LASTEXITCODE}: $Output"
    }
}

$gpp = Resolve-BuildTool -Name 'g++' -FallbackPaths @(
    'C:\msys64\mingw64\bin\g++.exe',
    'C:\msys64\ucrt64\bin\g++.exe'
)
$toolDir = Split-Path -Parent $gpp
if ($toolDir -and ($env:PATH -notlike "*$toolDir*")) {
    $env:PATH = $toolDir + [IO.Path]::PathSeparator + $env:PATH
}

New-Item -ItemType Directory -Path $outputRoot -Force | Out-Null

if ($Tests) {
    foreach ($fixture in @(
        @{Name='monitor-backend-pipeline'; Sources=@('tests\monitor_backend_pipeline.cpp','native_capture\capture_pipeline.cpp')},
        @{Name='monitor-backend-target'; Sources=@('tests\monitor_backend_target.cpp','native_capture\monitor_target.cpp')}
    )) {
        Invoke-NativeBuild -Sources @($fixture.Sources | ForEach-Object {Join-Path $repositoryRoot $_}) -Output (Join-Path $outputRoot ($fixture.Name+'.exe')) -Arguments @(
            '-std=gnu++17', ('-I'+(Join-Path $repositoryRoot 'native_capture')), '-DUNICODE', '-D_UNICODE', '-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN',
            '-static', '-static-libgcc', '-static-libstdc++', '-luser32', '-lkernel32'
        )
    }
    $workflowTestSources = @(
        (Join-Path $repositoryRoot 'tests\native-workflow-tests.cpp'),
        (Join-Path $repositoryRoot 'native_editor\bmp_codec.cpp'),
        (Join-Path $repositoryRoot 'native_editor\image_document.cpp'),
        (Join-Path $repositoryRoot 'native_editor\annotation_renderer.cpp'),
        (Join-Path $repositoryRoot 'native_editor\mosaic_renderer.cpp'),
        (Join-Path $repositoryRoot 'native_editor\wic_png.cpp')
    )
    Invoke-NativeBuild -Sources $workflowTestSources -Output (Join-Path $outputRoot 'native-workflow-tests.exe') -Arguments @(
        '-std=gnu++17', ("-I" + (Join-Path $repositoryRoot 'native_editor')),
        '-DWIN32_LEAN_AND_MEAN', '-DNOMINMAX', '-D_WIN32_WINNT=0x0A00',
        '-DUNICODE', '-D_UNICODE', '-Wall', '-Wextra', '-static', '-static-libgcc', '-static-libstdc++',
        '-lgdi32', '-lgdiplus', '-lole32', '-lwindowscodecs'
    )
    $commandTestSources = @(
        (Join-Path $repositoryRoot 'tests\command-tests.cpp'),
        (Join-Path $repositoryRoot 'src\screenshot_settings.cpp'),
        (Join-Path $repositoryRoot 'src\capture_request_queue.cpp'),
        (Join-Path $repositoryRoot 'src\fullscreen_capture_adapter.cpp'),
        (Join-Path $repositoryRoot 'src\capture_paths.cpp'),
        (Join-Path $repositoryRoot 'src\process_util.cpp'),
        (Join-Path $repositoryRoot 'src\localization.cpp')
    )
    Invoke-NativeBuild -Sources $commandTestSources -Output (Join-Path $outputRoot 'command-tests.exe') -Arguments @(
        '-std=gnu++17', ("-I" + (Join-Path $repositoryRoot 'src')),
        '-DWIN32_LEAN_AND_MEAN', '-DNOMINMAX', '-DUNICODE', '-D_UNICODE',
        '-Wall', '-Wextra', '-static', '-static-libgcc', '-static-libstdc++', '-ladvapi32', '-lshell32', '-luser32'
    )
    $cancellationSources = @(
        (Join-Path $repositoryRoot 'tests\runtime-cancellation-tests.cpp'),
        (Join-Path $repositoryRoot 'src\capture_pipe.cpp'),
        (Join-Path $repositoryRoot 'src\process_util.cpp')
    )
    Invoke-NativeBuild -Sources $cancellationSources -Output (Join-Path $outputRoot 'runtime-cancellation-tests.exe') -Arguments @(
        '-std=gnu++17', ("-I" + (Join-Path $repositoryRoot 'src')),
        '-DWIN32_LEAN_AND_MEAN', '-DNOMINMAX', '-DUNICODE', '-D_UNICODE', '-D_WIN32_WINNT=0x0A00',
        '-Wall', '-Wextra', '-static', '-static-libgcc', '-static-libstdc++', '-lshell32', '-luser32'
    )
    return
}

$windres = Resolve-BuildTool -Name 'windres' -FallbackPaths @(
    (Join-Path $toolDir 'windres.exe')
)
$resourceDirectory = Join-Path $repositoryRoot 'res'
$resourceObject = Join-Path $repositoryRoot 'obj\app-res.o'
New-Item -ItemType Directory -Path (Split-Path -Parent $resourceObject) -Force | Out-Null
& $windres '-I' $resourceDirectory '-i' (Join-Path $resourceDirectory 'app.rc') '-o' $resourceObject '-O' 'coff'
if ($LASTEXITCODE -ne 0) { throw "Icon resource compilation failed: $LASTEXITCODE" }

$captureSources = @(
    'native_capture.cpp', 'capture_options.cpp', 'capture_bitmap.cpp',
    'capture_pipeline.cpp', 'bmp_output.cpp', 'clipboard_output.cpp',
    'native_capture_backend.cpp', 'monitor_target.cpp', 'native_pipe_server.cpp',
    'selection_overlay.cpp', 'tone_map.cpp'
) | ForEach-Object { Join-Path $repositoryRoot (Join-Path 'native_capture' $_) }
Invoke-NativeBuild -Sources $captureSources -Output (Join-Path $outputRoot 'HdrScreenshotCapture.exe') -Arguments @(
    '-std=gnu++17', '-DWIN32_LEAN_AND_MEAN', '-DNOMINMAX', '-D_WIN32_WINNT=0x0A00',
    '-O2', '-ffunction-sections', '-fdata-sections', '-Wall', '-Wextra',
    '-Wno-missing-field-initializers', '-static', '-static-libgcc', '-static-libstdc++',
    '-Wl,--gc-sections', '-s', '-lruntimeobject', '-lole32', '-luser32', '-lgdi32',
    '-lmsimg32', '-lshell32', '-ld3d11', '-ldxgi'
)

$editorSources = @(
    'native_editor.cpp', 'editor_options.cpp', 'editor_single_instance.cpp',
    'editor_window.cpp', 'preview_editor.cpp', 'preview_viewport.cpp',
    'region_selection.cpp', 'editor_toolbar.cpp', 'editor_icons.cpp',
    'editor_text.cpp', 'editor_tooltips.cpp', 'editor_clipboard.cpp', 'dib_surface.cpp',
    'image_document.cpp', 'annotation_renderer.cpp', 'mosaic_renderer.cpp',
    'bmp_codec.cpp', 'wic_png.cpp'
) | ForEach-Object { Join-Path $repositoryRoot (Join-Path 'native_editor' $_) }
$editorSources += $resourceObject
Invoke-NativeBuild -Sources $editorSources -Output (Join-Path $outputRoot 'HdrScreenshotEditor.exe') -Arguments @(
    '-std=gnu++17', '-DWIN32_LEAN_AND_MEAN', '-DNOMINMAX', '-D_WIN32_WINNT=0x0A00',
    '-DUNICODE', '-D_UNICODE', '-O2', '-ffunction-sections', '-fdata-sections', '-mwindows',
    '-Wall', '-Wextra', '-static', '-static-libgcc', '-static-libstdc++', '-Wl,--gc-sections',
    '-s', '-luser32', '-lgdi32', '-lgdiplus', '-ldwmapi', '-lole32', '-lshell32', '-lcomdlg32',
    '-lcomctl32', '-lwindowscodecs'
)

if ($NativeOnly) {
    return
}

$appSources = @(
    'screenshot_app.cpp', 'screenshot_settings.cpp', 'screenshot_window.cpp', 'localization.cpp', 'startup_registration.cpp',
    'app_hotkeys.cpp', 'capture_paths.cpp', 'capture_pipe.cpp', 'capture_request_queue.cpp',
    'fullscreen_capture_adapter.cpp', 'editor_window_control.cpp', 'process_util.cpp',
    'registry_util.cpp', 'tray_icon.cpp', 'ui_dpi.cpp', 'ui_theme.cpp', 'ui_window.cpp'
) | ForEach-Object { Join-Path (Join-Path $repositoryRoot 'src') $_ }
foreach ($appSource in $appSources) {
    if (-not (Test-Path -LiteralPath $appSource)) {
        throw "Screenshot host source is not present: $appSource"
    }
}

& $gpp '-std=gnu++17' @appSources $resourceObject '-o' (Join-Path $outputRoot 'HdrScreenshotAssistant.exe') `
    '-DWIN32_LEAN_AND_MEAN' '-DNOMINMAX' '-DUNICODE' '-D_UNICODE' '-mwindows' '-Wall' '-Wextra' `
    '-static' '-static-libgcc' '-static-libstdc++' '-luser32' '-lshell32' '-ladvapi32' '-lgdi32' '-lgdiplus' '-lcomctl32' '-ldwmapi' '-lruntimeobject' '-lole32'
if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE."
}
