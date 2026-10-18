param(
    [switch]$BuildOnly,
    [string]$RenderPath,
    [switch]$Popup,
    [ValidateSet('system', 'light', 'dark', 'contrast')][string]$Appearance = 'system',
    [ValidateRange(0, 7)][int]$Language = 2,
    [ValidateRange(96, 192)][int]$Dpi = 120
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path -Parent $PSScriptRoot
$outputDirectory = Join-Path $repositoryRoot 'obj\ui-window-tests'
New-Item -ItemType Directory -Path $outputDirectory -Force | Out-Null
$compiler = Get-Command g++ -ErrorAction SilentlyContinue
$compilerPath = if ($compiler) { $compiler.Source } else { 'C:\msys64\mingw64\bin\g++.exe' }
if (-not (Test-Path -LiteralPath $compilerPath)) { throw 'Missing g++ for UI window tests.' }
$env:PATH = (Split-Path -Parent $compilerPath) + [IO.Path]::PathSeparator + $env:PATH
$sources = @('tests\ui-window-tests.cpp', 'src\screenshot_window.cpp', 'src\localization.cpp',
    'src\app_hotkeys.cpp', 'src\ui_dpi.cpp', 'src\ui_window.cpp') |
    ForEach-Object { Join-Path $repositoryRoot $_ }
$executable = Join-Path $outputDirectory 'ui-window-tests.exe'
$themeObject = Join-Path $outputDirectory 'ui-theme.o'
& $compilerPath '-c' (Join-Path $repositoryRoot 'src\ui_theme.cpp') '-o' $themeObject `
    '-std=gnu++17' '-DWIN32_LEAN_AND_MEAN' '-DNOMINMAX' '-DUNICODE' '-D_UNICODE' '-DBuildTheme=BuildSystemTheme'
if ($LASTEXITCODE -ne 0) { throw 'UI fixture theme adapter build failed.' }
$resourceObject = Join-Path $outputDirectory 'app-res.o'
$resourceCompiler = Join-Path (Split-Path -Parent $compilerPath) 'windres.exe'
& $resourceCompiler '-I' (Join-Path $repositoryRoot 'res') '-i' (Join-Path $repositoryRoot 'res\app.rc') '-o' $resourceObject '-O' 'coff'
if ($LASTEXITCODE -ne 0) { throw 'UI fixture icon resource build failed.' }
& $compilerPath @sources $themeObject $resourceObject ('-I' + (Join-Path $repositoryRoot 'src')) '-o' $executable `
    '-std=gnu++17' '-DWIN32_LEAN_AND_MEAN' '-DNOMINMAX' '-DUNICODE' '-D_UNICODE' `
    '-Wall' '-Wextra' '-static' '-static-libgcc' '-static-libstdc++' `
    '-luser32' '-lshell32' '-ladvapi32' '-lgdi32' '-lgdiplus' '-lcomctl32' '-ldwmapi'
if ($LASTEXITCODE -ne 0) { throw "UI window test build failed: $LASTEXITCODE" }
if (-not $BuildOnly) {
    $appearanceArguments = if ($Appearance -eq 'system') { @() } else { @('--appearance', $Appearance) }
    if (-not $RenderPath) {
        foreach ($focused in @('--footer-controls','--footer-behavior','--footer-keyboard')) {
            & $executable $focused @appearanceArguments
            if ($LASTEXITCODE -ne 0) { throw "Focused UI window tests failed ($focused): $LASTEXITCODE" }
        }
        foreach($exportAppearance in @('dark','light')) {
            $exportPath=Join-Path $outputDirectory ('export-child-composition-'+$exportAppearance+'.png')
            & $executable --render $exportPath 1 96 window --appearance $exportAppearance --export-adversarial
            if($LASTEXITCODE -ne 0){throw "Native child export regression failed ($exportAppearance): $LASTEXITCODE"}
        }
    }
    if ($RenderPath) {
        if ($Popup) { & $executable --render $RenderPath $Language $Dpi popup @appearanceArguments }
        else { & $executable --render $RenderPath $Language $Dpi window @appearanceArguments }
    }
    else { & $executable @appearanceArguments }
    if ($LASTEXITCODE -ne 0) { throw "UI window tests failed: $LASTEXITCODE" }
}
