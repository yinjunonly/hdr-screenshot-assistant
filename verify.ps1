param([switch]$SkipDesktopBuild,[switch]$IncludeGuiTests)
$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path -Parent $MyInvocation.MyCommand.Path

& (Join-Path $repositoryRoot 'tests\whitespace-tests.ps1')
$whitespacePassed = $?
if (-not $whitespacePassed) {
    throw 'Whitespace validation failed.'
}

& (Join-Path $repositoryRoot 'tests\verify-aggregate-contract-tests.ps1')
$verifyAggregateContractPassed = $?
if (-not $verifyAggregateContractPassed) {
    throw 'Aggregate verifier contract validation failed.'
}

& (Join-Path $repositoryRoot 'tests\main_screenshot_inventory.ps1')
$mainScreenshotInventoryPassed = $?
if (-not $mainScreenshotInventoryPassed) {
    throw 'Main screenshot subsystem inventory validation failed.'
}

& (Join-Path $repositoryRoot 'tests\contract-tests.ps1') -Stage release
$contractPassed = $?
if (-not $contractPassed) {
    throw 'Release contract validation failed.'
}

& (Join-Path $repositoryRoot 'tests\native-component-tests.ps1')
$nativeComponentPassed = $?
if (-not $nativeComponentPassed) {
    throw 'Native retained-component validation failed.'
}

& (Join-Path $repositoryRoot 'tests\package-contract-tests.ps1')
$packageContractPassed = $?
if (-not $packageContractPassed) {
    throw 'Package contract validation failed.'
}

& (Join-Path $repositoryRoot 'tests\site-contract-tests.ps1')
$siteContractPassed = $?
if (-not $siteContractPassed) {
    throw 'Site contract validation failed.'
}

& (Join-Path $repositoryRoot 'tests\site-contract-regression-tests.ps1')
$siteContractRegressionPassed = $?
if (-not $siteContractRegressionPassed) {
    throw 'Site contract mutation regression validation failed.'
}

& (Join-Path $repositoryRoot 'tests\verify-site-contract-integration-tests.ps1')
$verifySiteIntegrationPassed = $?
if (-not $verifySiteIntegrationPassed) {
    throw 'Site verifier integration validation failed.'
}

& (Join-Path $repositoryRoot 'tests\task1-boundary-regression-tests.ps1')
$task1BoundaryRegressionPassed = $?
if (-not $task1BoundaryRegressionPassed) {
    throw 'Task 1 boundary regression validation failed.'
}

& (Join-Path $repositoryRoot 'tests\startup-tests.ps1')
$startupPassed = $?
if (-not $startupPassed) {
    throw 'Isolated startup tests failed.'
}

& (Join-Path $repositoryRoot 'tests\rendering-tests.ps1')
$renderingPassed = $?
if (-not $renderingPassed) {
    throw 'Rendering regression tests failed.'
}

& (Join-Path $repositoryRoot 'tests\edit-last-removal-tests.ps1')
$captureSafetyPassed = $?
if (-not $captureSafetyPassed) {
    throw 'Current capture safety tests failed.'
}

& (Join-Path $repositoryRoot 'build.ps1') -Tests
$nativeWorkflowBuildPassed = $?
if (-not $nativeWorkflowBuildPassed) {
    throw 'Native workflow test build failed.'
}

& (Join-Path $repositoryRoot 'bin\command-tests.exe')
$commandTestsPassed = $?
if (-not $commandTestsPassed) {
    throw 'Command and settings tests failed.'
}

& (Join-Path $repositoryRoot 'bin\native-workflow-tests.exe')
$nativeWorkflowPassed = $?
if (-not $nativeWorkflowPassed) {
    throw 'Native workflow test failed.'
}

& (Join-Path $repositoryRoot 'bin\monitor-backend-pipeline.exe')
$monitorbackendpipelinePassed = $?
if (-not $monitorbackendpipelinePassed) {
    throw 'monitor-backend-pipeline failed.'
}

& (Join-Path $repositoryRoot 'bin\monitor-backend-target.exe')
$monitorbackendtargetPassed = $?
if (-not $monitorbackendtargetPassed) {
    throw 'monitor-backend-target failed.'
}

& (Join-Path $repositoryRoot 'bin\runtime-cancellation-tests.exe')
$runtimeCancellationPassed = $?
if (-not $runtimeCancellationPassed) {
    throw 'Runtime cancellation tests failed.'
}

if ($IncludeGuiTests) {
    & (Join-Path $repositoryRoot 'tests\ui-window-tests.ps1') -Appearance dark
    if (-not $?) { throw 'Optional GUI contracts failed.' }
}

if (-not $SkipDesktopBuild) {
    & (Join-Path $repositoryRoot 'build.ps1')
    if (-not $?) { throw 'Desktop build failed.' }
}
