param([string]$VerifyPath='')
$ErrorActionPreference = 'Stop'

$repositoryRoot = Split-Path -Parent $PSScriptRoot
if(-not $VerifyPath){$verifyPath = Join-Path $repositoryRoot 'verify.ps1'}

function Get-ExpectedStages {
    return @(
        @{ Name = 'whitespace'; Invocation = "& (Join-Path `$repositoryRoot 'tests\whitespace-tests.ps1')"; Result = '$whitespacePassed'; Failure = 'Whitespace validation failed.' },
        @{ Name = 'aggregate verifier contract'; Invocation = "& (Join-Path `$repositoryRoot 'tests\verify-aggregate-contract-tests.ps1')"; Result = '$verifyAggregateContractPassed'; Failure = 'Aggregate verifier contract validation failed.' },
        @{ Name = 'main screenshot inventory'; Invocation = "& (Join-Path `$repositoryRoot 'tests\main_screenshot_inventory.ps1')"; Result = '$mainScreenshotInventoryPassed'; Failure = 'Main screenshot subsystem inventory validation failed.' },
        @{ Name = 'release boundary'; Invocation = "& (Join-Path `$repositoryRoot 'tests\contract-tests.ps1') -Stage release"; Result = '$contractPassed'; Failure = 'Release contract validation failed.' },
        @{ Name = 'retained native components'; Invocation = "& (Join-Path `$repositoryRoot 'tests\native-component-tests.ps1')"; Result = '$nativeComponentPassed'; Failure = 'Native retained-component validation failed.' },
        @{ Name = 'package contract'; Invocation = "& (Join-Path `$repositoryRoot 'tests\package-contract-tests.ps1')"; Result = '$packageContractPassed'; Failure = 'Package contract validation failed.' },
        @{ Name = 'site contract'; Invocation = "& (Join-Path `$repositoryRoot 'tests\site-contract-tests.ps1')"; Result = '$siteContractPassed'; Failure = 'Site contract validation failed.' },
        @{ Name = 'site mutation regression'; Invocation = "& (Join-Path `$repositoryRoot 'tests\site-contract-regression-tests.ps1')"; Result = '$siteContractRegressionPassed'; Failure = 'Site contract mutation regression validation failed.' },
        @{ Name = 'site verifier integration'; Invocation = "& (Join-Path `$repositoryRoot 'tests\verify-site-contract-integration-tests.ps1')"; Result = '$verifySiteIntegrationPassed'; Failure = 'Site verifier integration validation failed.' },
        @{ Name = 'Task 1 boundary regression'; Invocation = "& (Join-Path `$repositoryRoot 'tests\task1-boundary-regression-tests.ps1')"; Result = '$task1BoundaryRegressionPassed'; Failure = 'Task 1 boundary regression validation failed.' },
        @{ Name = 'startup tests'; Invocation = "& (Join-Path `$repositoryRoot 'tests\startup-tests.ps1')"; Result = '$startupPassed'; Failure = 'Isolated startup tests failed.' },
        @{ Name = 'rendering tests'; Invocation = "& (Join-Path `$repositoryRoot 'tests\rendering-tests.ps1')"; Result = '$renderingPassed'; Failure = 'Rendering regression tests failed.' },
        @{ Name = 'current capture safety'; Invocation = "& (Join-Path `$repositoryRoot 'tests\edit-last-removal-tests.ps1')"; Result = '$captureSafetyPassed'; Failure = 'Current capture safety tests failed.' },
        @{ Name = 'native test build'; Invocation = "& (Join-Path `$repositoryRoot 'build.ps1') -Tests"; Result = '$nativeWorkflowBuildPassed'; Failure = 'Native workflow test build failed.' },
        @{ Name = 'command tests'; Invocation = "& (Join-Path `$repositoryRoot 'bin\command-tests.exe')"; Result = '$commandTestsPassed'; Failure = 'Command and settings tests failed.' },
        @{ Name = 'native workflow tests'; Invocation = "& (Join-Path `$repositoryRoot 'bin\native-workflow-tests.exe')"; Result = '$nativeWorkflowPassed'; Failure = 'Native workflow test failed.' },
        @{ Name = 'monitor-backend-pipeline'; Invocation = "& (Join-Path `$repositoryRoot 'bin\monitor-backend-pipeline.exe')"; Result = '$monitorbackendpipelinePassed'; Failure = 'monitor-backend-pipeline failed.' },
        @{ Name = 'monitor-backend-target'; Invocation = "& (Join-Path `$repositoryRoot 'bin\monitor-backend-target.exe')"; Result = '$monitorbackendtargetPassed'; Failure = 'monitor-backend-target failed.' },
        @{ Name = 'runtime cancellation tests'; Invocation = "& (Join-Path `$repositoryRoot 'bin\runtime-cancellation-tests.exe')"; Result = '$runtimeCancellationPassed'; Failure = 'Runtime cancellation tests failed.' }
    )
}

function Assert-AggregateVerifier {
    param([string]$Path)

    $tokens = $null
    $parseErrors = $null
    $ast = [System.Management.Automation.Language.Parser]::ParseFile($Path, [ref]$tokens, [ref]$parseErrors)
    if ($parseErrors.Count -ne 0) {
        throw "verify.ps1 has parse errors: $($parseErrors[0].Message)"
    }

    $statements = @($ast.EndBlock.Statements)
    $stages = @(Get-ExpectedStages)
    $expectedStatementCount = 4 + (3 * $stages.Count)
    if ($statements.Count -ne $expectedStatementCount) {
        throw "verify.ps1 has $($statements.Count) executable statements; expected $expectedStatementCount initialization/stage statements."
    }

    $errorPreference = $statements[0]
    if ($errorPreference -isnot [System.Management.Automation.Language.AssignmentStatementAst] -or
        $errorPreference.Operator -ne [System.Management.Automation.Language.TokenKind]::Equals -or
        $errorPreference.Left.Extent.Text.Trim() -ne '$ErrorActionPreference' -or
        $errorPreference.Right -isnot [System.Management.Automation.Language.CommandExpressionAst] -or
        $errorPreference.Right.Expression -isnot [System.Management.Automation.Language.StringConstantExpressionAst] -or
        $errorPreference.Right.Expression.Value -ne 'Stop') {
        throw "verify.ps1 must initialize `$ErrorActionPreference to the literal 'Stop'."
    }

    $repositoryRoot = $statements[1]
    if ($repositoryRoot -isnot [System.Management.Automation.Language.AssignmentStatementAst] -or
        $repositoryRoot.Operator -ne [System.Management.Automation.Language.TokenKind]::Equals -or
        $repositoryRoot.Left.Extent.Text.Trim() -ne '$repositoryRoot' -or
        $repositoryRoot.Right -isnot [System.Management.Automation.Language.PipelineAst] -or
        $repositoryRoot.Right.PipelineElements.Count -ne 1 -or
        $repositoryRoot.Right.PipelineElements[0] -isnot [System.Management.Automation.Language.CommandAst]) {
        throw 'verify.ps1 must initialize $repositoryRoot from its own script path.'
    }

    $rootCommand = $repositoryRoot.Right.PipelineElements[0]
    if ($rootCommand.CommandElements.Count -ne 3 -or
        $rootCommand.CommandElements[0] -isnot [System.Management.Automation.Language.StringConstantExpressionAst] -or
        $rootCommand.CommandElements[0].Value -ne 'Split-Path' -or
        $rootCommand.CommandElements[1] -isnot [System.Management.Automation.Language.CommandParameterAst] -or
        $rootCommand.CommandElements[1].ParameterName -ne 'Parent' -or
        $rootCommand.CommandElements[2] -isnot [System.Management.Automation.Language.MemberExpressionAst] -or
        $rootCommand.CommandElements[2].Extent.Text.Trim() -ne '$MyInvocation.MyCommand.Path') {
        throw 'verify.ps1 must derive $repositoryRoot with Split-Path -Parent $MyInvocation.MyCommand.Path.'
    }

    for ($stageIndex = 0; $stageIndex -lt $stages.Count; $stageIndex++) {
        $stage = $stages[$stageIndex]
        $statementIndex = 2 + (3 * $stageIndex)
        $invocation = $statements[$statementIndex]
        $capture = $statements[$statementIndex + 1]
        $guard = $statements[$statementIndex + 2]

        if ($invocation -isnot [System.Management.Automation.Language.PipelineAst] -or
            $invocation.Extent.Text.Trim() -ne $stage.Invocation) {
            throw "verify.ps1 does not invoke the $($stage.Name) stage in its required executable order."
        }

        if ($capture -isnot [System.Management.Automation.Language.AssignmentStatementAst] -or
            $capture.Operator -ne [System.Management.Automation.Language.TokenKind]::Equals -or
            $capture.Left.Extent.Text.Trim() -ne $stage.Result -or
            $capture.Right.Extent.Text.Trim() -ne '$?') {
            throw "verify.ps1 does not capture `$? immediately after the $($stage.Name) stage."
        }

        if ($guard -isnot [System.Management.Automation.Language.IfStatementAst] -or
            $guard.Clauses.Count -ne 1 -or $guard.ElseClause -ne $null -or
            $guard.Clauses[0].Item1.Extent.Text.Trim() -ne "-not $($stage.Result)" -or
            $guard.Clauses[0].Item2.Statements.Count -ne 1) {
            throw "verify.ps1 does not immediately guard a failing $($stage.Name) stage."
        }

        $throwStatement = $guard.Clauses[0].Item2.Statements[0]
        if ($throwStatement -isnot [System.Management.Automation.Language.ThrowStatementAst] -or
            $throwStatement.Pipeline.Extent.Text.Trim() -ne "'$($stage.Failure)'") {
            throw "verify.ps1 does not propagate a failing $($stage.Name) stage."
        }
    }
    $optional=$statements[$statements.Count-2]
    if($optional.Extent.Text.Trim() -ne "if (`$IncludeGuiTests) {`n    & (Join-Path `$repositoryRoot 'tests\ui-window-tests.ps1') -Appearance dark`n    if (-not `$?) { throw 'Optional GUI contracts failed.' }`n}"){throw 'Optional GUI contract gate missing or unsafe.'}
    $build=$statements[$statements.Count-1]
    if($build.Extent.Text.Trim() -ne "if (-not `$SkipDesktopBuild) {`n    & (Join-Path `$repositoryRoot 'build.ps1')`n    if (-not `$?) { throw 'Desktop build failed.' }`n}"){throw 'Default desktop build gate missing or unsafe.'}
}

function Assert-ContractRejectsMutation {
    param(
        [string]$Name,
        [scriptblock]$Mutate
    )

    $temporaryPath = [System.IO.Path]::GetTempFileName()
    try {
        $source = Get-Content -Raw -LiteralPath $verifyPath
        $mutated = & $Mutate $source
        [System.IO.File]::WriteAllText($temporaryPath, $mutated, [System.Text.UTF8Encoding]::new($false))
        try {
            Assert-AggregateVerifier -Path $temporaryPath
        }
        catch {
            Write-Host "PASS: aggregate mutation rejected: $Name"
            return
        }
        throw "Aggregate verifier contract accepted mutation: $Name"
    }
    finally {
        Remove-Item -LiteralPath $temporaryPath -Force -ErrorAction SilentlyContinue
    }
}

$stages = Get-ExpectedStages
$contract = $stages | Where-Object { $_.Name -eq 'release boundary' }
$native = $stages | Where-Object { $_.Name -eq 'retained native components' }
$newline = "`n"

function Get-StageBlock {
    param($Stage)
    return "$($Stage.Invocation)$newline$($Stage.Result) = `$?$newline" +
        "if (-not $($Stage.Result)) {$newline    throw '$($Stage.Failure)'$newline}"
}

$contractBlock = Get-StageBlock -Stage $contract
$nativeInvocation = $native.Invocation

Assert-AggregateVerifier -Path $verifyPath

Assert-ContractRejectsMutation -Name 'release-capture-after-next-stage' -Mutate {
    param([string]$source)
    $old = "$contractBlock$newline$newline$nativeInvocation"
    $moved = "$($contract.Invocation)$newline$nativeInvocation$newline$($contract.Result) = `$?$newline" +
        "if (-not $($contract.Result)) {$newline    throw '$($contract.Failure)'$newline}"
    if (-not $source.Contains($old)) { throw 'Delayed-capture mutation fixture is absent.' }
    return $source.Replace($old, $moved)
}

Assert-ContractRejectsMutation -Name 'release-guard-after-next-stage' -Mutate {
    param([string]$source)
    $guard = "if (-not $($contract.Result)) {$newline    throw '$($contract.Failure)'$newline}"
    $old = "$($contract.Invocation)$newline$($contract.Result) = `$?$newline$guard$newline$newline$nativeInvocation"
    $moved = "$($contract.Invocation)$newline$($contract.Result) = `$?$newline$nativeInvocation$newline$guard"
    if (-not $source.Contains($old)) { throw 'Delayed-guard mutation fixture is absent.' }
    return $source.Replace($old, $moved)
}

Assert-ContractRejectsMutation -Name 'comment-only-release-stage' -Mutate {
    param([string]$source)
    if (-not $source.Contains($contractBlock)) { throw 'Comment-only mutation fixture is absent.' }
    return $source.Replace($contractBlock, "<#$newline$contractBlock$newline#>")
}

Assert-ContractRejectsMutation -Name 'attacker-controlled-repository-root' -Mutate {
    param([string]$source)
    $expectedRoot = '$repositoryRoot = Split-Path -Parent $MyInvocation.MyCommand.Path'
    $attackerRoot = '$repositoryRoot = ''C:\attacker-controlled'''
    if (-not $source.Contains($expectedRoot)) { throw 'Repository-root mutation fixture is absent.' }
    return $source.Replace($expectedRoot, $attackerRoot)
}

Write-Host 'PASS: aggregate verifier order and failure propagation'
