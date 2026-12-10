param(
    [ValidateSet('Launch','Capture','Command','Status','Close')][string]$Action='Status',
    [string]$Command,
    [string]$Output='C:\Users\mman9\grandma2-linux-research\evidence\host-onpc.png'
)
$ErrorActionPreference='Stop'
$root=Join-Path $env:LOCALAPPDATA 'GrandMA2Reference'
$exe=Join-Path $root 'host-onpc\gma2onpc.exe'
$ledger=Join-Path $root 'host-session.json'
$data='C:\ProgramData\MA Lighting Technologies\grandma\gma2_V_3.9.63'
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public class ReferenceWindow {
 [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left,Top,Right,Bottom; }
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out Rect r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h,int command);
 [DllImport("user32.dll")] public static extern void SwitchToThisWindow(IntPtr h,bool altTab);
 [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
 [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
 [DllImport("user32.dll",SetLastError=true)] public static extern bool AttachThreadInput(uint from,uint to,bool attach);
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint msg,IntPtr w,IntPtr l);
}
'@
if($Action -eq 'Launch') {
    if(@(Get-Process gma2onpc -ErrorAction SilentlyContinue).Count){throw 'Existing onPC instance; refusing to interfere'}
    $rules=@(Get-NetFirewallRule -PolicyStore ActiveStore -Name 'GrandMA2ReferenceOffline-*')
    if($rules.Count -ne 2 -or @($rules|Where-Object {$_.Action -ne 'Block' -or $_.Enabled -ne 'True'}).Count){throw 'Active blocking rules missing'}
    foreach($r in $rules){if(($r|Get-NetFirewallApplicationFilter).Program -ne $exe){throw 'Firewall path mismatch'}}
    $backup=Join-Path $root ('host-backup-'+[Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory $backup|Out-Null
    foreach($name in @('gma2_local_settings','gma2_local_settings.backup','gma2_settings','gma2_settings.backup')){
        $source=Join-Path $data $name
        if(Test-Path -LiteralPath $source -PathType Leaf){Copy-Item -LiteralPath $source -Destination $backup}
    }
    $baseline=@(Get-ChildItem -LiteralPath (Join-Path $data 'shows') -File|Select-Object Name,Length,LastWriteTimeUtc)
    $show='arch_reference_'+[Guid]::NewGuid().ToString('N').Substring(0,12)
    $showPath=Join-Path $data ('shows\'+$show+'.show.gz')
    [IO.File]::Copy('C:\Users\mman9\grandma2-linux-research\vendor\gma2\demoshows\rpu demo show.show.gz',$showPath,$false)
    $record=@{exe=$exe;backup=$backup;referenceShow=$show;referenceShowPath=$showPath;originalShowMetadata=$baseline;startedUtc=[DateTime]::UtcNow.ToString('o')}
    $record|ConvertTo-Json -Depth 5|Set-Content -Encoding UTF8 $ledger
    $p=Start-Process -FilePath $exe -WorkingDirectory (Split-Path $exe) -PassThru
    $record.processId=$p.Id
    $record|ConvertTo-Json -Depth 5|Set-Content -Encoding UTF8 $ledger
    try{$null=$p.WaitForInputIdle(25000)}catch{Write-Warning $_.Exception.Message}
    Start-Sleep -Seconds 6
} else {
    $record=Get-Content -Raw -LiteralPath $ledger|ConvertFrom-Json
    $p=Get-Process -Id $record.processId -ErrorAction Stop
}
$p.Refresh()
if($p.HasExited){throw 'Reference process exited'}
if($p.Path -ne $exe){throw 'Process identity/path mismatch'}
if($Action -eq 'Close') {
    $null=$p.CloseMainWindow()
    if(-not $p.WaitForExit(15000)){throw 'Reference app is waiting for confirmation; not force-closing'}
    'Reference process closed. Settings backup retained for explicit restoration.'
    exit 0
}
$h=$p.MainWindowHandle
if(-not $h){throw 'No reference window available yet'}
if($Action -eq 'Command') {
    if(-not $Command -or $Command.Contains("`n") -or $Command.Contains("`r")){throw 'Provide exactly one command line'}
    Add-Type -AssemblyName System.Windows.Forms
    [Windows.Forms.Application]::DoEvents()
    [uint32]$foregroundPid=0
    $foregroundThread=[ReferenceWindow]::GetWindowThreadProcessId([ReferenceWindow]::GetForegroundWindow(),[ref]$foregroundPid)
    $controllerThread=[ReferenceWindow]::GetCurrentThreadId()
    $attached=$false
    try {
        if($foregroundThread -and $foregroundThread -ne $controllerThread){
            $attached=[ReferenceWindow]::AttachThreadInput($controllerThread,$foregroundThread,$true)
        }
        $null=[ReferenceWindow]::ShowWindow($h,9)
        $null=[ReferenceWindow]::SetForegroundWindow($h)
    } finally {
        if($attached){$null=[ReferenceWindow]::AttachThreadInput($controllerThread,$foregroundThread,$false)}
    }
    Start-Sleep -Milliseconds 200
    $null=[ReferenceWindow]::GetWindowThreadProcessId([ReferenceWindow]::GetForegroundWindow(),[ref]$foregroundPid)
    if($foregroundPid -ne $p.Id){throw 'Reference app did not acquire foreground; no keys sent'}
    $keys=-join @($Command.ToCharArray()|ForEach-Object {
        if('+^%~(){}[]'.Contains([string]$_)){'{'+[string]$_+'}'}else{[string]$_}
    })
    [Windows.Forms.SendKeys]::SendWait($keys)
    $null=[ReferenceWindow]::GetWindowThreadProcessId([ReferenceWindow]::GetForegroundWindow(),[ref]$foregroundPid)
    if($foregroundPid -ne $p.Id){throw 'Focus changed; command not submitted'}
    [Windows.Forms.SendKeys]::SendWait('{ENTER}')
    Start-Sleep -Seconds 3
}
if($Action -in @('Launch','Capture','Command')) {
    $rect=[ReferenceWindow+Rect]::new()
    if(-not [ReferenceWindow]::GetWindowRect($h,[ref]$rect)){throw 'Cannot determine app window rectangle'}
    $bitmap=[Drawing.Bitmap]::new(($rect.Right-$rect.Left),($rect.Bottom-$rect.Top))
    $graphics=[Drawing.Graphics]::FromImage($bitmap)
    $dc=$graphics.GetHdc()
    try{$captured=[ReferenceWindow]::PrintWindow($h,$dc,2)}finally{$graphics.ReleaseHdc($dc)}
    try{
        if(-not $captured){throw 'Window capture failed; no desktop-wide fallback used'}
        $bitmap.Save($Output,[Drawing.Imaging.ImageFormat]::Png)
    }finally{$graphics.Dispose();$bitmap.Dispose()}
}
[pscustomobject]@{ProcessId=$p.Id;Executable=$p.Path;Window=$p.MainWindowTitle;Handle=$h.ToInt64();ReferenceShow=$record.referenceShow;Snapshot=$Output}|ConvertTo-Json -Compress
