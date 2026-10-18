param([string]$RepositoryRoot=(Split-Path -Parent $PSScriptRoot))
$ErrorActionPreference='Stop'
Import-Module (Join-Path $RepositoryRoot 'package_version.psm1') -Force
function Check($condition,[string]$message){if(-not $condition){throw $message}}
function Reject([scriptblock]$action,[string]$name){try{& $action}catch{Write-Host "PASS rejection: $name";return};throw "Accepted unsafe package input: $name"}
Check ((ConvertTo-MsixPackageVersion '1.0.0') -eq '1.0.0.0') 'Version normalization failed'
foreach($bad in @('00.1.0','0.1','65536.0.0','1.0.0.1')){Reject {ConvertTo-StorePackageVersion $bad} $bad}
Check ((ConvertTo-StorePackageVersion '1.0.0.0') -eq '1.0.0.0') 'Store version failed'
$template=Get-Content -LiteralPath (Join-Path $RepositoryRoot 'store\AppxManifest.xml.in') -Raw
$identity=@{PackageName='Example.HDRScreenshotAssistant';Publisher='CN=11111111-2222-3333-4444-555555555555';PublisherDisplayName='Example Publisher'}
$manifest=New-HsaPackageManifest -Template $template -Version '1.0.0.0' @identity
Assert-HsaPackageManifest -Manifest $manifest -PackageName $identity.PackageName -Publisher $identity.Publisher
[xml]$xml=$manifest
Check ($manifest -match 'uap10:Parameters="--background"') 'Startup parameters must use the schema-supported uap10 attribute'
Check ($xml.Package.Identity.ProcessorArchitecture -eq 'x64') 'Package must describe actual x64 outputs'
Check (@($xml.Package.Resources.Resource).Count -eq 7) 'Seven UI languages must ship'
Check ($xml.Package.Dependencies.TargetDeviceFamily.MinVersion -eq '10.0.19041.0') 'Store minimum must support the declared background parameter'
Reject {New-HsaPackageManifest -Template $template -Version '1.0.0.0' -PackageName 'InjunaId.HDRScreenshotAssistant' -Publisher 'CN=InjunaId' -PublisherDisplayName 'Placeholder'} 'placeholder publisher'
foreach($mutation in @(
 @{Name='wrong architecture';Old='ProcessorArchitecture="x64"';New='ProcessorArchitecture="arm64"'},
 @{Name='startup auto enabled';Old='Enabled="false"';New='Enabled="true"'},
 @{Name='wrong startup task';Old='TaskId="HdrScreenshotAssistantStartup"';New='TaskId="HdrSdrBrightnessStartup"'},
 @{Name='visible startup';Old='Parameters="--background"';New='Parameters=""'},
 @{Name='foreign executable';Old='Executable="HdrScreenshotAssistant.exe"';New='Executable="HdrSdrBrightness.exe"'},
 @{Name='unresolved value';Old='Version="1.0.0.0"';New='Version="@VERSION@"'}
)){
 Check ($manifest.Contains($mutation.Old)) "Mutation target missing: $($mutation.Name)"
 $mutated=$manifest.Replace($mutation.Old,$mutation.New)
 Reject {Assert-HsaPackageManifest -Manifest $mutated -PackageName $identity.PackageName -Publisher $identity.Publisher} $mutation.Name
}
$fixture=Join-Path $RepositoryRoot ('obj\package-contract-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $fixture | Out-Null
Export-HsaVisualAssets -IconPath (Join-Path $RepositoryRoot 'res\app.ico') -OutputDirectory $fixture
Add-Type -AssemblyName System.Drawing
foreach($asset in @(@{Name='StoreLogo.png';Size=50},@{Name='Square150x150Logo.png';Size=150},@{Name='Square44x44Logo.png';Size=44})){
 $bitmap=[Drawing.Bitmap]::FromFile((Join-Path $fixture $asset.Name))
 try{Check ($bitmap.Width -eq $asset.Size -and $bitmap.Height -eq $asset.Size) "Wrong asset size $($asset.Name)";Check ($bitmap.GetPixel(0,0).A -eq 0) 'Accepted icon transparency must survive'}finally{$bitmap.Dispose()}
}
Write-Host 'PASS package version/identity/x64/language/startup/icon behavior and mutations; fixture retained in obj'
