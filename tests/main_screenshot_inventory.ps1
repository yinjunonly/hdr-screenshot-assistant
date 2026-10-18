param(
    [string]$RepositoryRoot = (Split-Path -Parent $PSScriptRoot),
    [string]$MainRepositoryRoot = ''
)

$ErrorActionPreference = 'Stop'

# Migration provenance is documented; verification works in a standalone checkout.

function Assert-Inventory {
    param(
        [string]$Id,
        [bool]$Condition,
        [string]$Message
    )

    if (-not $Condition) {
        throw "INVENTORY[$Id] FAIL: $Message"
    }
    Write-Host "INVENTORY[$Id] PASS"
}

function Read-RequiredText {
    param(
        [string]$Path,
        [string]$Id
    )

    Assert-Inventory -Id $Id -Condition (Test-Path -LiteralPath $Path -PathType Leaf) -Message "Required file is absent: $Path"
    return Get-Content -Raw -LiteralPath $Path
}

function Test-ContainsAll {
    param(
        [string]$Text,
        [string[]]$Patterns
    )

    foreach ($pattern in $Patterns) {
        if ($Text -notmatch $pattern) {
            return $false
        }
    }
    return $true
}

$mainSourceRoot = if ($MainRepositoryRoot) { Join-Path $MainRepositoryRoot 'src' } else { '' }
$standaloneSourceRoot = Join-Path $RepositoryRoot 'src'
$buildPath = Join-Path $RepositoryRoot 'build.ps1'

$requiredSubsystemFiles = @(
    'app_hotkeys.h',
    'app_hotkeys.cpp',
    'capture_paths.h',
    'capture_paths.cpp',
    'capture_pipe.h',
    'capture_pipe.cpp',
    'capture_request_queue.h',
    'capture_request_queue.cpp',
    'fullscreen_capture_adapter.h',
    'fullscreen_capture_adapter.cpp',
    'editor_window_control.h',
    'editor_window_control.cpp',
    'localization.h',
    'localization.cpp'
)

foreach ($file in $requiredSubsystemFiles) {
    $standalonePath = Join-Path $standaloneSourceRoot $file
    if ($MainRepositoryRoot) {
        $mainPath = Join-Path $mainSourceRoot $file
        Assert-Inventory -Id "main-source-$file" -Condition (Test-Path -LiteralPath $mainPath -PathType Leaf) -Message "Main source baseline is absent: $mainPath"
    }
    Assert-Inventory -Id "standalone-source-$file" -Condition (Test-Path -LiteralPath $standalonePath -PathType Leaf) -Message "Standalone screenshot subsystem file is absent: $standalonePath"
}

$identityPath = Join-Path $standaloneSourceRoot 'product_identity.h'
$identityText = Read-RequiredText -Path $identityPath -Id 'standalone-product-identity'
$identityPatterns = @(
    'inline\s+constexpr\s+wchar_t\s+kProductName\[\]\s*=\s*L"HDR Screenshot Assistant"\s*;',
    'inline\s+constexpr\s+wchar_t\s+kExecutableName\[\]\s*=\s*L"HdrScreenshotAssistant\.exe"\s*;',
    'inline\s+constexpr\s+wchar_t\s+kSettingsSubkey\[\]\s*=\s*L"Software\\\\InjunaId\\\\HdrScreenshotAssistant"\s*;',
    'inline\s+constexpr\s+wchar_t\s+kPackageIdentityName\[\]\s*=\s*L"InjunaId\.HDRScreenshotAssistant"\s*;'
)
Assert-Inventory -Id 'standalone-identities' -Condition (Test-ContainsAll -Text $identityText -Patterns $identityPatterns) -Message 'Standalone product identity constants are missing or incorrect.'

$standaloneSourceFiles = @(Get-ChildItem -LiteralPath $standaloneSourceRoot -Recurse -File -Include *.h,*.hpp,*.c,*.cc,*.cpp | Select-Object -ExpandProperty FullName)
$standaloneSourceText = [string]::Join("`n", @($standaloneSourceFiles | ForEach-Object { Get-Content -Raw -LiteralPath $_ }))
$buildText = Read-RequiredText -Path $buildPath -Id 'standalone-build-script'

$requiredBuildSources = @(
    'app_hotkeys\.cpp',
    'capture_paths\.cpp',
    'capture_pipe\.cpp',
    'capture_request_queue\.cpp',
    'fullscreen_capture_adapter\.cpp',
    'editor_window_control\.cpp',
    'localization\.cpp'
)
Assert-Inventory -Id 'build-subsystem-sources' -Condition (Test-ContainsAll -Text $buildText -Patterns $requiredBuildSources) -Message 'Standalone build graph does not compile every required screenshot subsystem source.'

$hostFiles = @($standaloneSourceFiles | Where-Object {
    $text = Get-Content -Raw -LiteralPath $_
    $text -match '(?m)\b(?:WinMain|wWinMain|main)\s*\('
})
$hostText = [string]::Join("`n", @($hostFiles | ForEach-Object { Get-Content -Raw -LiteralPath $_ }))
Assert-Inventory -Id 'host-entrypoint' -Condition ($hostFiles.Count -gt 0) -Message 'Standalone host entry point is absent.'

$requiredHostPatterns = @(
    '#include\s+"app_hotkeys\.h"',
    '#include\s+"capture_pipe\.h"',
    '#include\s+"capture_paths\.h"',
    '#include\s+"capture_request_queue\.h"',
    '#include\s+"editor_window_control\.h"',
    '#include\s+"fullscreen_capture_adapter\.h"',
    '#include\s+"localization\.h"',
    'capture_request::Queue',
    'capture_pipe::',
    'capture_paths::',
    'fullscreen_capture::BuildCaptureFilePipeCommand',
    'fullscreen_capture::BuildEditorSelectCommand',
    'fullscreen_capture::BuildFullscreenCommand',
    'editor_window_control::CloseAll',
    'app_hotkeys::Register',
    'app_hotkeys::Unregister',
    'WM_HOTKEY',
    'ShowSettingsWindow',
    'RequestCapture',
    'CaptureRegion',
    'CaptureFullscreen'
)
Assert-Inventory -Id 'host-screenshot-flow' -Condition (Test-ContainsAll -Text $hostText -Patterns $requiredHostPatterns) -Message 'Standalone host does not expose the queued hotkey/pipe/fullscreen/localization flow from the main app.'

$adapterHeaderText = Read-RequiredText -Path (Join-Path $standaloneSourceRoot 'fullscreen_capture_adapter.h') -Id 'adapter-header'
$adapterImplementationText = Read-RequiredText -Path (Join-Path $standaloneSourceRoot 'fullscreen_capture_adapter.cpp') -Id 'adapter-implementation'
$queueHeaderText = Read-RequiredText -Path (Join-Path $standaloneSourceRoot 'capture_request_queue.h') -Id 'queue-header'
$localizationHeaderText = Read-RequiredText -Path (Join-Path $standaloneSourceRoot 'localization.h') -Id 'localization-header'
$localizationImplementationText = Read-RequiredText -Path (Join-Path $standaloneSourceRoot 'localization.cpp') -Id 'localization-implementation'

Assert-Inventory -Id 'adapter-contract' -Condition (Test-ContainsAll -Text ($adapterHeaderText + $adapterImplementationText) -Patterns @(
    'BuildCaptureFilePipeCommand',
    'BuildEditorSelectCommand',
    'BuildEditorEditCommand',
    'BuildFullscreenCommand',
    'GetNativePipeName'
)) -Message 'Fullscreen/capture adapter command contract is incomplete.'
Assert-Inventory -Id 'queue-contract' -Condition (Test-ContainsAll -Text $queueHeaderText -Patterns @(
    'class\s+Queue',
    'Request\s*\(',
    'Complete\s*\(',
    'Cancel\s*\('
)) -Message 'Capture request queue contract is incomplete.'
Assert-Inventory -Id 'localization-contract' -Condition (Test-ContainsAll -Text ($localizationHeaderText + $localizationImplementationText) -Patterns @(
    'TxtHotkeyScreenshot',
    'TxtHotkeyFullscreen',
    'TxtCaptureStarted',
    'LocalizedText',
    'FormatLocalizedText'
)) -Message 'Screenshot hotkey/capture localization contract is incomplete.'

$forbiddenPatterns = @(
    '(?i)HDR\s*SDR\s*Brightness',
    '(?i)HdrSdrBrightness',
    '(?i)OledHdrSdrSync',
    '(?i)display_brightness',
    '(?i)night_mode',
    '(?i)startup_integration',
    '(?i)launch_mode',
    '(?i)supporter_code',
    '(?i)store_license',
    '(?i)\.\.(?:\\|/)license',
    '(?i)StoreFastStartup',
    '(?i)DisplayConfigSetDeviceInfo',
    '(?i)DwmSetSDRBoost'
)
foreach ($pattern in $forbiddenPatterns) {
    Assert-Inventory -Id "forbidden-$pattern" -Condition (($standaloneSourceText + "`n" + $buildText) -notmatch $pattern) -Message "Standalone screenshot host still contains forbidden source or identity term: $pattern"
}
Assert-Inventory -Id 'obsolete-workflow-not-built' -Condition ($buildText -notmatch '(?i)capture_workflow\.cpp') -Message 'Obsolete synchronous capture workflow remains in the build graph.'

$moduleSourceText=$standaloneSourceText -replace '(?m)^\s*#include\s+"startup_registration\.h"\s*$',''
$forbiddenModuleInclude = '(?im)^\s*#include\s+["<][^">]*(?:brightness|night|startup|supporter|license|launch_mode)[^">]*[">]'
Assert-Inventory -Id 'forbidden-module-includes' -Condition ($moduleSourceText -notmatch $forbiddenModuleInclude) -Message 'Standalone host includes a forbidden brightness/night/startup/license module.'

Write-Host 'PASS: standalone screenshot subsystem inventory and host contract'
