$ErrorActionPreference = 'Stop'

$repositoryRoot = Split-Path -Parent $PSScriptRoot
$verifyPath = Join-Path $repositoryRoot 'verify.ps1'
$verify = Get-Content -Raw -LiteralPath $verifyPath

$requiredStages = @(
    @{ Name = 'site contract'; Invocation = "& (Join-Path `$repositoryRoot 'tests\site-contract-tests.ps1')"; Result = '$siteContractPassed'; Failure = 'Site contract validation failed.' },
    @{ Name = 'site mutation regression'; Invocation = "& (Join-Path `$repositoryRoot 'tests\site-contract-regression-tests.ps1')"; Result = '$siteContractRegressionPassed'; Failure = 'Site contract mutation regression validation failed.' }
)

foreach ($stage in $requiredStages) {
    $invocationPosition = $verify.IndexOf($stage.Invocation, [System.StringComparison]::Ordinal)
    if ($invocationPosition -lt 0) {
        throw "verify.ps1 does not invoke the $($stage.Name) stage."
    }

    $resultCapture = "$($stage.Result) = `$?"
    $resultPosition = $verify.IndexOf($resultCapture, $invocationPosition, [System.StringComparison]::Ordinal)
    if ($resultPosition -lt $invocationPosition) {
        throw "verify.ps1 does not capture `$? immediately after the $($stage.Name) stage."
    }

    $failureGuard = "if (-not $($stage.Result)) {`n    throw '$($stage.Failure)'"
    $guardPosition = $verify.IndexOf($failureGuard, $resultPosition, [System.StringComparison]::Ordinal)
    if ($guardPosition -lt $resultPosition) {
        throw "verify.ps1 does not propagate a failing $($stage.Name) stage."
    }
}

Write-Host 'PASS: verify invokes and propagates both Task 5 site-contract stages'
