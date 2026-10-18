param([switch]$BuildOnly)
$ErrorActionPreference='Stop'
$repositoryRoot=Split-Path -Parent $PSScriptRoot
$output=Join-Path $repositoryRoot 'obj\startup-tests'
New-Item -ItemType Directory -Path $output -Force | Out-Null
$compiler=Get-Command g++ -ErrorAction SilentlyContinue
$compilerPath=if($compiler){$compiler.Source}else{'C:\msys64\mingw64\bin\g++.exe'}
if(-not(Test-Path -LiteralPath $compilerPath)){throw 'Missing g++ for startup fixtures.'}
$env:PATH=(Split-Path -Parent $compilerPath)+[IO.Path]::PathSeparator+$env:PATH
$common=@('-std=gnu++17','-static','-DUNICODE','-D_UNICODE','-DWIN32_LEAN_AND_MEAN','-DNOMINMAX',('-I'+(Join-Path $repositoryRoot 'src')))
$fixtures=@(
    @{Name='startup-tests';Sources=@('tests\startup-tests.cpp');Libraries=@('-lshell32','-ladvapi32','-lruntimeobject','-lole32')},
    @{Name='settings-transaction-tests';Sources=@('tests\settings-transaction-tests.cpp');Libraries=@('-ladvapi32')},
    @{Name='menu-theme-tests';Sources=@('tests\menu-theme-tests.cpp');Libraries=@('-ladvapi32','-luser32')},
    @{Name='startup-host-tests';Sources=@('tests\startup-host-tests.cpp','src\capture_paths.cpp','src\fullscreen_capture_adapter.cpp','src\process_util.cpp','src\localization.cpp','src\capture_request_queue.cpp','src\capture_pipe.cpp','src\capture_color_context.cpp','src\editor_window_control.cpp');Libraries=@('-lshell32','-ladvapi32','-luser32')},
    @{Name='isolated-command-tests';Sources=@('tests\command-tests.cpp','src\screenshot_settings.cpp','src\capture_request_queue.cpp','src\fullscreen_capture_adapter.cpp','src\capture_paths.cpp','src\capture_color_context.cpp','src\process_util.cpp','src\localization.cpp');Libraries=@('-lshell32','-ladvapi32','-luser32')}
)
foreach($fixture in $fixtures){
    $sources=@($fixture.Sources | ForEach-Object {Join-Path $repositoryRoot $_})
    $executable=Join-Path $output ($fixture.Name+'.exe')
    & $compilerPath @sources @common @($fixture.Libraries) '-o' $executable
    if($LASTEXITCODE -ne 0){throw "Startup fixture compilation failed: $($fixture.Name)"}
    if(-not $BuildOnly){
        if($fixture.Name -eq 'isolated-command-tests'){
            # The adapter only checks helper existence. Colocated inert copies of
            # this test binary satisfy that filesystem boundary; none is launched.
            foreach($name in @('HdrScreenshotCapture.exe','HdrScreenshotEditor.exe')){
                Copy-Item -LiteralPath $executable -Destination (Join-Path $output $name) -Force
            }
        }
        & $executable
        if($LASTEXITCODE -ne 0){throw "Startup fixture failed: $($fixture.Name) exit $LASTEXITCODE"}
    }
}
Write-Host 'PASS: isolated startup/background/theme/settings and command fixtures'
