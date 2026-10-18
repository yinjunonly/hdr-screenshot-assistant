param([string]$OutputDirectory='',[int[]]$Languages=@(1,2,6,7,4,3,5))
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
if(-not $OutputDirectory){$OutputDirectory=Join-Path $root ('obj\store-screenshots-'+[guid]::NewGuid().ToString('N'))}
if(Test-Path -LiteralPath $OutputDirectory){throw 'Choose a fresh output directory; screenshot evidence is never overwritten.'}
New-Item -ItemType Directory -Path $OutputDirectory | Out-Null
# Real application window code, memory-only settings callbacks and synthetic DPI.
# Never launch the installed/production app, capture the desktop, or read temp BMPs.
& (Join-Path $root 'tests\ui-window-tests.ps1') -BuildOnly
if(-not $?){throw 'Memory-only native window fixture build failed.'}
$fixture=Join-Path $root 'obj\ui-window-tests\ui-window-tests.exe'
$locales=@{1='en-US';2='zh-CN';6='zh-Hant';7='de-DE';4='ja-JP';3='ko-KR';5='ru-RU'}
Add-Type -AssemblyName System.Drawing
$frameRecords=[Collections.Generic.List[object]]::new()
foreach($language in $Languages){
 if(-not $locales.ContainsKey($language)){throw 'Only actual supported app languages can be captured.'}
 foreach($appearance in @('light','dark')){
  $stem=$locales[$language]+'-settings-'+$appearance
  $raw=Join-Path $OutputDirectory ($stem+'-native.png')
  $renderOutput=@(& $fixture --render $raw $language 96 window --appearance $appearance)
  $renderExit=$LASTEXITCODE
  $renderOutput | Write-Output
  if($renderExit -ne 0){throw "Native render failed: $stem"}
  $frameLines=@($renderOutput | Where-Object {$_ -match '^FRAME_BOUNDS '})
  if($frameLines.Count -ne 1 -or $frameLines[0] -notmatch '^FRAME_BOUNDS left=(\d+) top=(\d+) width=(\d+) height=(\d+) outerWidth=(\d+) outerHeight=(\d+)$'){throw 'Missing own-HWND measured DWM frame; no guessed crop is permitted.'}
  $left=[int]$Matches[1];$top=[int]$Matches[2];$width=[int]$Matches[3];$height=[int]$Matches[4];$outerWidth=[int]$Matches[5];$outerHeight=[int]$Matches[6]
  $source=[Drawing.Bitmap]::FromFile($raw)
  $visible=$null
  $canvas=New-Object Drawing.Bitmap(1366,900)
  $graphics=[Drawing.Graphics]::FromImage($canvas)
  try{
   if($source.Width -ne $outerWidth -or $source.Height -ne $outerHeight -or $width -le 0 -or $height -le 0 -or $left+$width -gt $outerWidth -or $top+$height -gt $outerHeight){throw 'Measured DWM bounds do not match the raw bitmap.'}
   if($width -gt 1366 -or $height -gt 900){throw 'Visible native frame no longer fits the screenshot canvas; do not crop controls.'}
   $rectangle=New-Object Drawing.Rectangle($left,$top,$width,$height)
   $visible=$source.Clone($rectangle,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
   $visible.Save((Join-Path $OutputDirectory ($stem+'-visible.png')),[Drawing.Imaging.ImageFormat]::Png)
   $frameRecords.Add([pscustomobject]@{File=$stem;RawWidth=$outerWidth;RawHeight=$outerHeight;MeasuredLeft=$left;MeasuredTop=$top;VisibleWidth=$width;VisibleHeight=$height;Source='own HWND DWMWA_EXTENDED_FRAME_BOUNDS minus GetWindowRect'})
   $color=if($appearance -eq 'dark'){[Drawing.Color]::FromArgb(15,17,18)}else{[Drawing.Color]::FromArgb(240,242,245)}
   $graphics.Clear($color)
   $graphics.DrawImageUnscaled($visible,[int]((1366-$visible.Width)/2),[int]((900-$visible.Height)/2))
   $canvas.Save((Join-Path $OutputDirectory ($stem+'-1366x900.png')),[Drawing.Imaging.ImageFormat]::Png)
  }finally{$graphics.Dispose();$canvas.Dispose();if($visible){$visible.Dispose()};$source.Dispose()}
 }
}
Get-ChildItem -LiteralPath $OutputDirectory -Filter '*.png' -File | ForEach-Object {[pscustomobject]@{File=$_.Name;SHA256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash}} | Export-Csv -LiteralPath (Join-Path $OutputDirectory 'screenshots.csv') -NoTypeInformation -Encoding UTF8
$frameRecords | Export-Csv -LiteralPath (Join-Path $OutputDirectory 'measured-frames.csv') -NoTypeInformation -Encoding UTF8
Write-Host "Own-window PNGs only: $OutputDirectory. Human visual review is required before upload; no desktop-compositor or HDR-fidelity claim."
