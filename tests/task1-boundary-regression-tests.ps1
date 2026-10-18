param(
    [ValidateSet('all', 'identity', 'verify', 'graphics')]
    [string]$Mode = 'all'
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path -Parent $PSScriptRoot

function New-SandboxRepository {
    $temporaryRoot = (Resolve-Path -LiteralPath ([System.IO.Path]::GetTempPath())).ProviderPath.TrimEnd('\')
    $sandbox = [IO.Path]::GetFullPath((Join-Path $temporaryRoot ("hdr-screenshot-assistant-task1-" + [Guid]::NewGuid().ToString('N'))))
    if (-not [string]::Equals([IO.Path]::GetDirectoryName($sandbox), $temporaryRoot, [StringComparison]::OrdinalIgnoreCase) -or
        [IO.Path]::GetFileName($sandbox) -cnotmatch '^hdr-screenshot-assistant-task1-[0-9a-f]{32}$') {
        throw 'Refusing a sandbox path outside the exact temporary fixture directory.'
    }
    New-Item -ItemType Directory -Path $sandbox | Out-Null
    $resolvedSandbox = (Resolve-Path -LiteralPath $sandbox).ProviderPath
    if (-not [string]::Equals($resolvedSandbox, $sandbox, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Created sandbox did not resolve to the validated absolute fixture path.'
    }
    New-Item -ItemType Directory -Path (Join-Path $sandbox 'tests') | Out-Null

    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'src') -Destination (Join-Path $sandbox 'src') -Recurse
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'store') -Destination (Join-Path $sandbox 'store') -Recurse
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'native_capture') -Destination (Join-Path $sandbox 'native_capture') -Recurse
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'native_editor') -Destination (Join-Path $sandbox 'native_editor') -Recurse
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'build.ps1') -Destination (Join-Path $sandbox 'build.ps1')
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'verify.ps1') -Destination (Join-Path $sandbox 'verify.ps1')
    Copy-Item -LiteralPath (Join-Path $repositoryRoot '.gitignore') -Destination (Join-Path $sandbox '.gitignore')
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'tests\contract-tests.ps1') -Destination (Join-Path $sandbox 'tests\contract-tests.ps1')
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'tests\whitespace-tests.ps1') -Destination (Join-Path $sandbox 'tests\whitespace-tests.ps1')
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'tests\native-component-tests.ps1') -Destination (Join-Path $sandbox 'tests\native-component-tests.ps1')
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'tests\verify-aggregate-contract-tests.ps1') -Destination (Join-Path $sandbox 'tests\verify-aggregate-contract-tests.ps1')
    Copy-Item -LiteralPath (Join-Path $repositoryRoot 'tests\main_screenshot_inventory.ps1') -Destination (Join-Path $sandbox 'tests\main_screenshot_inventory.ps1')
    return $resolvedSandbox
}

function Set-SandboxText {
    param(
        [string]$Path,
        [string]$Find,
        [string]$Replace
    )

    $text = [System.IO.File]::ReadAllText($Path)
    if (-not $text.Contains($Find)) {
        throw "Sandbox mutation target is absent: $Find"
    }
    [System.IO.File]::WriteAllText($Path, $text.Replace($Find, $Replace), [System.Text.UTF8Encoding]::new($false))
}

function Invoke-ChildPowerShell {
    param([string]$ScriptPath)

    $previousErrorActionPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    $output = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $ScriptPath 2>&1
    $exitCode = $LASTEXITCODE
    $ErrorActionPreference = $previousErrorActionPreference
    return [pscustomobject]@{
        ExitCode = $exitCode
        Output = ($output | Out-String)
    }
}

function Assert-ContractRejectsMutation {
    param(
        [string]$Name,
        [scriptblock]$Mutate,
        [string]$ExpectedMessage
    )

    $sandbox = New-SandboxRepository
    try {
        & $Mutate $sandbox
        $result = Invoke-ChildPowerShell -ScriptPath (Join-Path $sandbox 'tests\contract-tests.ps1')
        if ($result.ExitCode -eq 0) {
            throw "Contract accepted regression: $Name"
        }
        if ($result.Output -notmatch [regex]::Escape($ExpectedMessage)) {
            throw "Contract rejected $Name with an unexpected message: $($result.Output)"
        }
    }
    finally {
        if (Test-Path -LiteralPath $sandbox) {
            Remove-Item -LiteralPath $sandbox -Recurse -Force
        }
    }
}

function Assert-VerifierReachesNativeComponentStage {
    $sandbox = New-SandboxRepository
    try {
        Remove-Item -LiteralPath (Join-Path $sandbox 'native_capture\native_capture.cpp') -Force
        $result = Invoke-ChildPowerShell -ScriptPath (Join-Path $sandbox 'verify.ps1')
        if ($result.ExitCode -eq 0) {
            throw 'Verifier unexpectedly succeeded without the retained capture source.'
        }
        if ($result.Output -notmatch 'Missing retained component: native_capture\\native_capture.cpp') {
            throw "Verifier did not reach the native-component stage after a passing contract: $($result.Output)"
        }
        if ($result.Output -match 'Contract validation failed') {
            throw "Verifier reported a false contract failure: $($result.Output)"
        }
    }
    finally {
        if (Test-Path -LiteralPath $sandbox) {
            Remove-Item -LiteralPath $sandbox -Recurse -Force
        }
    }
}

function Assert-ContractAcceptsGraphicsApi {
    $sandbox = New-SandboxRepository
    try {
        $fixture = 'Gdiplus::GdiplusStartupInput graphicsInput; Gdiplus::GdiplusStartup(&token, &graphicsInput, nullptr);'
        [IO.File]::WriteAllText((Join-Path $sandbox 'src\graphics-boundary-fixture.cpp'), $fixture)
        $result = Invoke-ChildPowerShell -ScriptPath (Join-Path $sandbox 'tests\contract-tests.ps1')
        if ($result.ExitCode -ne 0) {
            throw "Contract rejected exact graphics initialization API tokens: $($result.Output)"
        }
        Write-Host 'PASS: exact GDI+ graphics initialization APIs remain allowed'
    }
    finally {
        if (Test-Path -LiteralPath $sandbox) { Remove-Item -LiteralPath $sandbox -Recurse -Force }
    }
}

function Assert-VerifierStopsAtContractFailure {
    $sandbox = New-SandboxRepository
    try {
        $buildPath = Join-Path $sandbox 'build.ps1'
        Set-SandboxText -Path $buildPath -Find '$ErrorActionPreference' -Replace '# HDR SDR Brightness Assistant`r`n$ErrorActionPreference'
        $result = Invoke-ChildPowerShell -ScriptPath (Join-Path $sandbox 'verify.ps1')
        if ($result.ExitCode -eq 0) {
            throw 'Verifier unexpectedly accepted a build-shell boundary violation.'
        }
        if ($result.Output -notmatch 'Forbidden screenshot-app term: HDR SDR Brightness Assistant|INVENTORY\[forbidden-.*FAIL') {
            throw "Verifier did not propagate the contract failure: $($result.Output)"
        }
        if ($result.Output -match 'Screenshot host source is not present') {
            throw "Verifier reached build.ps1 after a failed contract: $($result.Output)"
        }
    }
    finally {
        if (Test-Path -LiteralPath $sandbox) {
            Remove-Item -LiteralPath $sandbox -Recurse -Force
        }
    }
}

if ($Mode -in @('all', 'identity', 'graphics')) {
    Assert-ContractAcceptsGraphicsApi
    foreach ($forbiddenGraphicsNeighbor in @('startup', 'Gdiplus::GdiplusStartupTask', 'Gdiplus::GdiplusStartupInputExtra')) {
        Assert-ContractRejectsMutation -Name "graphics exception must not allow $forbiddenGraphicsNeighbor" -ExpectedMessage 'Forbidden screenshot-app term: startup' -Mutate {
            param($sandbox)
            Set-SandboxText -Path (Join-Path $sandbox 'build.ps1') -Find '$ErrorActionPreference' -Replace ("# $forbiddenGraphicsNeighbor`r`n`$ErrorActionPreference")
        }
    }
    Write-Host 'PASS: real startup and lookalike API tokens remain rejected'
}

if ($Mode -in @('all', 'identity')) {
    $identityMutations = @(
        @{ Name = 'settings constant'; Find = 'kSettingsSubkey[] = L"Software\\InjunaId\\HdrScreenshotAssistant"'; Replace = 'kSettingsSubkey[] = L"Software\\InjunaId\\WrongNamespace"'; Expected = 'Product identity constant is incorrect: kSettingsSubkey' },
        @{ Name = 'product name constant'; Find = 'kProductName[] = L"HDR Screenshot Assistant"'; Replace = 'kProductName[] = L"Wrong Product"'; Expected = 'Product identity constant is incorrect: kProductName' },
        @{ Name = 'executable constant'; Find = 'kExecutableName[] = L"HdrScreenshotAssistant.exe"'; Replace = 'kExecutableName[] = L"Wrong.exe"'; Expected = 'Product identity constant is incorrect: kExecutableName' },
        @{ Name = 'package identity constant'; Find = 'kPackageIdentityName[] = L"InjunaId.HDRScreenshotAssistant"'; Replace = 'kPackageIdentityName[] = L"InjunaId.WrongIdentity"'; Expected = 'Product identity constant is incorrect: kPackageIdentityName' }
    )

    foreach ($mutation in $identityMutations) {
        Assert-ContractRejectsMutation -Name $mutation.Name -ExpectedMessage $mutation.Expected -Mutate {
            param($sandbox)
            Set-SandboxText -Path (Join-Path $sandbox 'src\product_identity.h') -Find $mutation.Find -Replace $mutation.Replace
        }
    }
    Assert-ContractRejectsMutation -Name 'independent startup TaskId' -ExpectedMessage 'Independent startup identities are incorrect' -Mutate {
        param($sandbox)
        Set-SandboxText -Path (Join-Path $sandbox 'src\startup_registration.h') -Find 'L"HdrScreenshotAssistantStartup"' -Replace 'L"WrongStartupId"'
    }
    Assert-ContractRejectsMutation -Name 'independent startup Run value' -ExpectedMessage 'Independent startup identities are incorrect' -Mutate {
        param($sandbox)
        Set-SandboxText -Path (Join-Path $sandbox 'src\startup_registration.h') -Find 'L"HdrScreenshotAssistant"' -Replace 'L"WrongRunValue"'
    }

    foreach ($forbidden in @('HDR SDR Brightness Assistant', 'HDRSDRBrightnessAssistant', 'HdrSdrBrightness', 'SdrBrightness', 'Night Light', 'NightLight', 'preset', 'schedule', 'automatic brightness recovery', 'startupTask', 'StoreFastStartup', 'desktop:Extension', 'service', 'driver', 'telemetry', 'account', 'subscription', 'in-app purchase')) {
        Assert-ContractRejectsMutation -Name "forbidden term $forbidden" -ExpectedMessage 'Forbidden screenshot-app term:' -Mutate {
            param($sandbox)
            $buildPath = Join-Path $sandbox 'build.ps1'
            Set-SandboxText -Path $buildPath -Find '$ErrorActionPreference' -Replace ("# $forbidden`r`n`$ErrorActionPreference")
        }
    }
}

if ($Mode -in @('all', 'verify')) {
    Assert-VerifierReachesNativeComponentStage
    Assert-VerifierStopsAtContractFailure
}
