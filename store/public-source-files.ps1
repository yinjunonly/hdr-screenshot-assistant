param([string]$RepositoryRoot=(Split-Path -Parent $PSScriptRoot))
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath $RepositoryRoot).Path
# This outputs an allowlist only. It never stages, commits, creates a remote or pushes.
$paths=@('.gitignore','AGENTS.md','LICENSE','README.md','build.ps1','verify.ps1','package-msix.ps1','package_version.psm1')
foreach($directory in @('src','native_capture','native_editor','res','tests')){
 $paths+=@(Get-ChildItem -LiteralPath (Join-Path $root $directory) -Recurse -File | ForEach-Object {$_.FullName.Substring($root.Length+1).Replace('\','/')})
}
$paths+=@('docs/.nojekyll','docs/index.html','docs/styles.css','docs/privacy.html','docs/support.html','docs/favicon.svg','docs/sitemap.xml','docs/THIRD_PARTY_NOTICES.md','docs/assets/store-badge-en.svg','docs/assets/store-badge-zh.svg','docs/assets/product/settings-dark-en.png','docs/assets/product/settings-light-en.png','docs/assets/product/settings-dark-zh.png','docs/assets/product/settings-light-zh.png','docs/agents/domain.md','docs/agents/issue-tracker.md','docs/agents/triage-labels.md','store/AppxManifest.xml.in','store/listing-draft.md','store/public-source-files.ps1','store/generate-screenshots.ps1')
$paths+=@('docs/zh-cn.html','docs/assets/product/hdr-comparison-en.png','docs/assets/product/hdr-comparison-zh.png')
$paths+=@('docs/assets/product/lantern-snipping-tool.webp','docs/assets/product/lantern-hdr-assistant.webp')
$paths+=@('docs/assets/product/lantern-snipping-tool-preview.webp','docs/assets/product/lantern-hdr-assistant-preview.webp')
foreach($path in @($paths | Sort-Object -Unique)){
 $full=Join-Path $root $path
 if(-not (Test-Path -LiteralPath $full -PathType Leaf)){throw "Public allowlist path missing: $path"}
 if($path -match '(?i)(^|/)(obj|bin|dist|output|\.git|\.playwright-cli|node_modules|[^/]*profile[^/]*)(/|$)|AI_HANDOFF|handover|report\.md|\.pfx$|\.key$|\.env'){throw "Unsafe public allowlist path: $path"}
 [pscustomobject]@{Path=$path;Length=(Get-Item -LiteralPath $full).Length;SHA256=(Get-FileHash -LiteralPath $full -Algorithm SHA256).Hash}
}
