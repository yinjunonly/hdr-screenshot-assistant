param(
    [string]$RepositoryRoot = (Split-Path -Parent $PSScriptRoot)
)

$ErrorActionPreference = 'Stop'

$repositoryRoot = (Resolve-Path -LiteralPath $RepositoryRoot).Path
$docsPath = Join-Path $repositoryRoot 'docs'
$homePath = Join-Path $docsPath 'index.html'
$chinesePath = Join-Path $docsPath 'zh-cn.html'
$listingPath = Join-Path $repositoryRoot 'store\listing-draft.md'
$privacyPath = Join-Path $docsPath 'privacy.html'
$supportPath = Join-Path $docsPath 'support.html'
$sitemapPath = Join-Path $docsPath 'sitemap.xml'
$faviconPath = Join-Path $docsPath 'favicon.svg'
$staticPagesMarker=Join-Path $docsPath '.nojekyll'
$readmePath = Join-Path $repositoryRoot 'README.md'

foreach ($requiredPath in @($homePath, $chinesePath, $listingPath, $privacyPath, $supportPath, $sitemapPath, $faviconPath, $staticPagesMarker, $readmePath)) {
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
    $htmlByName[$htmlFile.Name] = Get-Content -Raw -Encoding UTF8 -LiteralPath $htmlFile.FullName
}

$homepageContent = $htmlByName['index.html']
$listing = Get-Content -Raw -LiteralPath $listingPath
$privacy = $htmlByName['privacy.html']
$support = $htmlByName['support.html']
$sitemap = Get-Content -Raw -LiteralPath $sitemapPath

# The approved design is self-contained: its stylesheet must ship beside the page.
if ($homepageContent -notmatch '(?is)<link\b[^>]*rel="stylesheet"[^>]*href="styles\.css"[^>]*>') {
    throw 'Homepage must load the shipped local styles.css dependency.'
}
if (-not (Test-Path -LiteralPath (Join-Path $docsPath 'styles.css') -PathType Leaf)) {
    throw 'Required local dependency is absent: styles.css'
}

$forbiddenSitePatterns = @(
    @{ Name = 'full-product name'; Pattern = '(?i)HDR SDR Brightness Assistant' },
    @{ Name = 'full-product CID'; Pattern = '(?i)product-page-en-hdr-screenshot' },
    @{ Name = 'script element'; Pattern = '(?i)<script\b' },
    @{ Name = 'inline event handler'; Pattern = '(?i)\son[a-z][a-z0-9-]*\s*=' },
    @{ Name = 'prototype or private path'; Pattern = '(?i)visual preview|preview-bar|readme-preview|noindex|(?:obj|output)[/\\]|file:|[a-z]:\\|\.playwright|AI_HANDOFF|handover\.md|assets-provenance' },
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

    $decodedValue = (Normalize-UrlValue -Value $Value) -replace '(?s)/\*.*?\*/', ''
    foreach ($forbidden in $remoteCssPatterns) {
        if ($decodedValue -match $forbidden.Pattern) {
            throw "Forbidden $($forbidden.Name) in $Scope"
        }
    }
    if ($decodedValue -match '(?i)(?:javascript|vbscript|data)\s*:|expression\s*\(|\\[0-9a-f]{1,6}\s?') {
        throw "Unsafe CSS content in $Scope"
    }
}

# Resolve browser-relative dependencies inside an exact, case-sensitive public root.
# Checking every segment catches paths that work on Windows but fail on Pages.
function Resolve-PublicDependency {
    param([string]$Value, [string]$BaseDirectory, [string]$PublicRoot)

    $value = Normalize-UrlValue -Value $Value
    if ($value -match '^#') { return }
    if ($value -match '^(?:[a-z][a-z0-9+.-]*:|//|/)' -or $value -match '\\') {
        throw "Unsafe local dependency URL: $value"
    }
    $pathPart = [uri]::UnescapeDataString(($value -split '[?#]', 2)[0])
    $target = [IO.Path]::GetFullPath((Join-Path $BaseDirectory $pathPart))
    $root = [IO.Path]::GetFullPath($PublicRoot).TrimEnd('\')
    if (-not $target.StartsWith($root + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw "Local dependency escapes public root: $value"
    }
    $current = $root
    foreach ($segment in $target.Substring($root.Length + 1).Split('\')) {
        $entry = @(Get-ChildItem -LiteralPath $current -Force | Where-Object { $_.Name -ceq $segment })
        if ($entry.Count -ne 1) { throw "Required local dependency is absent or case-mismatched: $value" }
        $current = $entry[0].FullName
    }
    if (-not (Test-Path -LiteralPath $current -PathType Leaf)) { throw "Local dependency is not a file: $value" }
    return $current
}

$checkedDependencies = @{}
function Assert-LocalDependency {
    param([string]$Value, [string]$BaseDirectory, [string]$PublicRoot)

    $dependency = Resolve-PublicDependency -Value $Value -BaseDirectory $BaseDirectory -PublicRoot $PublicRoot
    if (-not $dependency -or $checkedDependencies.ContainsKey($dependency)) { return }
    $checkedDependencies[$dependency] = $true
    $extension = [IO.Path]::GetExtension($dependency)
    if ($extension -notin @('.css', '.svg')) { return }
    $content = Get-Content -Raw -Encoding UTF8 -LiteralPath $dependency
    foreach ($forbidden in $forbiddenSitePatterns) {
        if ($content -match $forbidden.Pattern) { throw "Forbidden $($forbidden.Name) in local dependency: $Value" }
    }
    Assert-NoRemoteCssValue -Value $content -Scope "local dependency: $Value"
    if ($extension -eq '.svg') {
        if ($content -match '(?i)<!DOCTYPE|<!ENTITY|<foreignObject\b|<animate\b|<set\b') { throw "Unsafe SVG content in local dependency: $Value" }
        foreach ($url in Get-AttributeValues -Content $content -AttributeNames @('href', 'xlink:href', 'src')) {
            if ((Normalize-UrlValue $url) -notmatch '^#') { throw "Unsafe SVG resource in local dependency: $Value" }
        }
        [xml]$svg = $content
        if ($svg.DocumentElement.LocalName -cne 'svg') { throw "Invalid SVG dependency: $Value" }
    }
    foreach ($match in [regex]::Matches($content, '(?is)url\(\s*["'']?(?<url>[^)"'']+)["'']?\s*\)|@import\s+["''](?<url>[^"'']+)["'']')) {
        Assert-LocalDependency -Value $match.Groups['url'].Value.Trim() -BaseDirectory (Split-Path -Parent $dependency) -PublicRoot $PublicRoot
    }
}

foreach ($page in $htmlFiles) {
    $pageContent = $htmlByName[$page.Name]
    foreach ($forbidden in $forbiddenSitePatterns) {
        if ($pageContent -match $forbidden.Pattern) {
            throw "Forbidden $($forbidden.Name) in shipped HTML page: $($page.Name)"
        }
    }
    $landingPage = $page.Name -in @('index.html', 'zh-cn.html')
    $expectedCid = if ($page.Name -eq 'zh-cn.html') { 'hsa-page-zh' } else { 'hsa-page-en' }
    if (-not $landingPage -and $pageContent -match '(?i)\b(?:apps\.microsoft\.com|microsoft\.com/store)\b') {
        throw "Microsoft Store domain must not appear before the product URL exists: $($page.Name)"
    }

    foreach ($attributeValue in Get-AttributeValues -Content $pageContent -AttributeNames $remoteAttributeNames) {
        $normalized=Normalize-UrlValue -Value $attributeValue
        $approved=$normalized -cmatch '^https://yinjunonly\.github\.io/hdr-screenshot-assistant/(?:|zh-cn\.html|privacy\.html|support\.html)$' -or $normalized -ceq 'https://github.com/yinjunonly/hdr-screenshot-assistant/issues' -or ($landingPage -and $normalized -cin @('https://github.com/yinjunonly/hdr-screenshot-assistant', "https://apps.microsoft.com/detail/9N9ZRJ2FKKS9?cid=$expectedCid"))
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
        foreach ($match in [regex]::Matches($cssValue, '(?is)url\(\s*["'']?(?<url>[^)"'']+)["'']?\s*\)|@import\s+["''](?<url>[^"'']+)["'']')) {
            Assert-LocalDependency -Value $match.Groups['url'].Value.Trim() -BaseDirectory $docsPath -PublicRoot $docsPath
        }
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

    foreach ($tag in [regex]::Matches($pageContent, '(?is)<(?:img|link|source|video|audio|object|iframe|embed)\b[^>]*>')) {
        $names = @('src', 'poster', 'data')
        if ($tag.Value -match '(?is)^<link\b' -and $tag.Value -notmatch '(?i)rel="(?:canonical|alternate)"') { $names += 'href' }
        foreach ($value in Get-AttributeValues -Content $tag.Value -AttributeNames $names) {
            Assert-LocalDependency -Value $value -BaseDirectory $docsPath -PublicRoot $docsPath
        }
    }
    foreach ($value in $srcsetValues) {
        foreach ($candidate in ((Normalize-UrlValue $value) -split ',')) {
            Assert-LocalDependency -Value (($candidate.Trim() -split '\s+')[0]) -BaseDirectory $docsPath -PublicRoot $docsPath
        }
    }
    foreach ($tag in [regex]::Matches($pageContent, '(?is)<a\b[^>]*>')) {
        foreach ($value in Get-AttributeValues $tag.Value @('href')) {
            if (Test-RemoteUrlValue $value) { continue }
            if ($value -eq './') { $value = 'index.html' }
            Assert-LocalDependency -Value $value -BaseDirectory $docsPath -PublicRoot $docsPath
        }
    }

    $cidMatches = [regex]::Matches($pageContent, '(?i)\bdata-cid\s*=\s*["''](?<cid>[^"'']+)["'']')
    foreach ($cidMatch in $cidMatches) {
        $cid = $cidMatch.Groups['cid'].Value
        if (-not $landingPage -or $cid -cne $expectedCid) {
            throw "Unexpected campaign ID '$cid' in shipped HTML page: $($page.Name)"
        }
    }

    $hsaMatches = [regex]::Matches($pageContent, '(?i)\bhsa-[a-z0-9-]+\b')
    foreach ($hsaMatch in $hsaMatches) {
        if (-not $landingPage -or $hsaMatch.Value -cne $expectedCid) {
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
if (@($locations | Where-Object { $_ -ceq 'https://yinjunonly.github.io/hdr-screenshot-assistant/zh-cn.html' }).Count -ne 1) { throw 'Sitemap must include the Chinese landing page exactly once.' }

foreach ($language in @('en', 'zh')) {
    $pageName = if ($language -eq 'en') { 'index.html' } else { 'zh-cn.html' }
    $content = $htmlByName[$pageName]
    foreach ($image in @('assets/product/lantern-snipping-tool.webp', 'assets/product/lantern-hdr-assistant.webp')) {
        $imagePattern = [regex]::Escape($image)
        $preview = $image.Replace('.webp', '-preview.webp')
        $previewPattern = [regex]::Escape($preview)
        $linkedImages = @([regex]::Matches($content, '(?is)<a\b[^>]*href="' + $imagePattern + '"[^>]*>(?:(?!</?a\b).)*<img\b[^>]*src="' + $previewPattern + '"[^>]*>(?:(?!</?a\b).)*</a>'))
        if (@(Get-AttributeValues $content @('src') | Where-Object { $_ -ceq $preview }).Count -ne 1 -or $linkedImages.Count -ne 1) { throw "Landing page must show and link each approved actual capture separately: $pageName" }
    }
    if ($content -match 'assets/product/hdr-comparison-') { throw "Landing page must not show the superseded processing illustration: $pageName" }
    foreach ($theme in @('dark','light')) {
        if (@(Get-AttributeValues $content @('src')) -cnotcontains "assets/product/settings-$theme-$language.png") { throw "Landing page must retain settings screenshots: $pageName" }
    }
    $cid = "hsa-page-$language"
    $links = @([regex]::Matches($content, '(?is)<a\b[^>]*>.*?</a>') | Where-Object { $_.Value -match 'apps\.microsoft\.com' })
    if ($links.Count -ne 2 -or @(Get-AttributeValues $content @('data-cid')).Count -ne 2) { throw "Store actions must be exactly two confirmed product badge CTAs: $pageName" }
    foreach ($link in $links) {
        if ($link.Value -notmatch ('data-cid="' + $cid + '"') -or $link.Value -notmatch ('src="assets/store-badge-' + $language + '\.svg"')) { throw "Store actions must use the confirmed localized badge and campaign: $pageName" }
    }
    if ($content -notmatch 'href="styles\.css"' -or $content -notmatch 'hreflang="zh-CN"' -or $content -notmatch 'hreflang="en"') { throw "Landing page must retain local styling and language links: $pageName" }
}
$chinese = $htmlByName['zh-cn.html']
if ($chinese -notmatch '<html lang="zh-CN">' -or $chinese -notmatch 'rel="canonical" href="https://yinjunonly\.github\.io/hdr-screenshot-assistant/zh-cn\.html"' -or $chinese -notmatch 'SDR PNG' -or $chinese -notmatch 'Windows HDR Calibration' -or $chinese -notmatch '\u4e3b\u663e\u793a\u5668\u540e\u8bf7\u91cd\u542f') { throw 'Chinese landing page must retain locale, canonical, demonstration, purchase and output boundaries.' }
foreach ($pageName in @('index.html', 'zh-cn.html')) {
    $note = [regex]::Match($htmlByName[$pageName], '(?is)<figcaption\b[^>]*class="comparison-note"[^>]*>(?<text>.*?)</figcaption>').Groups['text'].Value
    $patterns = if ($pageName -eq 'index.html') { @('capture|screenshot', 'same HDR scene', 'two .*tools') } else { @('\u622a\u56fe|\u622a\u5c4f', '\u540c\u4e00 HDR \u753b\u9762', '\u4e24\u79cd.*\u5de5\u5177') }
    foreach ($pattern in $patterns) { if ($note -notmatch $pattern) { throw "Landing page comparison note must retain same-scene capture attribution: $pageName" } }
    $comparison = [regex]::Match($htmlByName[$pageName], '(?is)<figure\b[^>]*id="comparison"[^>]*>.*?</figure>').Value
    if ($comparison -notmatch 'Snipping Tool|Windows \u622a\u56fe\u5de5\u5177' -or $comparison -notmatch 'HDR Screenshot Assistant|HDR \u622a\u56fe\u52a9\u624b') { throw "Landing page comparison must identify both capture tools: $pageName" }
    $outputPatterns = if ($pageName -eq 'index.html') { @('SDR PNG', 'results (?:vary|depend)', 'settings', 'calibration') } else { @('SDR PNG', '\u6548\u679c\u53d6\u51b3|\u6548\u679c\u4f1a\u968f', '\u8bbe\u7f6e', '\u6821\u51c6') }
    foreach ($pattern in $outputPatterns) { if ($htmlByName[$pageName] -notmatch $pattern) { throw "Landing page must retain SDR and variable-result limitations: $pageName" } }
    $purchaseSummary = if ($pageName -eq 'index.html') { '[^<]*\btrial\b[^<]*' } else { '[^<]*\u8bd5\u7528[^<]*' }
    $purchaseFaqs = @([regex]::Matches($htmlByName[$pageName], '(?is)<details\b[^>]*>\s*<summary\b[^>]*>' + $purchaseSummary + '</summary>\s*<p\b[^>]*>(?<answer>.*?)</p>\s*</details>'))
    if ($purchaseFaqs.Count -ne 1) { throw "Landing page must retain one purchase FAQ: $pageName" }
    $answer = $purchaseFaqs[0].Groups['answer'].Value -replace '<[^>]+>', ' '
    $purchasePatterns = if ($pageName -eq 'index.html') { @('one-time purchase', 'no trial') } else { @('\u4e00\u6b21\u6027(?:\u4ed8\u8d39)?\u8d2d\u4e70', '\u65e0\u8bd5\u7528|\u4e0d\u63d0\u4f9b\u8bd5\u7528') }
    foreach ($pattern in $purchasePatterns) { if ($answer -notmatch $pattern) { throw "Purchase FAQ answer must disclose one-time purchase and no trial: $pageName" } }
    foreach ($link in [regex]::Matches($htmlByName[$pageName], '(?is)<a\b[^>]*class="ghost"[^>]*>.*?</a>')) {
        if ($link.Value -match '[\u2190-\u21ff\u2794\u27a1]') { throw "Text CTAs must not contain decorative arrows: $pageName" }
    }
}

if ($homepageContent -notmatch 'HDR Screenshot Assistant') { throw 'Homepage product name missing.' }
# Copy may change without changing the product contract. Check the accessible
# headline and capture scope instead of freezing a particular advertising line.
foreach ($pageName in @('index.html', 'zh-cn.html')) {
    $content = $htmlByName[$pageName]
    $headlines = @([regex]::Matches($content, '(?is)<h1\b[^>]*id="headline"[^>]*>(?<text>.*?)</h1>'))
    if ($headlines.Count -ne 1 -or [regex]::Matches($content, '(?is)<h1\b').Count -ne 1 -or $content -notmatch 'aria-labelledby="headline"') { throw "Landing page must retain one accessible product headline: $pageName" }
    $headlineText = [System.Net.WebUtility]::HtmlDecode(($headlines[0].Groups['text'].Value -replace '<[^>]+>', ' '))
    if ($headlineText -notmatch 'HDR' -or $headlineText -notmatch 'Screenshot|screenshots|\u622a\u56fe') { throw "Landing page headline must identify the HDR screenshot purpose: $pageName" }
    $lead = [regex]::Match($content, '(?is)<p\b[^>]*class="lead"[^>]*>(?<text>.*?)</p>').Groups['text'].Value -replace '<[^>]+>', ' '
    $scope = if ($pageName -eq 'index.html') { 'primary screen' } else { '\u4e3b\u663e\u793a\u5668|\u4e3b\u5c4f' }
    $copy = if ($pageName -eq 'index.html') { '\bcopy\b' } else { '\u590d\u5236' }
    $save = if ($pageName -eq 'index.html') { '\bsave\b' } else { '\u4fdd\u5b58|\u5b58\u6210' }
    $visibleParagraphs = ([regex]::Matches($content, '(?is)<p\b[^>]*>(?<text>.*?)</p>') | ForEach-Object { $_.Groups['text'].Value -replace '<[^>]+>', ' ' }) -join ' '
    $share = if ($pageName -eq 'index.html') { '\b(?:copy|paste)\b' } else { '\u590d\u5236|\u7c98\u8d34|\u8d34\u5230' }
    if ($visibleParagraphs -notmatch $scope -or $visibleParagraphs -notmatch $copy -or $lead -notmatch $share -or $lead -notmatch $save -or $lead -notmatch 'PNG') { throw "Landing page must disclose primary-screen capture and introduce copy/paste or save PNG sharing: $pageName" }
}
if ($homepageContent -notmatch 'exact HDR reproduction is not guaranteed' -or $homepageContent -notmatch 'Does it preserve the full HDR image\?</summary><p>No\.' -or $homepageContent -notmatch 'does not replace Windows HDR Calibration') { throw 'Homepage must retain the calibrated output and full-HDR limitations.' }
if ($homepageContent -notmatch 'in-memory|captured image') { throw 'Homepage must distinguish image tone adjustment from display controls.' }
if ($homepageContent -notmatch '<link rel="icon" href="favicon\.svg"') { throw 'Homepage must declare the local favicon to avoid a default favicon request.' }
if ($homepageContent -notmatch '<title>HDR Screenshot Assistant</title>' -or $homepageContent -notmatch '<link rel="canonical" href="https://yinjunonly\.github\.io/hdr-screenshot-assistant/">') { throw 'Homepage must retain its production title and canonical URL.' }
if ($homepageContent -notmatch '(?is)<a\b[^>]*class="brand"[^>]*>\s*<img src="favicon\.svg"') { throw 'Homepage brand must use the approved local app icon.' }
foreach ($path in @('assets/product/settings-dark-en.png', 'assets/product/settings-light-en.png')) {
    if (@(Get-AttributeValues $homepageContent @('src')) -cnotcontains $path) { throw "Homepage approved screenshot dependency missing: $path" }
}

$storeLinks=[regex]::Matches($homepageContent,'(?is)<a\b[^>]*data-cid="hsa-page-en"[^>]*>.*?</a>')
$allStoreLinks = @([regex]::Matches($homepageContent, '(?is)<a\b[^>]*>') | Where-Object { $_.Value -match 'apps\.microsoft\.com' })
if($storeLinks.Count -ne 2 -or $allStoreLinks.Count -ne 2 -or @(Get-AttributeValues $homepageContent @('data-cid')).Count -ne 2){throw 'Store actions must be exactly two confirmed product badge CTAs.'}
foreach ($storeLink in $storeLinks) {
    if ($storeLink.Value -notmatch 'href="https://apps\.microsoft\.com/detail/9N9ZRJ2FKKS9\?cid=hsa-page-en"' -or $storeLink.Value -notmatch '<img\b[^>]*src="assets/store-badge-en\.svg"' -or $storeLink.Value -notmatch 'aria-label="Get HDR Screenshot Assistant from Microsoft Store"') { throw 'Store actions must use the confirmed product URL, campaign, local badge and accessible name.' }
}
if($homepageContent -match '(?i)awaiting availability|waiting for (?:availability|release)|product is reserved|in certification|under review|certification and public availability are still being prepared'){throw 'Homepage must not describe the published app as awaiting release, reserved or in certification.'}

$readme = Get-Content -Raw -Encoding UTF8 -LiteralPath $readmePath
if ($readme -match '(?i)awaiting availability|waiting for (?:availability|release)|product is reserved|in certification|under review') { throw 'README must not describe the published app as awaiting release, reserved or in certification.' }
foreach ($forbidden in $forbiddenSitePatterns) {
    if ($readme -match $forbidden.Pattern) { throw "Forbidden $($forbidden.Name) in README." }
}
$expectedReadmeImages = @('docs/favicon.svg', 'docs/assets/store-badge-en.svg', 'docs/assets/store-badge-zh.svg')
foreach ($language in @('en', 'zh')) {
    $expectedReadmeImages += 'docs/assets/product/lantern-snipping-tool-preview.webp', 'docs/assets/product/lantern-hdr-assistant-preview.webp'
    foreach ($theme in @('dark', 'light')) { $expectedReadmeImages += "docs/assets/product/settings-$theme-$language.png" }
    $badgeLink = '<a href="https://apps.microsoft.com/detail/9N9ZRJ2FKKS9?cid=github-readme-' + $language + '"><img src="docs/assets/store-badge-' + $language + '.svg"'
    if (-not $readme.Contains($badgeLink)) { throw "README must retain the confirmed $language product badge and campaign." }
}
$actualReadmeImages = @(Get-AttributeValues $readme @('src'))
foreach ($image in [regex]::Matches($readme, '!\[[^\]]*\]\((?<url>[^)\s]+)')) { $actualReadmeImages += $image.Groups['url'].Value }
if (@(Compare-Object ($expectedReadmeImages | Sort-Object) ($actualReadmeImages | Sort-Object) -CaseSensitive).Count -ne 0) { throw 'README must use exactly the approved repository-relative image paths.' }
foreach ($image in $actualReadmeImages) { Assert-LocalDependency -Value $image -BaseDirectory $repositoryRoot -PublicRoot $repositoryRoot }
foreach ($image in [regex]::Matches($readme, '!\[[^\]]*\]\((?<url>[^)\s]+)')) {
    Assert-LocalDependency -Value $image.Groups['url'].Value -BaseDirectory $repositoryRoot -PublicRoot $repositoryRoot
}
foreach ($url in [regex]::Matches($readme, 'https://apps\.microsoft\.com/[^\s"<>\)]+')) {
    if ($url.Value -cnotin @('https://apps.microsoft.com/detail/9N9ZRJ2FKKS9?cid=github-readme-en', 'https://apps.microsoft.com/detail/9N9ZRJ2FKKS9?cid=github-readme-zh')) { throw 'README Store links must retain the confirmed standalone product and bilingual campaigns.' }
}
if ($readme -notmatch 'https://yinjunonly.github.io/hdr-screenshot-assistant/zh-cn.html' -or $readme -notmatch 'One-time purchase \u00b7 No trial' -or $readme -notmatch '\u4e00\u6b21\u6027\u4ed8\u8d39 \u00b7 \u65e0\u8bd5\u7528') { throw 'README must retain localized entry and purchase boundaries.' }
if ($readme -match '(?i)hdr-comparison-|processing illustration|not a live desktop capture comparison|\u540c\u6e90\u5904\u7406\u793a\u610f|\u5e76\u975e\u684c\u9762\u622a\u56fe\u5b9e\u6d4b\u5bf9\u6bd4') { throw 'README must not retain the superseded processing illustration.' }
foreach ($section in @([regex]::Split($readme, '(?m)^## (?:English|\u4e2d\u6587)\r?$') | Select-Object -Skip 1)) {
    foreach ($tool in @('snipping-tool', 'hdr-assistant')) {
        $preview = "docs/assets/product/lantern-$tool-preview.webp"
        $full = "docs/assets/product/lantern-$tool.webp"
        if ($section -notmatch ('\[!\[[^\]]+\]\(' + [regex]::Escape($preview) + '\)\]\(' + [regex]::Escape($full) + '\)') -or $section -notmatch ('\[(?:Open full-size screenshot|\u67e5\u770b\u539f\u5c3a\u5bf8\u622a\u56fe)\]\(' + [regex]::Escape($full) + '\)')) { throw 'README must pair each approved preview with its own full-size screenshot in both languages.' }
        Assert-LocalDependency -Value $full -BaseDirectory $repositoryRoot -PublicRoot $repositoryRoot
    }
}

if($listing -notmatch 'minimum nonzero regular paid price in each eligible market'){throw 'Approved minimum paid market policy missing.'}
if($listing -match 'US\$0.99-equivalent|CNY ¥7|30-day China-only 50%'){throw 'Obsolete price/promotion policy must not ship.'}
if ($listing -notmatch 'does not preserve a full HDR image|does not preserve full HDR') { throw 'Listing must disclose the full-HDR limitation.' }
if ($listing -notmatch 'does not replace Windows HDR Calibration') { throw 'Listing must disclose the calibration limitation.' }
if ($privacy -notmatch 'without accounts, cloud storage, or telemetry') { throw 'Privacy statement must match the implemented no-account/cloud/telemetry boundary.' }
if($support -notmatch 'https://github.com/yinjunonly/hdr-screenshot-assistant/issues'){throw 'Support must use the approved Issues channel.'}
if($privacy -notmatch 'temporary BMP' -or $privacy -notmatch 'registry' -or $privacy -notmatch 'automatic clipboard'){throw 'Privacy must disclose local storage and automatic clipboard preferences.'}

Write-Host 'PASS: screenshot-app site and Store listing contract'
