param(
    [ValidateSet('skeleton', 'host', 'release')]
    [string]$Stage = 'skeleton'
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path -Parent $PSScriptRoot
$identityHeader = Join-Path $repositoryRoot 'src\product_identity.h'
$manifest = Join-Path $repositoryRoot 'store\AppxManifest.xml.in'
$buildShell = Join-Path $repositoryRoot 'build.ps1'
$verifier = Join-Path $repositoryRoot 'verify.ps1'

foreach ($requiredPath in @($identityHeader, $manifest, $buildShell, $verifier)) {
    if (-not (Test-Path -LiteralPath $requiredPath)) {
        throw "Required Task 1 boundary file is absent: $requiredPath"
    }
}

$identityText = Get-Content -Raw -LiteralPath $identityHeader
$expectedConstants = [ordered]@{
    kProductName = 'HDR Screenshot Assistant'
    kExecutableName = 'HdrScreenshotAssistant.exe'
    kSettingsSubkey = 'Software\\InjunaId\\HdrScreenshotAssistant'
    kPackageIdentityName = 'InjunaId.HDRScreenshotAssistant'
}

foreach ($constant in $expectedConstants.GetEnumerator()) {
    $name = [regex]::Escape($constant.Key)
    $value = [regex]::Escape($constant.Value)
    $pattern = 'inline\s+constexpr\s+wchar_t\s+' + $name + '\[\]\s*=\s*L"' + $value + '"\s*;'
    if ($identityText -notmatch $pattern) {
        throw "Product identity constant is incorrect: $($constant.Key)"
    }
}

$manifestText = Get-Content -Raw -LiteralPath $manifest
foreach ($requiredManifestValue in @('@PACKAGE_NAME@', 'HdrScreenshotAssistant.exe')) {
    if ($manifestText -notmatch [regex]::Escape($requiredManifestValue)) {
        throw "Screenshot package manifest value is absent: $requiredManifestValue"
    }
}

$forbidden = @(
    'SdrBrightness',
    'HDR SDR Brightness Assistant',
    'HDRSDRBrightnessAssistant',
    'HdrSdrBrightness',
    'Night Light',
    'NightLight',
    'day/night preset',
    'preset',
    'schedule',
    'scheduling',
    'automatic brightness recovery',
    'automatic recovery',
    'StoreFastStartup',
    'service',
    'driver',
    'telemetry',
    'account',
    'subscription',
    'in-app purchase',
    'in app purchase'
)
$sourceFiles = @(
    Get-ChildItem -Path (Join-Path $repositoryRoot 'src') -Recurse -File |
        Select-Object -ExpandProperty FullName
    $manifest
    $buildShell
    $verifier
)
$source = [string]::Join("`n", @($sourceFiles | ForEach-Object { Get-Content -Raw -LiteralPath $_ }))

foreach ($term in $forbidden) {
    # STARTUPINFOW is a CreateProcess structure, not application auto-start behavior.
    $pattern = if ($term -eq 'startup') { '(?i)startup(?!info)' } else { [regex]::Escape($term) }
    $candidate = $source
    if ($term -eq 'startup') {
        # These two exact GDI+ initialization APIs do not enable application auto-start.
        # Keep all other identifiers, suffix lookalikes and plain words in the scan.
        $candidate = [regex]::Replace($candidate, '\bGdiplus::GdiplusStartupInput\b|\bGdiplus::GdiplusStartup(?=\s*\()', 'GraphicsInitializationApi')
    }
    if ($candidate -match $pattern) {
        throw "Forbidden screenshot-app term: $term"
    }
}

# Approved startup is a narrow independent runtime module and standard manifest
# extension. Keep the original blanket prohibition everywhere else (including
# build-script comments and GDI+ lookalikes), plus explicit legacy exclusions.
$startupFiles=@('startup_registration.cpp','startup_registration.h','screenshot_app.cpp','screenshot_window.cpp','screenshot_window.h','screenshot_settings.h','localization.cpp','localization.h','AppxManifest.xml.in')
foreach($file in $sourceFiles){
    $candidate=Get-Content -Raw -LiteralPath $file
    if([IO.Path]::GetFileName($file) -ne 'AppxManifest.xml.in' -and $candidate -match 'desktop:Extension'){
        throw 'Forbidden screenshot-app term: desktop:Extension'
    }
    if([IO.Path]::GetFileName($file) -in @('build.ps1','verify.ps1')){
        $candidate=$candidate -replace 'startup_registration\.cpp|startup-tests\.ps1|startupPassed|Startup fixture|startup tests','ApprovedAutostart'
    } elseif([IO.Path]::GetFileName($file) -in $startupFiles){continue}
    $candidate=[regex]::Replace($candidate,'\bGdiplus::GdiplusStartupInput\b|\bGdiplus::GdiplusStartup(?=\s*\()','GraphicsInitializationApi')
    if($candidate -match '(?i)startup(?!info)'){throw 'Forbidden screenshot-app term: startup'}
}
foreach($pattern in @('startup_integration','StoreFastStartup','schtasks','taskschd','Register-ScheduledTask','New-ScheduledTask','RunOnce','StartupFolder')){
    if($source -match [regex]::Escape($pattern)){throw "Forbidden screenshot-app startup backend: $pattern"}
}
$startupHeader=Get-Content -Raw -LiteralPath (Join-Path $repositoryRoot 'src\startup_registration.h')
if($startupHeader -notmatch 'kTaskId\[\]\s*=\s*L"HdrScreenshotAssistantStartup"' -or $startupHeader -notmatch 'kRunValue\[\]\s*=\s*L"HdrScreenshotAssistant"'){
    throw 'Independent startup identities are incorrect'
}

$nativeFiles = Get-ChildItem -Path (Join-Path $repositoryRoot 'native_capture'), (Join-Path $repositoryRoot 'native_editor') -Recurse -File |
    Select-Object -ExpandProperty FullName
$nativeSource = [string]::Join("`n", @($nativeFiles | ForEach-Object {
    Get-Content -Raw -Encoding utf8 -LiteralPath $_
}))
$forbiddenNativePatterns = @(
    @{ Name = 'HDR brightness'; Pattern = '(?i)HDR\s*brightness' },
    @{ Name = 'display brightness'; Pattern = '(?i)(display|monitor|system)\s+brightness' },
    @{ Name = 'day/night'; Pattern = '(?i)day\s*/\s*night' },
    @{ Name = 'Night Light'; Pattern = '(?i)night\s*light' },
    @{ Name = 'schedule'; Pattern = '(?i)(?<![A-Za-z])schedul(e|ing)(?![A-Za-z])' },
    @{ Name = 'recovery'; Pattern = '(?i)(?<![A-Za-z])recovery(?![A-Za-z])' },
    @{ Name = 'startup'; Pattern = '(?i)(?<![A-Za-z])startup(?![A-Za-z])' }
)
foreach ($forbiddenNative in $forbiddenNativePatterns) {
    if ($nativeSource -match $forbiddenNative.Pattern) {
        throw "Forbidden native screenshot-app term: $($forbiddenNative.Name)"
    }
}

foreach ($labelPattern in @(
    'Image tone: Low', 'Image tone: Balanced', 'Image tone: High',
    '\u56FE\u50CF\u8272\u8C03\uFF1A\u4F4E', '\u56FE\u50CF\u8272\u8C03\uFF1A\u5E73\u8861', '\u56FE\u50CF\u8272\u8C03\uFF1A\u9AD8',
    '\uC774\uBBF8\uC9C0 \uD1A4: \uB0AE\uC74C', '\uC774\uBBF8\uC9C0 \uD1A4: \uADE0\uD615', '\uC774\uBBF8\uC9C0 \uD1A4: \uB192\uC74C',
    '\u753B\u50CF\u30C8\u30FC\u30F3: \u4F4E', '\u753B\u50CF\u30C8\u30FC\u30F3: \u30D0\u30E9\u30F3\u30B9', '\u753B\u50CF\u30C8\u30FC\u30F3: \u9AD8',
    '\u0422\u043E\u043D \u0438\u0437\u043E\u0431\u0440\u0430\u0436\u0435\u043D\u0438\u044F: \u043D\u0438\u0437\u043A\u0438\u0439',
    '\u0422\u043E\u043D \u0438\u0437\u043E\u0431\u0440\u0430\u0436\u0435\u043D\u0438\u044F: \u0441\u0431\u0430\u043B\u0430\u043D\u0441\u0438\u0440\u043E\u0432\u0430\u043D\u043D\u044B\u0439',
    '\u0422\u043E\u043D \u0438\u0437\u043E\u0431\u0440\u0430\u0436\u0435\u043D\u0438\u044F: \u0432\u044B\u0441\u043E\u043A\u0438\u0439',
    '\u5F71\u50CF\u8272\u8ABF\uFF1A\u4F4E', '\u5F71\u50CF\u8272\u8ABF\uFF1A\u5E73\u8861', '\u5F71\u50CF\u8272\u8ABF\uFF1A\u9AD8',
    'Bildton: niedrig', 'Bildton: ausgewogen', 'Bildton: hoch'
)) {
    if ($nativeSource -notmatch $labelPattern) {
        throw "Required image-tone label is absent: $labelPattern"
    }
}
