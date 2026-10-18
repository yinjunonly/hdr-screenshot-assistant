param([ValidateSet('color','text','integration','all')][string]$Slice='all',[string]$RunName='rendering-current')
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$runDirectory=Join-Path $root ('obj\store-launch-20261018\'+$RunName+'-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $runDirectory | Out-Null
$gpp='C:\msys64\mingw64\bin\g++.exe'
$env:PATH=(Split-Path -Parent $gpp)+[IO.Path]::PathSeparator+$env:PATH
$slices=if($Slice -eq 'all') { @('color','text','integration') } else { @($Slice) }
foreach($current in $slices) {
    $testSource=switch($current) { 'color' {'tests\rendering-tests-tone-map-color.cpp'} 'text' {'tests\rendering-tests-tone-map-text.cpp'} 'integration' {'tests\rendering-tests-integration.cpp'} }
    $sources=@($testSource,'native_capture\tone_map.cpp')
    if($current -eq 'integration') { $sources+=@('native_capture\bmp_output.cpp','native_editor\bmp_codec.cpp','native_editor\image_document.cpp','native_editor\annotation_renderer.cpp','native_editor\mosaic_renderer.cpp','native_editor\wic_png.cpp') }
    $sources=$sources | ForEach-Object { Join-Path $root $_ }
    $output=Join-Path $runDirectory ($current+'-tests.exe')
    & $gpp @sources ('-I'+(Join-Path $root 'native_capture')) ('-I'+(Join-Path $root 'native_editor')) '-std=gnu++17' '-DUNICODE' '-D_UNICODE' '-DNOMINMAX' '-DWIN32_LEAN_AND_MEAN' '-static' '-static-libgcc' '-static-libstdc++' '-ld3d11' '-lgdi32' '-lgdiplus' '-lole32' '-lwindowscodecs' '-luuid' '-o' $output 2>&1 | Tee-Object -FilePath (Join-Path $runDirectory ($current+'-build.log'))
    if($LASTEXITCODE -ne 0) { Write-Host "RENDERING_BUILD_FAILED=$LASTEXITCODE SLICE=$current"; exit $LASTEXITCODE }
    # Windows PowerShell wraps native stderr in ErrorRecords; preserve diagnostics
    # without turning a valid nonzero behavioral result into a pipeline exception.
    $ErrorActionPreference='Continue'
    & $output $runDirectory 2>&1 | Tee-Object -FilePath (Join-Path $runDirectory ($current+'-run.log'))
    $runExit=$LASTEXITCODE
    $ErrorActionPreference='Stop'
    if($runExit -ne 0) { Write-Host "RENDERING_EXIT=$runExit SLICE=$current RUN=$runDirectory"; exit $runExit }
}
Write-Host "RENDERING_EXIT=0 RUN=$runDirectory"
