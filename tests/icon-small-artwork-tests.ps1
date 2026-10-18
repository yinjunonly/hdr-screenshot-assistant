param(
    [string]$IconPath = (Join-Path $PSScriptRoot '..\res\app.ico'),
    [string]$ExportDirectory
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$bytes = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $IconPath))
if ([BitConverter]::ToUInt16($bytes, 0) -ne 0 -or
    [BitConverter]::ToUInt16($bytes, 2) -ne 1) { throw 'Expected ICO resource.' }
if ($ExportDirectory) { [IO.Directory]::CreateDirectory($ExportDirectory) | Out-Null }
$failures = @()
foreach ($size in 16, 20, 24) {
    $entry = $null
    for ($i = 0; $i -lt [BitConverter]::ToUInt16($bytes, 4); $i++) {
        $offset = 6 + 16 * $i
        if ($bytes[$offset] -eq $size -and $bytes[$offset + 1] -eq $size) { $entry = $offset; break }
    }
    if ($null -eq $entry) { throw "Missing ${size}px ICO frame." }
    $length = [BitConverter]::ToUInt32($bytes, $entry + 8)
    $start = [BitConverter]::ToUInt32($bytes, $entry + 12)
    $png = New-Object byte[] $length
    [Array]::Copy($bytes, $start, $png, 0, $length)
    if ([BitConverter]::ToString($png, 0, 8) -ne '89-50-4E-47-0D-0A-1A-0A') { throw 'Expected real PNG frame.' }
    $stream = New-Object IO.MemoryStream(,$png)
    $bitmap = New-Object Drawing.Bitmap($stream)
    try {
        if ($bitmap.Width -ne $size -or $bitmap.Height -ne $size) { throw 'Incorrect decoded dimensions.' }
        if ($ExportDirectory) { [IO.File]::WriteAllBytes((Join-Path $ExportDirectory "icon-$size.png"), $png) }
        $whiteBand = 0
        $visibleMass = 0
        for ($y = 0; $y -lt $size; $y++) {
            for ($x = 0; $x -lt $size; $x++) {
                $pixel = $bitmap.GetPixel($x, $y)
                # Observable raster protection against an empty upper screen.
                # These broad counts are not OCR and cannot prove readable HDR.
                if ($x -ge $size * .18 -and $x -lt $size * .90 -and
                    $y -ge $size * .18 -and $y -lt $size * .51 -and
                    $pixel.A -ge 200 -and $pixel.R -ge 210 -and
                    $pixel.G -ge 220 -and $pixel.B -ge 230) { $whiteBand++ }
                # Protects against returning to the thin rim / dark hollow body.
                if ($pixel.A -ge 128 -and $pixel.G -ge 80 -and $pixel.B -ge 140) { $visibleMass++ }
            }
        }
        $whiteMinimum = [Math]::Ceiling($size * $size * .045)
        $massMinimum = [Math]::Ceiling($size * $size * .48)
        Write-Output "${size}px: upper light foreground=$whiteBand (minimum $whiteMinimum), visible screen/mark mass=$visibleMass (minimum $massMinimum)"
        if ($whiteBand -lt $whiteMinimum) { $failures += "${size}px missing light HDR-band foreground" }
        if ($visibleMass -lt $massMinimum) { $failures += "${size}px insufficient visible screen area" }
    } finally { $bitmap.Dispose(); $stream.Dispose() }
}
if ($failures.Count) { throw ($failures -join '; ') }
Write-Output 'PASS: small ICO raster foreground/mass checks. Human native-size HDR and scissors inspection is still required.'
