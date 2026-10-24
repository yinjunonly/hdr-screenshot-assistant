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
    return $fixtureRoot
}

function Set-FixtureText {
    param([string]$Path, [string]$Text)

    [System.IO.File]::WriteAllText($Path, $Text, $utf8NoBom)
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
            Remove-Item -LiteralPath $fixtureRoot -Recurse -Force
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
        $content = $content.Replace('Available on Microsoft Store', 'Microsoft Store - awaiting availability')
        Set-FixtureText -Path $path -Text $content
    }

    Assert-ContractRejects -Name 'store-action-missing-available-label' -ExpectedError 'Published Store action must state Available on Microsoft Store' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('Available on Microsoft Store', 'Open Microsoft Store'))
    }

    Assert-ContractRejects -Name 'store-note-outdated-reserved-status' -ExpectedError 'must not describe the published app as awaiting release' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('Available now.', 'The product is reserved.'))
    }

    Assert-ContractRejects -Name 'store-note-outdated-certification-status' -ExpectedError 'must not describe the published app as awaiting release' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('Available now.', 'The product is in certification.'))
    }

    Assert-ContractRejects -Name 'homepage-outcome-missing-hdr-on' -ExpectedError 'Homepage headline must lead with keeping HDR on' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('Keep HDR on. Reduce washed-out or blown-out screenshots.', 'Reduce washed-out or blown-out screenshots.'))
    }

    Assert-ContractRejects -Name 'homepage-introduction-all-monitor-claim' -ExpectedError 'Homepage introduction must describe primary-screen capture' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('Capture a region or your whole primary screen without turning HDR off.', 'Capture all monitors without turning HDR off.'))
    }

    Assert-ContractRejects -Name 'homepage-missing-calibrated-output-boundary' -ExpectedError 'Homepage must retain the calibrated output' -Mutate {
        param($fixtureRoot)
        $path = Join-Path $fixtureRoot 'docs\index.html'
        Set-FixtureText -Path $path -Text ((Get-Content -Raw -LiteralPath $path).Replace('exact HDR reproduction is not guaranteed', 'exact HDR reproduction is guaranteed'))
    }
} finally {
    if (Test-Path -LiteralPath $temporaryRoot) {
        Remove-Item -LiteralPath $temporaryRoot -Recurse -Force
    }
}

Write-Host 'PASS: site-contract mutation regressions'
