param([string]$RepositoryRoot = (Split-Path -Parent $PSScriptRoot))
$ErrorActionPreference='Stop'
# Explicit desktop-only QA. Never included in unattended verify.ps1.
Add-Type @'
using System;
using System.Text;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public static class CaptureSmoke {
 public delegate bool EnumProc(IntPtr w,IntPtr d);
 [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc p,IntPtr d);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w,out uint p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr w,StringBuilder s,int n);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr w);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr w,uint m,IntPtr a,IntPtr b);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr w,uint m,IntPtr a,IntPtr b);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr w,int id);
 [DllImport("user32.dll")] public static extern uint GetClipboardSequenceNumber();
 public static IntPtr Find(uint pid,string name) { IntPtr result=IntPtr.Zero; EnumWindows((w,d)=>{uint p;GetWindowThreadProcessId(w,out p);var s=new StringBuilder(256);GetClassName(w,s,256);if(p==pid&&s.ToString()==name)result=w;return true;},IntPtr.Zero);return result; }
}
'@
$bin=Join-Path $RepositoryRoot 'bin'
$exe=Join-Path $bin 'HdrScreenshotAssistant.exe'
if(Get-Process HdrScreenshotAssistant -ErrorAction SilentlyContinue){throw 'Standalone host already running; leave user session untouched.'}
$reg='Software\InjunaId\HdrScreenshotAssistant'
$original=[Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($reg)
$existed=$null -ne $original
$saved=@{}
if($original){foreach($n in $original.GetValueNames()){$saved[$n]=@{Value=$original.GetValue($n,$null,[Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames);Kind=$original.GetValueKind($n)}};$original.Close()}
$before=@(Get-CimInstance Win32_Process | Where-Object {$_.ExecutablePath -in @((Join-Path $bin 'HdrScreenshotCapture.exe'),(Join-Path $bin 'HdrScreenshotEditor.exe'))} | Select-Object -ExpandProperty ProcessId)
$backup=Join-Path $RepositoryRoot 'obj\capture-smoke-registry-backup.clixml'
if(Test-Path -LiteralPath $backup){throw "Unresolved registry backup exists: $backup. Restore it before running again."}
[void][IO.Directory]::CreateDirectory((Split-Path -Parent $backup))
@{Existed=$existed;Values=$saved;Subkey=$reg} | Export-Clixml -LiteralPath $backup
# Verify recoverable serialization BEFORE any registry mutation.
$durable=Import-Clixml -LiteralPath $backup
if($durable.Subkey -ne $reg -or $durable.Values.Count -ne $saved.Count){throw 'Registry backup validation failed'}
$app=$null
function Wait-Until([scriptblock]$Condition,[string]$Description,[int]$Seconds=25){$end=[DateTime]::UtcNow.AddSeconds($Seconds);do{$v=& $Condition;if($v){return $v};Start-Sleep -Milliseconds 100}while([DateTime]::UtcNow -lt $end);throw "Timeout: $Description"}
function Editors { @(Get-CimInstance Win32_Process -Filter "Name='HdrScreenshotEditor.exe'" | Where-Object {$_.ExecutablePath -eq (Join-Path $bin 'HdrScreenshotEditor.exe') -and $_.ProcessId -notin $before -and $_.CommandLine -match '--(?:select|edit)-file'}) }
function Wait-Editor([string]$Class,[string]$Flag){Wait-Until {foreach($p in (Editors)){$h=[CaptureSmoke]::Find($p.ProcessId,$Class);if($h -ne [IntPtr]::Zero -and [CaptureSmoke]::IsWindowVisible($h)){if($p.CommandLine -notlike "*$Flag*"){throw 'Wrong editor mode'};return @{Process=$p;Window=$h}}}} $Class}
function Check-Bmp([string]$Path){$b=[IO.File]::ReadAllBytes($Path);if($b.Length -lt 54 -or $b[0] -ne 66 -or $b[1] -ne 77){throw 'Not a BMP'};$w=[BitConverter]::ToInt32($b,18);$h=[Math]::Abs([BitConverter]::ToInt32($b,22));if($w -le 0 -or $h -le 0){throw 'Invalid BMP dimensions'};Write-Host "PASS BMP $w x $h ($($b.Length) bytes)"}
function Post([IntPtr]$Window,[int]$Message,[int]$W=0,[int]$L=0){if(-not [CaptureSmoke]::PostMessage($Window,$Message,[IntPtr]$W,[IntPtr]$L)){throw 'PostMessage failed'}}
try {
 $key=[Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($reg)
 foreach($n in @('CopyToClipboard','OpenEditor','ScreenshotHotkeyMod','ScreenshotHotkeyVk','FullscreenHotkeyMod','FullscreenHotkeyVk')){$key.SetValue($n,0,[Microsoft.Win32.RegistryValueKind]::DWord)}
 $key.SetValue('Language',1,[Microsoft.Win32.RegistryValueKind]::DWord);$key.Close()
 $app=Start-Process $exe -PassThru
 $settings=Wait-Until {$h=[CaptureSmoke]::Find($app.Id,'HdrScreenshotAssistant.Settings');if($h -ne [IntPtr]::Zero){$h}} 'visible settings'
 if(-not [CaptureSmoke]::IsWindowVisible($settings)){throw 'Settings hidden at launch'}
 $tray=[CaptureSmoke]::Find($app.Id,'HdrScreenshotAssistantTrayWindow')
 Write-Host "PASS visible host PID=$($app.Id)"
 $server=Wait-Until {Get-CimInstance Win32_Process -Filter "Name='HdrScreenshotCapture.exe'" | Where-Object {$_.ExecutablePath -eq (Join-Path $bin 'HdrScreenshotCapture.exe') -and $_.CommandLine -like "*--parent-pid $($app.Id)*"}} 'own capture server'
 if($server.ParentProcessId -ne $app.Id -or $server.CommandLine -notlike '*--pipe-name HdrScreenshotCapture *'){throw 'Helper ownership/pipe mismatch'}
 Write-Host 'PASS independent helper parent and HdrScreenshotCapture pipe'
 $sequence=[CaptureSmoke]::GetClipboardSequenceNumber()
 Post $tray 0x312 2
 $capture=Wait-Until {Get-ChildItem (Join-Path $env:TEMP 'HdrScreenshotAssistant') -Filter "fullscreen-*-$($app.Id)-*.bmp" -ErrorAction SilentlyContinue | Where-Object {$_.Length -gt 54} | Sort-Object LastWriteTime -Descending | Select-Object -First 1} 'fullscreen BMP'
 Check-Bmp $capture.FullName
 Start-Sleep -Milliseconds 600
 if((Editors).Count -ne 0){throw 'openEditor=false launched editor'}
 if([CaptureSmoke]::GetClipboardSequenceNumber() -ne $sequence){throw 'copy=false changed clipboard'}
 Write-Host 'PASS fullscreen copy=false/openEditor=false; clipboard sequence unchanged'
 Post $tray 0x312 1
 Post $tray 0x312 1
 $edit=Wait-Editor 'HdrScreenshotEditorRegionWindow' '--select-file'
 $m=[regex]::Match($edit.Process.CommandLine,'--select-file\s+"([^"]+)"');if(-not $m.Success){throw 'Input path missing'}
 Check-Bmp $m.Groups[1].Value
 if($m.Groups[1].Value -notmatch '-3\.bmp$'){throw "Rapid requests did not select latest generation: $($m.Groups[1].Value)"}
 Start-Sleep -Milliseconds 800
 $visibleEditors=@(foreach($p in (Editors)){$h=[CaptureSmoke]::Find($p.ProcessId,'HdrScreenshotEditorRegionWindow');if($h -ne [IntPtr]::Zero -and [CaptureSmoke]::IsWindowVisible($h)){$p}})
 if($visibleEditors.Count -ne 1){throw "Rapid requests left $($visibleEditors.Count) visible region editors"}
 if($app.HasExited){throw 'Host crashed during rapid captures'}
 Write-Host 'PASS rapid region requests leave one --select-file editor; host alive'
 Write-Host 'SKIP crop clipboard: no clipboard read/write; preserve native/private formats'
 Post $tray 0x10
 if(-not $app.WaitForExit(5000)){throw 'Host exit timed out'}
 Write-Host 'PASS clean host exit'
} finally {
 if($app -and -not $app.HasExited){Stop-Process -Id $app.Id}
 foreach($p in @(Get-CimInstance Win32_Process -Filter "Name='HdrScreenshotCapture.exe' OR Name='HdrScreenshotEditor.exe'")){if($p.ProcessId -notin $before -and $p.ExecutablePath -in @((Join-Path $bin 'HdrScreenshotCapture.exe'),(Join-Path $bin 'HdrScreenshotEditor.exe'))){Stop-Process -Id $p.ProcessId -ErrorAction SilentlyContinue}}
 $key=[Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($reg)
 foreach($n in $key.GetValueNames()){if(-not $saved.ContainsKey($n)){$key.DeleteValue($n)}}
 foreach($n in $saved.Keys){$key.SetValue($n,$saved[$n].Value,$saved[$n].Kind)};$key.Close()
 if(-not $existed){[Microsoft.Win32.Registry]::CurrentUser.DeleteSubKey($reg,$false)}
 Remove-Item -LiteralPath $backup
 Write-Host 'CLEANUP own processes closed; standalone registry restored'
}
