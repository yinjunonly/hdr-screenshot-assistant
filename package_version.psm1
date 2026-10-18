function ConvertTo-MsixPackageVersion {
    param(
        [Parameter(Mandatory = $true)]
        [string]$Version
    )

    if ($Version -notmatch '^(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)(?:\.(?:0|[1-9]\d*))?$') {
        throw 'Version must contain three or four canonical decimal components, such as 0.1.0.'
    }

    $components = @($Version.Split('.'))
    foreach ($componentText in $components) {
        $component = 0
        if (-not [int]::TryParse($componentText, [ref]$component) -or $component -gt 65535) {
            throw 'Each MSIX version component must be between 0 and 65535.'
        }
    }

    if ($components.Count -eq 3) {
        return "$Version.0"
    }
    return $Version
}

function ConvertTo-StorePackageVersion {
    param([Parameter(Mandatory=$true)][string]$Version)
    $normalized=ConvertTo-MsixPackageVersion $Version
    if($normalized.Split('.')[3] -ne '0'){throw 'Microsoft Store package revision (fourth component) must be zero.'}
    return $normalized
}

function Assert-HsaPackageManifest {
    param([Parameter(Mandatory=$true)][string]$Manifest,[Parameter(Mandatory=$true)][string]$PackageName,[Parameter(Mandatory=$true)][string]$Publisher)
    if($Manifest -match '@[A-Z_]+@'){throw 'Unresolved manifest identity/version token.'}
    [xml]$xml=$Manifest
    $ns=New-Object Xml.XmlNamespaceManager($xml.NameTable)
    $ns.AddNamespace('f','http://schemas.microsoft.com/appx/manifest/foundation/windows10')
    $ns.AddNamespace('uap','http://schemas.microsoft.com/appx/manifest/uap/windows10')
    $ns.AddNamespace('desktop','http://schemas.microsoft.com/appx/manifest/desktop/windows10')
    $ns.AddNamespace('rescap','http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities')
    $identity=$xml.SelectSingleNode('/f:Package/f:Identity',$ns)
    if($null -eq $identity -or $identity.Name -cne $PackageName -or $identity.Publisher -cne $Publisher -or $identity.ProcessorArchitecture -ne 'x64'){throw 'Concrete package identity/architecture mismatch.'}
    if($PackageName -match '(?i)HdrSdrBrightness|HDRSDRBrightnessAssistant' -or $Publisher -eq 'CN=InjunaId' -or $Publisher -notmatch '^CN=.+'){throw 'Actual separate Partner Center identity is required, not a main-product/placeholder identity.'}
    $null=ConvertTo-StorePackageVersion $identity.Version
    $languages=@($xml.SelectNodes('/f:Package/f:Resources/f:Resource',$ns) | ForEach-Object {$_.Language.ToLowerInvariant()} | Sort-Object)
    if(($languages -join ',') -ne 'de-de,en-us,ja-jp,ko-kr,ru-ru,zh-cn,zh-tw'){throw 'Package must declare exactly the seven supported UI languages.'}
    $families=$xml.SelectNodes('/f:Package/f:Dependencies/f:TargetDeviceFamily',$ns)
    if($families.Count -ne 1 -or $families[0].Name -ne 'Windows.Desktop' -or $families[0].MinVersion -ne '10.0.19041.0' -or $families[0].MaxVersionTested -ne '10.0.26100.0'){throw 'Supported Windows.Desktop dependency missing.'}
    $applications=$xml.SelectNodes('/f:Package/f:Applications/f:Application',$ns)
    if($applications.Count -ne 1 -or $applications[0].Executable -ne 'HdrScreenshotAssistant.exe' -or $applications[0].EntryPoint -ne 'Windows.FullTrustApplication'){throw 'Exactly one standalone full-trust application is required.'}
    $extensions=$xml.SelectNodes('//*[local-name()="Extension"]')
    $startup=$xml.SelectNodes('/f:Package/f:Applications/f:Application/f:Extensions/desktop:Extension[@Category="windows.startupTask"]',$ns)
    if($extensions.Count -ne 1 -or $startup.Count -ne 1 -or $startup[0].Executable -ne 'HdrScreenshotAssistant.exe' -or $startup[0].EntryPoint -ne 'Windows.FullTrustApplication' -or $startup[0].GetAttribute('Parameters','http://schemas.microsoft.com/appx/manifest/uap/windows10/10') -ne '--background'){throw 'Only the standalone background StartupTask extension is permitted.'}
    $task=$startup[0].SelectNodes('desktop:StartupTask',$ns)
    if($task.Count -ne 1 -or $task[0].TaskId -cne 'HdrScreenshotAssistantStartup' -or $task[0].Enabled -cne 'false'){throw 'Standalone StartupTask must default to disabled.'}
    $capabilities=$xml.SelectNodes('/f:Package/f:Capabilities/*',$ns)
    if($capabilities.Count -ne 1 -or $capabilities[0].NamespaceURI -ne $ns.LookupNamespace('rescap') -or $capabilities[0].Name -ne 'runFullTrust'){throw 'Only restricted runFullTrust capability is required.'}
    $visual=$applications[0].SelectSingleNode('uap:VisualElements',$ns)
    if($null -eq $visual -or $visual.DisplayName -ne 'HDR Screenshot Assistant' -or $visual.Square150x150Logo -ne 'Assets\Square150x150Logo.png' -or $visual.Square44x44Logo -ne 'Assets\Square44x44Logo.png' -or $xml.Package.Properties.Logo -ne 'Assets\StoreLogo.png'){throw 'Accepted visual elements are required.'}
}

function New-HsaPackageManifest {
    param([Parameter(Mandatory=$true)][string]$Template,[Parameter(Mandatory=$true)][string]$Version,[Parameter(Mandatory=$true)][string]$PackageName,[Parameter(Mandatory=$true)][string]$Publisher,[Parameter(Mandatory=$true)][string]$PublisherDisplayName)
    if([string]::IsNullOrWhiteSpace($PublisherDisplayName)){throw 'Actual PublisherDisplayName is required.'}
    $result=$Template.Replace('@VERSION@',(ConvertTo-StorePackageVersion $Version)).Replace('@PACKAGE_NAME@',[Security.SecurityElement]::Escape($PackageName)).Replace('@PUBLISHER@',[Security.SecurityElement]::Escape($Publisher)).Replace('@PUBLISHER_DISPLAY_NAME@',[Security.SecurityElement]::Escape($PublisherDisplayName))
    Assert-HsaPackageManifest -Manifest $result -PackageName $PackageName -Publisher $Publisher
    return $result
}

function Export-HsaVisualAssets {
    param([Parameter(Mandatory=$true)][string]$IconPath,[Parameter(Mandatory=$true)][string]$OutputDirectory)
    Add-Type -AssemblyName System.Drawing
    $bytes=[IO.File]::ReadAllBytes($IconPath)
    $count=[BitConverter]::ToUInt16($bytes,4);$best=$null
    for($i=0;$i -lt $count;$i++){$entry=6+16*$i;$size=[int]$bytes[$entry];if($size -eq 0){$size=256};if($null -eq $best -or $size -gt $best.Size){$best=@{Size=$size;Length=[BitConverter]::ToUInt32($bytes,$entry+8);Offset=[BitConverter]::ToUInt32($bytes,$entry+12)}}}
    if($null -eq $best -or $best.Size -lt 150){throw 'Production ICO must include a large PNG artwork frame.'}
    $stream=New-Object IO.MemoryStream(,$bytes[([int]$best.Offset)..([int]($best.Offset+$best.Length-1))])
    $source=[Drawing.Bitmap]::FromStream($stream)
    try{
      New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
      foreach($asset in @(@{Name='StoreLogo.png';Size=50},@{Name='Square150x150Logo.png';Size=150},@{Name='Square44x44Logo.png';Size=44})){
        $bitmap=New-Object Drawing.Bitmap($asset.Size,$asset.Size)
        $graphics=[Drawing.Graphics]::FromImage($bitmap)
        try{$graphics.Clear([Drawing.Color]::Transparent);$graphics.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic;$graphics.DrawImage($source,0,0,$asset.Size,$asset.Size);$bitmap.Save((Join-Path $OutputDirectory $asset.Name),[Drawing.Imaging.ImageFormat]::Png)}finally{$graphics.Dispose();$bitmap.Dispose()}
      }
    }finally{$source.Dispose();$stream.Dispose()}
}

Export-ModuleMember -Function ConvertTo-MsixPackageVersion,ConvertTo-StorePackageVersion,Assert-HsaPackageManifest,New-HsaPackageManifest,Export-HsaVisualAssets
