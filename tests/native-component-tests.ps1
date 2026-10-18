$ErrorActionPreference = 'Stop'

$repositoryRoot = Split-Path -Parent $PSScriptRoot
Set-Location $repositoryRoot

$required = @(
    'native_capture\native_capture.cpp',
    'native_capture\tone_map.cpp',
    'native_capture\selection_overlay.cpp',
    'native_editor\native_editor.cpp',
    'native_editor\annotation_renderer.cpp',
    'native_editor\mosaic_renderer.cpp',
    'native_editor\wic_png.cpp'
)

$required | ForEach-Object {
    if (-not (Test-Path -LiteralPath $_)) {
        throw "Missing retained component: $_"
    }
}

$captureParser = Get-Content -Raw -LiteralPath 'native_capture\capture_options.cpp'
$capturePipeline = Get-Content -Raw -LiteralPath 'native_capture\capture_pipeline.cpp'
$editorEntry = Get-Content -Raw -LiteralPath 'native_editor\native_editor.cpp'
$editorPreview = Get-Content -Raw -LiteralPath 'native_editor\preview_editor.cpp'
$editorDocument = Get-Content -Raw -LiteralPath 'native_editor\image_document.cpp'
$editorToolbar = Get-Content -Raw -LiteralPath 'native_editor\editor_toolbar.cpp'
$build = Get-Content -Raw -LiteralPath 'build.ps1'

foreach ($check in @(
    @{ Text = $captureParser; Token = '--select-region'; Message = 'Region capture parser is missing --select-region.' },
    @{ Text = $capturePipeline; Token = 'ReadbackAndToneMap'; Message = 'Capture tone-map path is missing.' },
    @{ Text = $capturePipeline; Token = 'SaveTopDownBmp'; Message = 'Capture BMP export path is missing.' },
    @{ Text = $editorEntry; Token = 'LoadBmp'; Message = 'Editor BMP load path is missing.' },
    @{ Text = $editorPreview; Token = 'SavePng'; Message = 'Editor PNG save path is missing.' },
    @{ Text = $editorPreview; Token = 'CopyImageToClipboard'; Message = 'Editor clipboard path is missing.' },
    @{ Text = $editorDocument; Token = 'RenderVectorAnnotations'; Message = 'Editor annotation renderer is missing.' },
    @{ Text = $editorDocument; Token = 'RenderMosaics'; Message = 'Editor mosaic renderer is missing.' },
    @{ Text = $editorToolbar; Token = 'ToolbarAction::Copy'; Message = 'Editor copy toolbar action is missing.' },
    @{ Text = $build; Token = 'HdrScreenshotCapture.exe'; Message = 'Capture helper output name is missing.' },
    @{ Text = $build; Token = 'HdrScreenshotEditor.exe'; Message = 'Editor helper output name is missing.' }
)) {
    if ($check.Text -notmatch [regex]::Escape($check.Token)) { throw $check.Message }
}

$snapshotFiles = Get-ChildItem -LiteralPath 'native_capture', 'native_editor' -Recurse -File |
    Select-Object -ExpandProperty FullName
$snapshot = [string]::Join("`n", @($snapshotFiles | ForEach-Object {
    Get-Content -Raw -LiteralPath $_
}))
foreach ($identifier in @(
    'HdrScreenshotAssistantCapture',
    'HdrScreenshotCaptureSelectionOverlay',
    'HdrScreenshotEditorSingleInstance',
    'HdrScreenshotEditorGeneration',
    'HdrScreenshotEditorRegionWindow',
    'HdrScreenshotEditorPreviewWindow'
)) {
    if ($snapshot -notmatch [regex]::Escape($identifier)) {
        throw "Required screenshot isolation identifier is missing: $identifier"
    }
}
foreach ($forbidden in @(
    'HdrSdrBrightness',
    'HdrSdrNative',
    'InjunaId.HDRSDRBrightnessAssistant',
    'StoreFastStartup',
    'SdrBrightness',
    'NightLight',
    'HDR SDR'
)) {
    if ($snapshot -match [regex]::Escape($forbidden)) {
        throw "Old product identifier remains in native snapshot: $forbidden"
    }
}

$gitignore = Join-Path $repositoryRoot '.gitignore'
if (-not (Test-Path -LiteralPath $gitignore)) { throw 'Generated-output .gitignore is missing.' }
$ignoreText = Get-Content -Raw -LiteralPath $gitignore
foreach ($generatedDirectory in @('bin/', 'obj/', 'dist/')) {
    if ($ignoreText -notmatch [regex]::Escape($generatedDirectory)) {
        throw "Generated-output ignore is missing: $generatedDirectory"
    }
}
