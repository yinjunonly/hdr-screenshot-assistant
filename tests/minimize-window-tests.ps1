param([switch]$BuildOnly)

$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path -Parent $PSScriptRoot
$outputDirectory = Join-Path $repositoryRoot 'obj\minimize-fix-20261018'
New-Item -ItemType Directory -Path $outputDirectory -Force | Out-Null
$compiler = Get-Command g++ -ErrorAction SilentlyContinue
$compilerPath = if ($compiler) { $compiler.Source } else { 'C:\msys64\mingw64\bin\g++.exe' }
if (-not (Test-Path -LiteralPath $compilerPath)) { throw 'Missing g++ for minimize window tests.' }
$env:PATH = (Split-Path -Parent $compilerPath) + [IO.Path]::PathSeparator + $env:PATH
$sources = @(
    'tests\minimize-window-tests.cpp',
    'src\screenshot_window.cpp',
    'src\localization.cpp',
    'src\app_hotkeys.cpp',
    'src\ui_dpi.cpp',
    'src\ui_window.cpp',
    'src\ui_theme.cpp'
) | ForEach-Object { Join-Path $repositoryRoot $_ }
$executable = Join-Path $outputDirectory 'minimize-window-tests.exe'
& $compilerPath @sources ('-I' + (Join-Path $repositoryRoot 'src')) '-o' $executable `
    '-std=gnu++17' '-DWIN32_LEAN_AND_MEAN' '-DNOMINMAX' '-DUNICODE' '-D_UNICODE' `
    '-Wall' '-Wextra' '-static' '-static-libgcc' '-static-libstdc++' `
    '-luser32' '-lshell32' '-ladvapi32' '-lgdi32' '-lgdiplus' '-lcomctl32' '-ldwmapi'
if ($LASTEXITCODE -ne 0) { throw "Minimize window test build failed: $LASTEXITCODE" }
if (-not $BuildOnly) {
    & $executable
    if ($LASTEXITCODE -ne 0) { throw "Minimize window tests failed: $LASTEXITCODE" }
}
