param([ValidateSet('host','commands','region','all')][string]$Slice='all',[string]$RunName='runtime-current')
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$evidence=Join-Path $root 'obj\remove-edit-last-20261017'
$runDirectory=Join-Path $evidence ($RunName+'-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $runDirectory | Out-Null
$gpp='C:\msys64\mingw64\bin\g++.exe'
$env:PATH=(Split-Path -Parent $gpp)+[IO.Path]::PathSeparator+$env:PATH
$output=Join-Path $runDirectory 'removal-tests.exe'
$sources=@('tests\edit-last-removal-tests.cpp','src\fullscreen_capture_adapter.cpp','src\process_util.cpp','src\capture_request_queue.cpp','src\localization.cpp','native_editor\editor_options.cpp','native_editor\editor_toolbar.cpp','native_editor\editor_icons.cpp','native_editor\editor_text.cpp','native_editor\editor_tooltips.cpp','native_editor\dib_surface.cpp','native_editor\image_document.cpp','native_editor\annotation_renderer.cpp','native_editor\mosaic_renderer.cpp','native_editor\bmp_codec.cpp')
$sources=$sources | ForEach-Object { Join-Path $root $_ }
& $gpp @sources ('-I'+(Join-Path $root 'src')) ('-I'+(Join-Path $root 'native_editor')) '-std=gnu++17' '-DUNICODE' '-D_UNICODE' '-DNOMINMAX' '-DWIN32_LEAN_AND_MEAN' '-ffunction-sections' '-fdata-sections' '-Wl,--gc-sections' '-static' '-static-libgcc' '-static-libstdc++' '-lgdi32' '-lgdiplus' '-lshell32' '-lcomdlg32' '-lcomctl32' '-ldwmapi' '-o' $output
if($LASTEXITCODE -ne 0) { Write-Host "HARNESS_BUILD_FAILED=$LASTEXITCODE"; exit $LASTEXITCODE }
# Inert sentinel files satisfy real adapter existence checks; no process is launched.
New-Item -ItemType File -Path (Join-Path $runDirectory 'HdrScreenshotEditor.exe') | Out-Null
$slices=if($Slice -eq 'all') { @('host','commands','region') } else { @($Slice) }
foreach($current in $slices) {
    $fixture=Join-Path $runDirectory ($current+'-synthetic')
    New-Item -ItemType Directory -Path $fixture | Out-Null
    & $output $current $fixture --edit-file 'synthetic input.bmp' --output 'synthetic output.png' --recent-output (Join-Path $fixture 'region-result-obsolete.bmp') --skip-initial-copy --lang 7 --monitor-device 'fixture-display'
    if($LASTEXITCODE -ne 0) { Write-Host "BEHAVIORAL_EXIT=$LASTEXITCODE SLICE=$current"; exit $LASTEXITCODE }
}
Write-Host 'BEHAVIORAL_EXIT=0'
