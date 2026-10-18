param(
    [string[]]$Executables,
    [string]$OutputDirectory,
    [string]$IconPath,
    [switch]$EditorClasses
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path -Parent $PSScriptRoot
if (-not $OutputDirectory) { $OutputDirectory = Join-Path $repositoryRoot 'obj\icon-resource-tests' }
if (-not $IconPath) { $IconPath = Join-Path $repositoryRoot 'res\app.ico' }
if (-not $Executables) {
    $Executables = @('HdrScreenshotAssistant.exe', 'HdrScreenshotEditor.exe') |
        ForEach-Object { Join-Path $repositoryRoot (Join-Path 'bin' $_) }
}
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$compiler = Get-Command g++ -ErrorAction SilentlyContinue
$compilerPath = if ($compiler) { $compiler.Source } else { 'C:\msys64\mingw64\bin\g++.exe' }
if (-not (Test-Path -LiteralPath $compilerPath)) { throw 'Missing g++ for icon resource tests.' }
$env:PATH = (Split-Path -Parent $compilerPath) + [IO.Path]::PathSeparator + $env:PATH
$testExecutable = Join-Path $OutputDirectory 'icon-resource-tests.exe'
$sources = @((Join-Path $PSScriptRoot 'icon-resource-tests.cpp'))
$extraArguments = @()
if ($EditorClasses) {
    $windres = Join-Path (Split-Path -Parent $compilerPath) 'windres.exe'
    $resourceObject = Join-Path $OutputDirectory 'editor-class-icons.o'
    & $windres '-I' (Join-Path $repositoryRoot 'res') '-i' (Join-Path $repositoryRoot 'res\app.rc') '-o' $resourceObject '-O' 'coff'
    if ($LASTEXITCODE -ne 0) { throw "Editor icon resource compile failed: $LASTEXITCODE" }
    $sources += Get-ChildItem (Join-Path $repositoryRoot 'native_editor\*.cpp') |
        Where-Object { $_.Name -ne 'native_editor.cpp' } | Select-Object -ExpandProperty FullName
    $sources += $resourceObject
    $extraArguments = @('-DTEST_EDITOR_CLASSES', ('-I' + (Join-Path $repositoryRoot 'native_editor')),
        '-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_WIN32_WINNT=0x0A00',
        '-lgdiplus', '-ldwmapi', '-lole32', '-lshell32', '-lcomdlg32', '-lcomctl32', '-lwindowscodecs')
}
& $compilerPath @sources '-o' $testExecutable `
    '-std=gnu++17' '-DUNICODE' '-D_UNICODE' '-Wall' '-Wextra' `
    '-static' '-static-libgcc' '-static-libstdc++' '-luser32' '-lgdi32' @extraArguments
if ($LASTEXITCODE -ne 0) { throw "Icon resource test build failed: $LASTEXITCODE" }
& $testExecutable $IconPath @Executables
if ($LASTEXITCODE -ne 0) { throw "Icon resource tests failed: $LASTEXITCODE" }
