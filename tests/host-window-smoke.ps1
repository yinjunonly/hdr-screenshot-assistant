param([string]$RepositoryRoot = (Split-Path -Parent $PSScriptRoot), [switch]$Capture)
$ErrorActionPreference = 'Stop'
# Explicit local desktop smoke; deliberately not part of verify.ps1.
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class HsaSmoke {
  public delegate bool EnumProc(IntPtr window, IntPtr data);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc callback, IntPtr data);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr window, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr window, System.Text.StringBuilder text, int count);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr window, int id);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr w, IntPtr l);
  public static IntPtr Find(uint pid, string name) {
    IntPtr found=IntPtr.Zero;
    EnumWindows((window,data)=> { uint owner; GetWindowThreadProcessId(window,out owner);
      var text=new System.Text.StringBuilder(256); GetClassName(window,text,256);
      if(owner==pid && text.ToString()==name) found=window; return true;
    },IntPtr.Zero); return found;
  }
}
'@
$exe = Join-Path $RepositoryRoot 'bin\HdrScreenshotAssistant.exe'
if (Get-Process HdrScreenshotAssistant -ErrorAction SilentlyContinue) { throw 'Close the standalone app before running this isolated smoke.' }
$registryPath = 'Software\InjunaId\HdrScreenshotAssistant'
$original = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($registryPath)
$snapshot = @{}
if ($original) {
    foreach ($name in $original.GetValueNames()) {
        $snapshot[$name] = @{ Value = $original.GetValue($name, $null, [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames); Kind = $original.GetValueKind($name) }
    }
    $original.Close()
}
# Persist before any mutation: fatal native failures cannot run a PowerShell finally.
$backupDirectory = Join-Path $RepositoryRoot 'obj\smoke'
New-Item -ItemType Directory -Path $backupDirectory -Force | Out-Null
$backupPath = Join-Path $backupDirectory ('host-registry-before-' + [Guid]::NewGuid().ToString('N') + '.clixml')
@{ KeyExisted = [bool]$original; RegistryPath = $registryPath; Values = $snapshot } | Export-Clixml -LiteralPath $backupPath -Depth 8
$durable = Import-Clixml -LiteralPath $backupPath
if ($durable.Values.Count -ne $snapshot.Count) { throw 'Durable registry snapshot verification failed; no mutation performed.' }
Write-Host "Registry recovery snapshot: $backupPath"
$app = $null
$helperPidsBefore = @(Get-Process HdrScreenshotCapture,HdrScreenshotEditor -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
function Wait-Editor([string]$Class, [string]$Flag) {
    $deadline = [DateTime]::UtcNow.AddSeconds(20)
    do {
        foreach ($process in @(Get-CimInstance Win32_Process -Filter "Name='HdrScreenshotEditor.exe'")) {
            if ($process.ExecutablePath -ne (Join-Path $RepositoryRoot 'bin\HdrScreenshotEditor.exe')) { continue }
            $editor = [HsaSmoke]::Find($process.ProcessId,$Class)
            if ($editor -ne [IntPtr]::Zero -and [HsaSmoke]::IsWindowVisible($editor)) {
                if ($process.CommandLine -notlike "*$Flag*") { throw "Editor command lacks $Flag : $($process.CommandLine)" }
                $match = [regex]::Match($process.CommandLine, '--(?:select|edit)-file\s+"([^"]+)"')
                if (-not $match.Success) { throw 'Editor input path absent.' }
                $file = Get-Item -LiteralPath $match.Groups[1].Value
                if ($file.Length -lt 54) { throw 'Capture BMP empty.' }
                $bytes = [IO.File]::ReadAllBytes($file.FullName)
                if ($bytes[0] -ne 66 -or $bytes[1] -ne 77 -or [BitConverter]::ToInt32($bytes,18) -le 0) { throw 'Invalid capture BMP.' }
                Write-Host "PASS: $Flag editor PID=$($process.ProcessId), BMP=$($file.FullName), bytes=$($file.Length), width=$([BitConverter]::ToInt32($bytes,18)), height=$([BitConverter]::ToInt32($bytes,22))"
                return $editor
            }
        }
        Start-Sleep -Milliseconds 150
    } while ([DateTime]::UtcNow -lt $deadline)
    throw "Timed out waiting for $Class"
}
try {
    # Deterministic clean settings avoid external shortcut conflicts and clipboard changes.
    $key = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($registryPath)
    foreach ($name in @('CopyToClipboard','OpenEditor','ScreenshotHotkeyMod','ScreenshotHotkeyVk','FullscreenHotkeyMod','FullscreenHotkeyVk')) {
        $key.SetValue($name,0,[Microsoft.Win32.RegistryValueKind]::DWord)
    }
    $key.SetValue('Language',1,[Microsoft.Win32.RegistryValueKind]::DWord); $key.Close()
    $app = Start-Process -FilePath $exe -PassThru
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
        Start-Sleep -Milliseconds 100
        $window = [HsaSmoke]::Find($app.Id, 'HdrScreenshotAssistant.Settings')
    } until ($window -ne [IntPtr]::Zero -or [DateTime]::UtcNow -gt $deadline)
    if ($window -eq [IntPtr]::Zero -or -not [HsaSmoke]::IsWindowVisible($window)) { throw 'First launch did not show settings.' }
    foreach ($id in @(101,102,104,105,106,107,108,109,110,111,112,114)) {
        if ([HsaSmoke]::GetDlgItem($window,$id) -eq [IntPtr]::Zero) { throw "Missing settings control $id" }
    }
    if ([HsaSmoke]::GetDlgItem($window,103) -ne [IntPtr]::Zero) { throw 'Retired history control103 is present.' }
    if ([HsaSmoke]::GetDlgItem($window,113) -ne [IntPtr]::Zero) { throw 'Retired main Exit control113 is present.' }
    # Clear both shortcuts through the actual controls, then apply and inspect persistence.
    [void][HsaSmoke]::SendMessage($window,0x111,[IntPtr]109,[IntPtr]::Zero)
    [void][HsaSmoke]::SendMessage($window,0x111,[IntPtr]110,[IntPtr]::Zero)
    [void][HsaSmoke]::SendMessage($window,0x111,[IntPtr]111,[IntPtr]::Zero)
    $key = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($registryPath)
    foreach ($name in @('ScreenshotHotkeyMod','ScreenshotHotkeyVk','FullscreenHotkeyMod','FullscreenHotkeyVk')) {
        if ($key.GetValue($name,-1) -ne 0) { throw "Clear/apply did not persist $name" }
    }
    $key.Close()
    [void][HsaSmoke]::SendMessage($window,0x10,[IntPtr]::Zero,[IntPtr]::Zero)
    if ([HsaSmoke]::IsWindowVisible($window)) { throw 'Close did not hide settings.' }
    $second = Start-Process -FilePath $exe -PassThru
    if (-not $second.WaitForExit(5000)) { Stop-Process -Id $second.Id; throw 'Second instance did not exit.' }
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    while (-not [HsaSmoke]::IsWindowVisible($window) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 50 }
    if (-not [HsaSmoke]::IsWindowVisible($window)) { throw 'Second instance did not reopen settings.' }
    # Recording Escape must cancel recording without closing the settings page.
    [void][HsaSmoke]::SendMessage([HsaSmoke]::GetDlgItem($window,107),0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
    [void][HsaSmoke]::PostMessage($window,0x100,[IntPtr]27,[IntPtr]::Zero)
    Start-Sleep -Milliseconds 100
    if (-not [HsaSmoke]::IsWindowVisible($window)) { throw 'Recording Escape unexpectedly hid settings.' }
    # Change the draft checkbox without Apply; normal Escape must discard it.
    [void][HsaSmoke]::SendMessage([HsaSmoke]::GetDlgItem($window,105),0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
    # Real queued keyboard message exercises IsDialogMessage, not a fake Cancel command.
    [void][HsaSmoke]::PostMessage([HsaSmoke]::GetDlgItem($window,107),0x100,[IntPtr]27,[IntPtr]::Zero)
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    while ([HsaSmoke]::IsWindowVisible($window) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 50 }
    if ([HsaSmoke]::IsWindowVisible($window)) { throw 'Escape from shortcut child did not hide settings.' }
    $third = Start-Process -FilePath $exe -PassThru
    if (-not $third.WaitForExit(5000)) { Stop-Process -Id $third.Id; throw 'Reopen process did not exit.' }
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    while (-not [HsaSmoke]::IsWindowVisible($window) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 50 }
    if (-not [HsaSmoke]::IsWindowVisible($window)) { throw 'Could not reopen after Escape.' }
    if ([HsaSmoke]::SendMessage([HsaSmoke]::GetDlgItem($window,105),0xF0,[IntPtr]::Zero,[IntPtr]::Zero) -ne [IntPtr]::Zero) {
        throw 'Escape did not discard the unapplied clipboard draft.'
    }
    if ($Capture) {
        $tray = [HsaSmoke]::Find($app.Id,'HdrScreenshotAssistantTrayWindow')
        # Actual host hotkey dispatch, queue and helper pipe; no synthetic completion messages.
        [void][HsaSmoke]::PostMessage($tray,0x312,[IntPtr]1,[IntPtr]::Zero)
        [void][HsaSmoke]::PostMessage($tray,0x312,[IntPtr]1,[IntPtr]::Zero)
        [void][HsaSmoke]::PostMessage($tray,0x312,[IntPtr]1,[IntPtr]::Zero)
        $editor = Wait-Editor 'HdrScreenshotEditorRegionWindow' '--select-file'
        [void][HsaSmoke]::PostMessage($editor,0x10,[IntPtr]::Zero,[IntPtr]::Zero)
        Start-Sleep -Milliseconds 300
        [void][HsaSmoke]::PostMessage($tray,0x312,[IntPtr]2,[IntPtr]::Zero)
        # OpenEditor=false: observe the current fullscreen output, without history reopening.
        $deadline = [DateTime]::UtcNow.AddSeconds(15)
        do {
            Start-Sleep -Milliseconds 250
            $capture = Get-ChildItem (Join-Path $env:TEMP 'HdrScreenshotAssistant') -Filter "fullscreen-*-$($app.Id)-*.bmp" -ErrorAction SilentlyContinue |
                Where-Object { $_.Length -gt 54 } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
        } until ($capture -or [DateTime]::UtcNow -gt $deadline)
        if (-not $capture) { throw 'Timed out waiting for current fullscreen BMP.' }
        $bytes = [IO.File]::ReadAllBytes($capture.FullName)
        if ($bytes[0] -ne 66 -or $bytes[1] -ne 77 -or [BitConverter]::ToInt32($bytes,18) -le 0) { throw 'Invalid current fullscreen BMP.' }
        Write-Host 'PASS: current fullscreen BMP completed without history reopening'
    }
    $tray = [HsaSmoke]::Find($app.Id,'HdrScreenshotAssistantTrayWindow')
    [void][HsaSmoke]::SendMessage($tray,0x111,[IntPtr]1005,[IntPtr]::Zero)
    if (-not $app.WaitForExit(5000)) { throw 'Tray Exit did not terminate the host.' }
    'PASS: visible launch, controls, clear/apply, close-to-tray, second-instance reopen, Escape and tray exit'
} finally {
    if ($app -and -not $app.HasExited) { Stop-Process -Id $app.Id }
    foreach ($process in @(Get-CimInstance Win32_Process -Filter "Name='HdrScreenshotCapture.exe' OR Name='HdrScreenshotEditor.exe'")) {
        if ($process.ProcessId -notin $helperPidsBefore -and $process.ExecutablePath -in @((Join-Path $RepositoryRoot 'bin\HdrScreenshotCapture.exe'),(Join-Path $RepositoryRoot 'bin\HdrScreenshotEditor.exe'))) {
            Stop-Process -Id $process.ProcessId -ErrorAction SilentlyContinue
        }
    }
    $key = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($registryPath)
    foreach ($name in $key.GetValueNames()) { if (-not $snapshot.ContainsKey($name)) { $key.DeleteValue($name) } }
    foreach ($name in $snapshot.Keys) { $key.SetValue($name,$snapshot[$name].Value,$snapshot[$name].Kind) }
    $key.Close()
    if (-not $original) { [Microsoft.Win32.Registry]::CurrentUser.DeleteSubKey($registryPath,$false) }
    Write-Host "Restored this run's starting registry values; recovery snapshot retained: $backupPath"
}
