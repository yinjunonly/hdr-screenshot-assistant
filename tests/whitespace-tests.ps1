$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path -Parent $PSScriptRoot
$textExtensions = @('.cpp', '.h', '.html', '.in', '.md', '.ps1', '.svg', '.xml')
$files = Get-ChildItem -LiteralPath $repositoryRoot -Recurse -File -Force |
    Where-Object {
        $_.FullName -notmatch '\\(\.git|bin|obj|dist)\\' -and
        ($textExtensions -contains $_.Extension -or $_.Name -eq '.gitignore')
    }

foreach ($file in $files) {
    $text = [System.IO.File]::ReadAllText($file.FullName)
    if ($text -match '(?m)[ \t]+(?=\r?$)') {
        throw "Trailing whitespace found in $($file.FullName)."
    }
}
