param(
    [string]$RepositoryRoot = (Split-Path -Parent $PSScriptRoot)
)

$ErrorActionPreference = 'Stop'

$repositoryRoot = (Resolve-Path -LiteralPath $RepositoryRoot).Path
$docsPath = Join-Path $repositoryRoot 'docs'
$homePath = Join-Path $docsPath 'index.html'
$listingPath = Join-Path $repositoryRoot 'store\listing-draft.md'
$privacyPath = Join-Path $docsPath 'privacy.html'
$supportPath = Join-Path $docsPath 'support.html'
$sitemapPath = Join-Path $docsPath 'sitemap.xml'
$faviconPath = Join-Path $docsPath 'favicon.svg'
$staticPagesMarker=Join-Path $docsPath '.nojekyll'

foreach ($requiredPath in @($homePath, $listingPath, $privacyPath, $supportPath, $sitemapPath, $faviconPath, $staticPagesMarker)) {
    if (-not (Test-Path -LiteralPath $requiredPath)) {
        throw "Required Task 5 material is absent: $requiredPath"
    }
}

$htmlFiles = @(Get-ChildItem -LiteralPath $docsPath -File -Filter '*.html')
if ($htmlFiles.Count -eq 0) {
    throw 'No shipped HTML pages were found.'
}

$htmlByName = @{}
foreach ($htmlFile in $htmlFiles) {
    $htmlByName[$htmlFile.Name] = Get-Content -Raw -LiteralPath $htmlFile.FullName
}

$homepageContent = $htmlByName['index.html']
$listing = Get-Content -Raw -LiteralPath $listingPath
$privacy = $htmlByName['privacy.html']
$support = $htmlByName['support.html']
$sitemap = Get-Content -Raw -LiteralPath $sitemapPath

$forbiddenSitePatterns = @(
    @{ Name = 'full-product name'; Pattern = '(?i)HDR SDR Brightness Assistant' },
    @{ Name = 'full-product CID'; Pattern = '(?i)product-page-en-hdr-screenshot' },
    @{ Name = 'script element'; Pattern = '(?i)<script\b' },
    @{ Name = 'inline event handler'; Pattern = '(?i)\son[a-z][a-z0-9-]*\s*=' },
    @{ Name = 'third-party analytics or cookie service'; Pattern = '(?i)google-analytics|googletagmanager|\bgtag\b|hotjar|mixpanel|cookieconsent|onetrust|data-(?:analytics|tracking|cookie)' }
)
$remoteAttributeNames = @('href', 'src', 'poster', 'action', 'formaction', 'data', 'background', 'cite', 'manifest')
$remoteCssPatterns = @(
    @{ Name = 'remote CSS URL'; Pattern = '(?i)url\(\s*["'']?(?:https?:)?//' },
    @{ Name = 'remote CSS import'; Pattern = '(?i)@import\s+(?:url\(\s*)?["'']?(?:https?:)?//' }
)

function Get-AttributeValues {
    param(
        [string]$Content,
        [string[]]$AttributeNames
    )

    foreach ($attributeName in $AttributeNames) {
        $escapedName = [regex]::Escape($attributeName)
        foreach ($match in [regex]::Matches($Content, '(?is)\b' + $escapedName + '\s*=\s*["''](?<value>.*?)["'']')) {
            $match.Groups['value'].Value
        }
        foreach ($match in [regex]::Matches($Content, '(?is)\b' + $escapedName + '\s*=\s*(?!["''])(?<value>[^\s>]+)')) {
            $match.Groups['value'].Value
        }
    }
}

function Normalize-UrlValue {
    param([string]$Value)

    $decodedValue = [System.Net.WebUtility]::HtmlDecode($Value)
    return ($decodedValue -replace '[\x09\x0A\x0D]', '').Trim()
}

function Test-RemoteUrlValue {
    param([string]$Value)

    return (Normalize-UrlValue -Value $Value) -match '^(?i:(?:https?:)?//)'
}

function Assert-NoRemoteCssValue {
    param(
        [string]$Value,
        [string]$Scope
    )

    $decodedValue = Normalize-UrlValue -Value $Value
    foreach ($forbidden in $remoteCssPatterns) {
        if ($decodedValue -match $forbidden.Pattern) {
            throw "Forbidden $($forbidden.Name) in $Scope"
        }
    }
}

foreach ($page in $htmlFiles) {
    $pageContent = $htmlByName[$page.Name]
    foreach ($forbidden in $forbiddenSitePatterns) {
        if ($pageContent -match $forbidden.Pattern) {
            throw "Forbidden $($forbidden.Name) in shipped HTML page: $($page.Name)"
        }
    }
    if ($page.Name -ne 'index.html' -and $pageContent -match '(?i)\b(?:apps\.microsoft\.com|microsoft\.com/store)\b') {
        throw "Microsoft Store domain must not appear before the product URL exists: $($page.Name)"
    }

    foreach ($attributeValue in Get-AttributeValues -Content $pageContent -AttributeNames $remoteAttributeNames) {
        $normalized=Normalize-UrlValue -Value $attributeValue
        $approved=$normalized -cmatch '^https://yinjunonly\.github\.io/hdr-screenshot-assistant/(?:|privacy\.html|support\.html)$' -or $normalized -ceq 'https://github.com/yinjunonly/hdr-screenshot-assistant/issues' -or ($page.Name -eq 'index.html' -and $normalized -ceq 'https://apps.microsoft.com/detail/9N9ZRJ2FKKS9?cid=hsa-page-en')
        if ((Test-RemoteUrlValue -Value $attributeValue) -and -not $approved) {
            throw "Forbidden remote HTML URL in shipped HTML page: $($page.Name)"
        }
    }

    $cssValues = @(
        [regex]::Matches($pageContent, '(?is)<style\b[^>]*>(?<value>.*?)</style>') |
            ForEach-Object { $_.Groups['value'].Value }
        Get-AttributeValues -Content $pageContent -AttributeNames @('style')
    )
    foreach ($cssValue in $cssValues) {
        Assert-NoRemoteCssValue -Value $cssValue -Scope "shipped HTML page: $($page.Name)"
    }

    $srcsetValues = @(Get-AttributeValues -Content $pageContent -AttributeNames @('srcset'))
    foreach ($srcsetValue in $srcsetValues) {
        $normalizedSrcset = Normalize-UrlValue -Value $srcsetValue
        foreach ($candidate in ($normalizedSrcset -split ',')) {
            $candidateParts = $candidate.Trim() -split '\s+'
            if ($candidateParts.Count -eq 0 -or [string]::IsNullOrWhiteSpace($candidateParts[0])) {
                continue
            }
            if ($candidateParts[0] -match '^(?i:(?:https?:)?//)') {
                throw "Forbidden remote srcset candidate in shipped HTML page: $($page.Name)"
            }
        }
    }

    $cidMatches = [regex]::Matches($pageContent, '(?i)\bdata-cid\s*=\s*["''](?<cid>[^"'']+)["'']')
    foreach ($cidMatch in $cidMatches) {
        $cid = $cidMatch.Groups['cid'].Value
        if ($page.Name -ne 'index.html' -or $cid -ne 'hsa-page-en') {
            throw "Unexpected campaign ID '$cid' in shipped HTML page: $($page.Name)"
        }
    }

    $hsaMatches = [regex]::Matches($pageContent, '(?i)\bhsa-[a-z0-9-]+\b')
    foreach ($hsaMatch in $hsaMatches) {
        if ($page.Name -ne 'index.html' -or $hsaMatch.Value -ne 'hsa-page-en') {
            throw "Unexpected hsa-* marker '$($hsaMatch.Value)' in shipped HTML page: $($page.Name)"
        }
    }
}

foreach ($forbidden in $forbiddenSitePatterns) {
    if ($sitemap -match $forbidden.Pattern) {
        throw "Forbidden $($forbidden.Name) in sitemap."
    }
}
$decodedSitemap = [System.Net.WebUtility]::HtmlDecode($sitemap)
foreach ($attributeValue in Get-AttributeValues -Content $decodedSitemap -AttributeNames $remoteAttributeNames) {
    if (Test-RemoteUrlValue -Value $attributeValue) {
        throw 'Forbidden remote HTML URL in sitemap.'
    }
}
Assert-NoRemoteCssValue -Value $decodedSitemap -Scope 'sitemap.'
if ($sitemap -match '(?i)\bhsa-[a-z0-9-]+\b|\bdata-cid\b') {
    throw 'Sitemap must not contain campaign identifiers.'
}

[xml]$sitemapXml = $sitemap
$sitemapNamespace = New-Object System.Xml.XmlNamespaceManager($sitemapXml.NameTable)
$sitemapNamespace.AddNamespace('sm', 'http://www.sitemaps.org/schemas/sitemap/0.9')
$locations = @($sitemapXml.SelectNodes('//sm:loc', $sitemapNamespace) | ForEach-Object { $_.InnerText })
if ($locations.Count -eq 0) {
    throw 'Sitemap has no URL locations.'
}
foreach ($location in $locations) {
    $normalizedLocation = Normalize-UrlValue -Value $location
    if ($normalizedLocation -notmatch '^https://yinjunonly\.github\.io/hdr-screenshot-assistant/(?:$|[a-z0-9._/-]+$)') {
        throw "Sitemap contains a non-screenshot-app URL: $location"
    }
}

if ($homepageContent -notmatch 'HDR Screenshot Assistant') { throw 'Homepage product name missing.' }
if ($homepageContent -notmatch '(?is)<h1\b[^>]*>\s*Keep HDR on\. Reduce washed-out or blown-out screenshots\.\s*</h1>') { throw 'Homepage headline must lead with keeping HDR on and reducing washed-out or blown-out screenshots.' }
if ($homepageContent -notmatch '(?is)<p class="lede">[^<]*primary screen[^<]*Copy or save a PNG[^<]*</p>') { throw 'Homepage introduction must describe primary-screen capture and copy/save sharing.' }
if ($homepageContent -notmatch 'exact HDR reproduction is not guaranteed' -or $homepageContent -notmatch 'does not preserve a full HDR image or replace Windows HDR Calibration') { throw 'Homepage must retain the calibrated output and full-HDR limitations.' }
if ($homepageContent -notmatch 'in-memory|captured image') { throw 'Homepage must distinguish image tone adjustment from display controls.' }
if ($homepageContent -notmatch '<link rel="icon" href="favicon\.svg">') { throw 'Homepage must declare the local favicon to avoid a default favicon request.' }

$storeLinks=[regex]::Matches($homepageContent,'(?is)<a\b[^>]*data-cid="hsa-page-en"[^>]*>')
if($storeLinks.Count -ne 1 -or $storeLinks[0].Value -notmatch 'href="https://apps\.microsoft\.com/detail/9N9ZRJ2FKKS9\?cid=hsa-page-en"'){throw 'Store action must use exactly the confirmed separate product URL and campaign.'}
if($homepageContent -match '(?i)awaiting availability|waiting for (?:availability|release)|product is reserved|in certification|under review|certification and public availability are still being prepared'){throw 'Homepage must not describe the published app as awaiting release, reserved or in certification.'}
if($homepageContent -notmatch '(?is)<a\b[^>]*data-cid="hsa-page-en"[^>]*>\s*Available on Microsoft Store\s*</a>'){throw 'Published Store action must state Available on Microsoft Store.'}

if($listing -notmatch 'minimum nonzero regular paid price in each eligible market'){throw 'Approved minimum paid market policy missing.'}
if($listing -match 'US\$0.99-equivalent|CNY ¥7|30-day China-only 50%'){throw 'Obsolete price/promotion policy must not ship.'}
if ($listing -notmatch 'does not preserve a full HDR image|does not preserve full HDR') { throw 'Listing must disclose the full-HDR limitation.' }
if ($listing -notmatch 'does not replace Windows HDR Calibration') { throw 'Listing must disclose the calibration limitation.' }
if ($privacy -notmatch 'without accounts, cloud storage, or telemetry') { throw 'Privacy statement must match the implemented no-account/cloud/telemetry boundary.' }
if($support -notmatch 'https://github.com/yinjunonly/hdr-screenshot-assistant/issues'){throw 'Support must use the approved Issues channel.'}
if($privacy -notmatch 'temporary BMP' -or $privacy -notmatch 'registry' -or $privacy -notmatch 'automatic clipboard'){throw 'Privacy must disclose local storage and automatic clipboard preferences.'}

Write-Host 'PASS: screenshot-app site and Store listing contract'
