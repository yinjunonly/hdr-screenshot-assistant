$ErrorActionPreference = 'Stop'

$repositoryRoot = Split-Path -Parent $PSScriptRoot
$contractPath = Join-Path $PSScriptRoot 'site-contract-tests.ps1'
$temporaryRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("hsa-site-contract-" + [guid]::NewGuid().ToString('N'))
$utf8NoBom = [System.Text.UTF8Encoding]::new($false)

function New-MutationFixture {
    param([string]$Name)

    $fixtureRoot = Join-Path $temporaryRoot $Name
    New-Item -ItemType Directory -Path $fixtureRoot | Out-Null
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'docs') -Destination (Join-Path $fixtureRoot 'docs') -Recurse
    New-Item -ItemType Directory -Path (Join-Path $fixtureRoot 'store') | Out-Null
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'store\listing-draft.md') -Destination (Join-Path $fixtureRoot 'store\listing-draft.md')
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'README.md') -Destination (Join-Path $fixtureRoot 'README.md')
    return $fixtureRoot
}

function Set-FixtureText {
    param([string]$Path, [string]$Text)

    if ((Get-Content -Raw -LiteralPath $Path) -ceq $Text) { throw "Mutation made no change: $Path" }
    [System.IO.File]::WriteAllText($Path, $Text, $utf8NoBom)
}

function Remove-ValidatedFixture {
    param([string]$Path)
    $resolved = [IO.Path]::GetFullPath($Path)
    $expected = [IO.Path]::GetFullPath($temporaryRoot)
    $tempParent = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
    if ((Split-Path -Parent $expected) -cne $tempParent -or (Split-Path -Leaf $expected) -notmatch '^hsa-site-contract-[a-f0-9]{32}$' -or ($resolved -cne $expected -and -not $resolved.StartsWith($expected + '\', [StringComparison]::Ordinal))) { throw "Unsafe fixture cleanup target: $Path" }
    if (Test-Path -LiteralPath $resolved) { Remove-Item -LiteralPath $resolved -Recurse -Force }
}

function Assert-ContractRejects {
    param(
        [string]$Name,
        [string]$ExpectedError,
        [scriptblock]$Mutate
    )

    $fixtureRoot = New-MutationFixture -Name $Name
    try {
        & $Mutate $fixtureRoot
        $failure = $null
        try {
            & $contractPath -RepositoryRoot $fixtureRoot
        } catch {
            $failure = $_.Exception.Message
        }

        if ($null -eq $failure) {
            throw "Contract accepted mutation '$Name'."
        }
        if ($failure -notmatch $ExpectedError) {
            throw "Mutation '$Name' failed for an unexpected reason: $failure"
        }
        Write-Host "PASS: mutation rejected: $Name"
    } finally {
        if (Test-Path -LiteralPath $fixtureRoot) {
            Remove-ValidatedFixture -Path $fixtureRoot
        }
    }
}

try {
    $publicFiles=@(& (Join-Path $repositoryRoot 'store\public-source-files.ps1'))
    if(@($publicFiles | Where-Object {$_.Path -ceq 'docs/.nojekyll'}).Count -ne 1){throw 'Static Pages marker must be in the explicit public allowlist.'}
    & $contractPath -RepositoryRoot $repositoryRoot

    Assert-ContractRejects -Name 'missing-static-pages-marker' -ExpectedError 'Required Task 5 material is absent:.*\.nojekyll' -Mutate {
        param($fixtureRoot)
        Remove-Item -LiteralPath (Join-Path $fixtureRoot 'docs\.nojekyll') -Force
    }

    Assert-ContractRejects -Name 'privacy-old-product-cid' -ExpectedError 'Forbidden full-product CID.*privacy\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\privacy.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<p data-cid=""product-page-en-hdr-screenshot"">legacy</p>")
    }

    Assert-ContractRejects -Name 'support-remote-tracking-image' -ExpectedError 'Forbidden remote HTML URL.*support\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\support.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<img src=""https://tracker.invalid/pixel.png"">")
    }

    Assert-ContractRejects -Name 'support-protocol-relative-stylesheet' -ExpectedError 'Forbidden remote HTML URL.*support\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\support.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<link rel=""stylesheet"" href=""//tracker.invalid/site.css"">")
    }

    Assert-ContractRejects -Name 'privacy-entity-encoded-href' -ExpectedError 'Forbidden remote HTML URL.*privacy\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\privacy.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<a href=""https&#58;//tracker.invalid/site.css"">bad</a>")
    }

    Assert-ContractRejects -Name 'support-entity-encoded-tab-href' -ExpectedError 'Forbidden remote HTML URL.*support\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\support.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<a href=""https&#9;://tracker.invalid/site.css"">bad</a>")
    }

    Assert-ContractRejects -Name 'privacy-later-https-srcset-candidate' -ExpectedError 'Forbidden remote srcset candidate.*privacy\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\privacy.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<img src=""/images/local.png"" srcset=""/images/local.png 1x, https://tracker.invalid/pixel.png 2x"">")
    }

    Assert-ContractRejects -Name 'support-later-protocol-relative-srcset-candidate' -ExpectedError 'Forbidden remote srcset candidate.*support\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\support.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<img src=""/images/local.png"" srcset=""/images/local.png 1x, //tracker.invalid/pixel.png 2x"">")
    }

    Assert-ContractRejects -Name 'privacy-later-entity-encoded-https-srcset-candidate' -ExpectedError 'Forbidden remote srcset candidate.*privacy\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\privacy.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<img src=""/images/local.png"" srcset=""/images/local.png 1x, https&#58;//tracker.invalid/pixel.png 2x"">")
    }

    Assert-ContractRejects -Name 'support-later-entity-encoded-protocol-relative-srcset-candidate' -ExpectedError 'Forbidden remote srcset candidate.*support\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\support.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<img src=""/images/local.png"" srcset=""/images/local.png 1x, /&#x2f;tracker.invalid/pixel.png 2x"">")
    }

    Assert-ContractRejects -Name 'privacy-later-entity-encoded-linefeed-srcset-candidate' -ExpectedError 'Forbidden remote srcset candidate.*privacy\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\privacy.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<img src=""/images/local.png"" srcset=""/images/local.png 1x, https&#10;://tracker.invalid/pixel.png 2x"">")
    }

    Assert-ContractRejects -Name 'privacy-remote-css-import' -ExpectedError 'Forbidden remote CSS import.*privacy\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\privacy.html'
        $cssImport = '@import ' + [char]34 + 'https://tracker.invalid/site.css' + [char]34 + ';</style>'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('</style>', $cssImport))
    }

    Assert-ContractRejects -Name 'support-entity-encoded-css-import' -ExpectedError 'Forbidden remote CSS import.*support\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\support.html'
        $cssImport = '@import ' + [char]34 + 'https&#58;//tracker.invalid/site.css' + [char]34 + ';</style>'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('</style>', $cssImport))
    }

    Assert-ContractRejects -Name 'privacy-entity-encoded-carriage-return-css-import' -ExpectedError 'Forbidden remote CSS import.*privacy\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\privacy.html'
        $cssImport = '@import ' + [char]34 + 'https&#13;://tracker.invalid/site.css' + [char]34 + ';</style>'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('</style>', $cssImport))
    }

    Assert-ContractRejects -Name 'privacy-entity-encoded-inline-css-url' -ExpectedError 'Forbidden remote CSS URL.*privacy\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\privacy.html'
        $bodyWithStyle = '<body style=' + [char]34 + 'background-image:url(/&#x2f;tracker.invalid/pixel.png)' + [char]34 + '>'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('<body>', $bodyWithStyle))
    }

    Assert-ContractRejects -Name 'privacy-store-domain-text' -ExpectedError 'Microsoft Store domain must not appear.*privacy\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\privacy.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<p>https://apps.microsoft.com/detail/not-created</p>")
    }

    Assert-ContractRejects -Name 'privacy-inline-handler' -ExpectedError 'Forbidden inline event handler.*privacy\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\privacy.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<button onclick=""void 0"">bad</button>")
    }

    Assert-ContractRejects -Name 'support-unexpected-hsa-cid' -ExpectedError 'Unexpected campaign ID.*support\.html' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\support.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n<p data-cid=""hsa-store-en"">bad</p>")
    }

    Assert-ContractRejects -Name 'sitemap-external-location' -ExpectedError 'Sitemap contains a non-screenshot-app URL' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\sitemap.xml'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('https://yinjunonly.github.io/hdr-screenshot-assistant/privacy.html', 'https://example.invalid/privacy.html'))
    }

    Assert-ContractRejects -Name 'sitemap-entity-encoded-tab-href' -ExpectedError 'Forbidden remote HTML URL in sitemap' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\sitemap.xml'
        $urlElement = '<url href=' + [char]34 + 'https&#9;://tracker.invalid/pixel.png' + [char]34 + ' '
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('<urlset ', $urlElement))
    }

    Assert-ContractRejects -Name 'store-action-wrong-product' -ExpectedError 'Forbidden remote HTML URL' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('9N9ZRJ2FKKS9', '9NKSVCPJL35J'))
    }

    Assert-ContractRejects -Name 'store-action-outdated-awaiting-status' -ExpectedError 'must not describe the published app as awaiting release' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        $content = Get-Content -Raw -LiteralPath $path
        $content = $content.Replace('Available now', 'Microsoft Store - awaiting availability')
        Set-FixtureText -Path $path -Text $content
    }

    Assert-ContractRejects -Name 'store-action-missing-available-label' -ExpectedError 'Published Store actions must retain available' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) -replace '(?i)Available now', 'Windows app')
    }

    Assert-ContractRejects -Name 'store-note-outdated-reserved-status' -ExpectedError 'must not describe the published app as awaiting release' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('Available now', 'The product is reserved'))
    }

    Assert-ContractRejects -Name 'store-note-outdated-certification-status' -ExpectedError 'must not describe the published app as awaiting release' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('Available now', 'The product is in certification'))
    }

    Assert-ContractRejects -Name 'homepage-outcome-missing-hdr-on' -ExpectedError 'Homepage headline must lead with keeping HDR on' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('Keep HDR on.<br><span>Reduce washed-out screenshots.</span>', 'Get clearer screenshots.'))
    }

    Assert-ContractRejects -Name 'homepage-introduction-all-monitor-claim' -ExpectedError 'Homepage introduction must describe primary-screen capture' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('Capture a region or your whole primary screen,', 'Capture all monitors,'))
    }

    Assert-ContractRejects -Name 'homepage-missing-calibrated-output-boundary' -ExpectedError 'Homepage must retain the calibrated output' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('exact HDR reproduction is not guaranteed', 'exact HDR reproduction is guaranteed'))
    }

    Assert-ContractRejects -Name 'missing-local-css' -ExpectedError 'Required local dependency is absent: styles.css' -Mutate {
        param($fixtureRoot)
        Remove-Item -LiteralPath (Join-Path $fixtureRoot 'docs/styles.css') -Force
    }
    Assert-ContractRejects -Name 'missing-local-screenshot' -ExpectedError 'Required local dependency is absent or case-mismatched' -Mutate {
        param($fixtureRoot)
        Remove-Item -LiteralPath (Join-Path $fixtureRoot 'docs/assets/product/settings-dark-en.png') -Force
    }
    Assert-ContractRejects -Name 'missing-local-readme-only-screenshot' -ExpectedError 'Required local dependency is absent or case-mismatched' -Mutate {
        param($fixtureRoot)
        Remove-Item -LiteralPath (Join-Path $fixtureRoot 'docs/assets/product/settings-light-zh.png') -Force
    }

    # Each fixture changes a real linked dependency, not an unconsumed decoy.
    $dependencyMutations = @(
        @{ Name='linked-css-remote-import'; File='docs/styles.css'; Addition='@import "https://tracker.invalid/font.css";'; Error='Forbidden remote CSS import.*local dependency' },
        @{ Name='linked-css-protocol-relative-url'; File='docs/styles.css'; Addition='body { background: url(//tracker.invalid/pixel); }'; Error='Forbidden remote CSS URL.*local dependency' },
        @{ Name='linked-css-missing-local-url'; File='docs/styles.css'; Addition='body { background: url(assets/missing.png); }'; Error='Required local dependency is absent or case-mismatched' },
        @{ Name='linked-css-root-escape'; File='docs/styles.css'; Addition='body { background: url(../README.md); }'; Error='Local dependency escapes public root' },
        @{ Name='badge-svg-script'; File='docs/assets/store-badge-en.svg'; Addition='<script>alert(1)</script>'; Error='Forbidden script element.*local dependency' },
        @{ Name='badge-svg-inline-handler'; File='docs/assets/store-badge-en.svg'; Addition='<g onclick="void 0"/>'; Error='Forbidden inline event handler.*local dependency' },
        @{ Name='badge-svg-remote-image'; File='docs/assets/store-badge-en.svg'; Addition='<image href="https://tracker.invalid/pixel.png"/>'; Error='Unsafe SVG resource' },
        @{ Name='readme-badge-svg-remote-css'; File='docs/assets/store-badge-zh.svg'; Addition='<style>@import "//tracker.invalid/site.css";</style>'; Error='Forbidden remote CSS import.*local dependency' },
        @{ Name='app-icon-svg-foreign-object'; File='docs/favicon.svg'; Addition='<foreignObject><p>unsafe</p></foreignObject>'; Error='Unsafe SVG content' }
    )
    foreach ($mutationCase in $dependencyMutations) {
        Assert-ContractRejects -Name $mutationCase.Name -ExpectedError $mutationCase.Error -Mutate {
            param($fixtureRoot)
            $path = Join-Path $fixtureRoot $mutationCase.File
            $content = Get-Content -Raw -LiteralPath $path
            if ($mutationCase.File.EndsWith('.svg')) { $content = $content.Replace('</svg>', $mutationCase.Addition + '</svg>') }
            else { $content += "`n" + $mutationCase.Addition }
            Set-FixtureText -Path $path -Text $content
        }
    }

    $pageMutations = @(
        @{ Name='homepage-preview-marker'; Old='</body>'; New='<div class="preview-bar">Visual preview</div></body>'; Error='Forbidden prototype or private path' },
        @{ Name='homepage-noindex'; Old='</head>'; New='<meta name="robots" content="noindex"></head>'; Error='Forbidden prototype or private path' },
        @{ Name='homepage-private-path'; Old='</body>'; New='<a href="obj/private/report.md">report</a></body>'; Error='Forbidden prototype or private path' },
        @{ Name='homepage-screenshot-case-mismatch'; Old='assets/product/settings-dark-en.png'; New='assets/product/Settings-dark-en.png'; Error='Required local dependency is absent or case-mismatched' },
        @{ Name='homepage-third-store-cta'; Old='</body>'; New='<a href="https://apps.microsoft.com/detail/9N9ZRJ2FKKS9?cid=hsa-page-en">extra</a></body>'; Error='Store actions must be exactly two' },
        @{ Name='homepage-missing-cta-campaign'; Old='data-cid="hsa-page-en"'; New=''; Error='Store actions must be exactly two' },
        @{ Name='homepage-replaced-store-badge'; Old='src="assets/store-badge-en.svg"'; New='src="favicon.svg"'; Error='Store actions must use the confirmed' }
    )
    foreach ($mutationCase in $pageMutations) {
        Assert-ContractRejects -Name $mutationCase.Name -ExpectedError $mutationCase.Error -Mutate {
            param($fixtureRoot)
            $path = Join-Path $fixtureRoot 'docs/index.html'
            Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace($mutationCase.Old, $mutationCase.New))
        }
    }

    $localizedMutations = @(
        @{ Name='chinese-wrong-campaign'; File='docs/zh-cn.html'; Old='hsa-page-zh'; New='hsa-page-en'; Error='Forbidden remote HTML URL' },
        @{ Name='chinese-wrong-canonical'; File='docs/zh-cn.html'; Old='rel="canonical" href="https://yinjunonly.github.io/hdr-screenshot-assistant/zh-cn.html"'; New='rel="canonical" href="https://yinjunonly.github.io/hdr-screenshot-assistant/"'; Error='Chinese landing page must retain' },
        @{ Name='chinese-wrong-comparison'; File='docs/zh-cn.html'; Old='assets/product/hdr-comparison-zh.png'; New='assets/product/hdr-comparison-en.png'; Error='Landing page must show and link' },
        @{ Name='chinese-missing-demo-boundary'; File='docs/zh-cn.html'; Old='SDR PNG'; New='HDR PNG'; Error='Chinese landing page must retain' },
        @{ Name='english-missing-demo-boundary'; File='docs/index.html'; Old='Processing demonstration, not a desktop capture'; New='Desktop capture'; Error='English landing page must retain' },
        @{ Name='sitemap-missing-chinese'; File='docs/sitemap.xml'; Old='https://yinjunonly.github.io/hdr-screenshot-assistant/zh-cn.html'; New='https://yinjunonly.github.io/hdr-screenshot-assistant/support.html'; Error='Sitemap must include' },
        @{ Name='readme-wrong-chinese-entry'; File='README.md'; Old='https://yinjunonly.github.io/hdr-screenshot-assistant/zh-cn.html'; New='https://yinjunonly.github.io/hdr-screenshot-assistant/'; Error='README must retain localized entry' }
    )
    foreach ($mutationCase in $localizedMutations) {
        Assert-ContractRejects -Name $mutationCase.Name -ExpectedError $mutationCase.Error -Mutate {
            param($fixtureRoot)
            $path = Join-Path $fixtureRoot $mutationCase.File
            Set-FixtureText -Path $path -Text ((Get-Content -Raw -Encoding UTF8 -LiteralPath $path).Replace($mutationCase.Old, $mutationCase.New))
        }
    }
    foreach ($language in @('en','zh')) {
        Assert-ContractRejects -Name "missing-comparison-$language" -ExpectedError 'Required local dependency is absent or case-mismatched' -Mutate {
            param($fixtureRoot)
            Remove-Item -LiteralPath (Join-Path $fixtureRoot "docs/assets/product/hdr-comparison-$language.png") -Force
        }
    }

    Assert-ContractRejects -Name 'readme-wrong-store-product' -ExpectedError 'README must retain the confirmed en product badge' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'README.md'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('9N9ZRJ2FKKS9', '9NKSVCPJL35J'))
    }
    Assert-ContractRejects -Name 'readme-wrong-image-root' -ExpectedError 'README must use exactly the nine approved' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'README.md'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('docs/assets/product/', 'assets/product/'))
    }
    Assert-ContractRejects -Name 'readme-remote-markdown-image' -ExpectedError 'README must use exactly the nine approved' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'README.md'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path) + "`n![tracking](https://tracker.invalid/pixel.png)")
    }
} finally {
    if (Test-Path -LiteralPath $temporaryRoot) {
        Remove-ValidatedFixture -Path $temporaryRoot
    }
}

Write-Host 'PASS: site-contract mutation regressions'
