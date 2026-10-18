param(
    [Parameter(Mandatory=$true)][string]$Version,
    [Parameter(Mandatory=$true)][string]$PackageName,
    [Parameter(Mandatory=$true)][string]$Publisher,
    [Parameter(Mandatory=$true)][string]$PublisherDisplayName
)
$ErrorActionPreference='Stop'
$repositoryRoot=Split-Path -Parent $MyInvocation.MyCommand.Path
$artifactRoot=Join-Path $repositoryRoot 'dist'
Import-Module (Join-Path $repositoryRoot 'package_version.psm1') -Force
$packageVersion=ConvertTo-StorePackageVersion $Version
$template=Get-Content -LiteralPath (Join-Path $repositoryRoot 'store\AppxManifest.xml.in') -Raw
$manifest=New-HsaPackageManifest -Template $template -Version $packageVersion -PackageName $PackageName -Publisher $Publisher -PublisherDisplayName $PublisherDisplayName
function Resolve-MakeAppx {
    $command=Get-Command 'MakeAppx.exe' -ErrorAction SilentlyContinue
    if($command){return $command.Source}
    $sdkRoot='C:\Program Files (x86)\Windows Kits\10\bin'
    if(Test-Path -LiteralPath $sdkRoot){
        $candidate=Get-ChildItem -LiteralPath $sdkRoot -Filter MakeAppx.exe -Recurse -File | Where-Object {$_.DirectoryName -match '\\x64$'} | Sort-Object FullName -Descending | Select-Object -First 1
        if($candidate){return $candidate.FullName}
    }
    throw 'Windows SDK x64 MakeAppx.exe is required.'
}
$makeAppx=Resolve-MakeAppx
$artifactPath=Join-Path $artifactRoot ("HDRScreenshotAssistant_{0}_x64.msix" -f $packageVersion)
if(Test-Path -LiteralPath $artifactPath){throw "Refusing to overwrite existing release artifact: $artifactPath"}
# The complete verifier must pass; never package stale binaries or offer a skip switch.
& (Join-Path $repositoryRoot 'verify.ps1')
if(-not $?){throw 'Complete release verification failed.'}
New-Item -ItemType Directory -Path $artifactRoot -Force | Out-Null
$stagingRoot=Join-Path $artifactRoot ("msix-staging-$packageVersion-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stagingRoot | Out-Null
$manifest | Set-Content -LiteralPath (Join-Path $stagingRoot 'AppxManifest.xml') -Encoding UTF8
Assert-HsaPackageManifest -Manifest (Get-Content -LiteralPath (Join-Path $stagingRoot 'AppxManifest.xml') -Raw) -PackageName $PackageName -Publisher $Publisher
foreach($name in @('HdrScreenshotAssistant.exe','HdrScreenshotCapture.exe','HdrScreenshotEditor.exe')){
    $source=Join-Path $repositoryRoot ('bin\'+$name)
    $stream=[IO.File]::OpenRead($source);$reader=New-Object IO.BinaryReader($stream)
    try{$stream.Position=0x3c;$pe=$reader.ReadInt32();$stream.Position=$pe;if($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664){throw "Payload is not an x64 PE: $name"}}finally{$reader.Dispose();$stream.Dispose()}
    Copy-Item -LiteralPath $source -Destination $stagingRoot
}
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'LICENSE') -Destination $stagingRoot
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'res\THIRD_PARTY_NOTICES.md') -Destination $stagingRoot
Export-HsaVisualAssets -IconPath (Join-Path $repositoryRoot 'res\app.ico') -OutputDirectory (Join-Path $stagingRoot 'Assets')
# No /o: never silently replace a release package. Retain staging for inspection.
& $makeAppx pack /d $stagingRoot /p $artifactPath
if($LASTEXITCODE -ne 0){throw "MakeAppx failed: $LASTEXITCODE; staging retained: $stagingRoot"}
Get-ChildItem -LiteralPath $stagingRoot -Recurse -File | ForEach-Object {
    [pscustomobject]@{Path=$_.FullName.Substring($stagingRoot.Length+1);Length=$_.Length;SHA256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash}
} | Export-Csv -LiteralPath ($artifactPath+'.payload.csv') -NoTypeInformation -Encoding UTF8
Get-FileHash -LiteralPath $artifactPath -Algorithm SHA256
Write-Host "Created unsigned x64 MSIX: $artifactPath"
Write-Host "Staging and payload manifest retained: $stagingRoot"
Write-Host 'Signing, install, upload, submission and publication are separate explicit release actions.'
