param(
    [string]$IconPath = (Join-Path $PSScriptRoot '..\res\app.ico'),
    [string]$BaselineIconPath
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

function Read-IconFrames([string]$Path) {
    $bytes = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Path))
    if ([BitConverter]::ToUInt16($bytes, 0) -ne 0 -or
        [BitConverter]::ToUInt16($bytes, 2) -ne 1) { throw 'Expected ICO resource.' }
    $frames = @{}
    for ($i = 0; $i -lt [BitConverter]::ToUInt16($bytes, 4); $i++) {
        $entry = 6 + 16 * $i
        $size = [int]$bytes[$entry]
        if ($size -eq 0) { $size = 256 }
        $length = [BitConverter]::ToUInt32($bytes, $entry + 8)
        $start = [BitConverter]::ToUInt32($bytes, $entry + 12)
        $png = New-Object byte[] $length
        [Array]::Copy($bytes, $start, $png, 0, $length)
        $frames[$size] = $png
    }
    return $frames
}

$frames = Read-IconFrames $IconPath
$failures = @()
foreach ($size in 16, 20, 24) {
    if (-not $frames.ContainsKey($size)) { throw "Missing ${size}px frame." }
    $stream = New-Object IO.MemoryStream(,$frames[$size])
    $bitmap = New-Object Drawing.Bitmap($stream)
    try {
        if ($bitmap.Width -ne $size -or $bitmap.Height -ne $size) { throw 'Incorrect decoded dimensions.' }
        $mass = 0.0
        $weightedY = 0.0
        $transparent = 0
        $opaque = 0
        $partial = 0
        for ($y = 0; $y -lt $size; $y++) {
            for ($x = 0; $x -lt $size; $x++) {
                $alpha = $bitmap.GetPixel($x, $y).A
                $weight = $alpha / 255.0
                $mass += $weight
                $weightedY += ($y + .5) * $weight
                if ($alpha -eq 0) { $transparent++ }
                elseif ($alpha -eq 255) { $opaque++ }
                else { $partial++ }
            }
        }
        if ($mass -eq 0) { throw 'Empty icon.' }
        $centroid = $weightedY / $mass
        $deviation = [Math]::Abs($centroid - $size / 2)
        Write-Output ('{0}px: alpha centroid Y={1:F3}, center={2}, deviation={3:F3}px, alpha area={4:F3}' -f $size,$centroid,($size/2),$deviation,$mass)
        # Reverting the old top-aligned master, or adding bottom-only padding,
        # must fail. Pixel-center coordinates make this independent of scaling.
        if ($deviation -gt .3) { $failures += "${size}px visual mass is not optically centered" }
        # Centering must not be obtained by shrinking/fading the approved screen.
        if ($mass -lt $size * $size * .84) { $failures += "${size}px approved visual size lost" }
        if (-not $transparent -or -not $opaque -or -not $partial) { $failures += "${size}px alpha structure lost" }
    } finally { $bitmap.Dispose(); $stream.Dispose() }
}

if ($BaselineIconPath) {
    $before = Read-IconFrames $BaselineIconPath
    foreach ($size in 32, 48, 64, 128, 256) {
        if (-not $frames.ContainsKey($size) -or -not $before.ContainsKey($size) -or
            [Convert]::ToBase64String($frames[$size]) -cne [Convert]::ToBase64String($before[$size])) {
            $failures += "${size}px large/notification frame changed"
        }
    }
    # At 16px the 2-unit optical shift is exactly one raster row. Compare the
    # actual upper screen/HDR pixels, not SVG text or a generated expectation.
    $oldStream = New-Object IO.MemoryStream(,$before[16])
    $newStream = New-Object IO.MemoryStream(,$frames[16])
    $oldBitmap = New-Object Drawing.Bitmap($oldStream)
    $newBitmap = New-Object Drawing.Bitmap($newStream)
    try {
        $equal = $true
        for ($y = 0; $y -lt 9; $y++) {
            for ($x = 0; $x -lt 16; $x++) {
                if ($oldBitmap.GetPixel($x,$y).ToArgb() -ne $newBitmap.GetPixel($x,($y+1)).ToArgb()) { $equal = $false }
            }
        }
        if (-not $equal) { $failures += '16px upper screen/HDR pixels changed instead of moving one row' }
    } finally { $oldBitmap.Dispose();$newBitmap.Dispose();$oldStream.Dispose();$newStream.Dispose() }
}

if ($failures.Count) { throw ($failures -join '; ') }
Write-Output 'PASS: native-size optical centering, visual size and alpha checks; optional baseline protects HDR and large frames.'
