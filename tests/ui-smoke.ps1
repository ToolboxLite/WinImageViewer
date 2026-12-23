param([string]$Executable = "$PSScriptRoot/../build/WinImageViewer.exe")
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class ViewerSmokeNative {
    public delegate bool EnumProc(IntPtr hwnd, IntPtr param);
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc callback, IntPtr param);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr hwnd, StringBuilder value, int capacity);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr hwnd, StringBuilder value, int capacity);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hwnd, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hwnd, out Rect rect);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr hwnd, IntPtr after, int x, int y, int width, int height, uint flags);
    [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr hwnd, int id);
    [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr hwnd);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr hwnd, uint msg, IntPtr wp, StringBuilder value);
    public static int ControlInt(IntPtr hwnd, int id) {
        var value=new StringBuilder(32); SendMessage(GetDlgItem(hwnd,id),13,new IntPtr(value.Capacity),value);
        int number; return int.TryParse(value.ToString(),out number)?number:0;
    }
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")] static extern IntPtr SetControlText(IntPtr hwnd, uint msg, IntPtr wp, string value);
    public static bool SetDlgItemText(IntPtr hwnd, int id, string value) { return SetControlText(GetDlgItem(hwnd,id),12,IntPtr.Zero,value)!=IntPtr.Zero; }
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd, uint msg, UIntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] static extern IntPtr GetDC(IntPtr hwnd);
    [DllImport("user32.dll")] static extern int ReleaseDC(IntPtr hwnd, IntPtr dc);
    [DllImport("gdi32.dll")] static extern int GetDeviceCaps(IntPtr dc, int index);
    [DllImport("user32.dll")] static extern bool SystemParametersInfo(uint action, uint param, out Rect rect, uint flags);
    public static double Scale() {
        var dc=GetDC(IntPtr.Zero); double ui=GetDeviceCaps(dc,88)/96.0; ReleaseDC(IntPtr.Zero,dc);
        Rect work; SystemParametersInfo(48,0,out work,0);
        return Math.Min(ui,Math.Min((work.Right-work.Left)/1004.0,(work.Bottom-work.Top)/570.0));
    }
    public static IntPtr FindClass(int processId, string className, string title) {
        IntPtr found=IntPtr.Zero;
        EnumWindows((hwnd, param) => {
            uint id; GetWindowThreadProcessId(hwnd,out id);
            var name=new StringBuilder(128); GetClassName(hwnd,name,name.Capacity);
            if(id==(uint)processId && name.ToString()==className && (title==null || Title(hwnd)==title)) { found=hwnd; return false; }
            return true;
        },IntPtr.Zero);
        return found;
    }
    [DllImport("user32.dll", SetLastError=true)] public static extern IntPtr SendMessageTimeout(IntPtr hwnd, uint msg, UIntPtr wp, IntPtr lp, uint flags, uint timeout, out UIntPtr result);
    public struct Rect { public int Left, Top, Right, Bottom; }
    public static IntPtr Find(int processId) {
        IntPtr found=IntPtr.Zero;
        EnumWindows((hwnd, param) => {
            uint id; GetWindowThreadProcessId(hwnd, out id);
            var name=new StringBuilder(128); GetClassName(hwnd,name,name.Capacity);
            if(id==(uint)processId && name.ToString()=="WinImageViewerWindow") { found=hwnd; return false; }
            return true;
        },IntPtr.Zero);
        return found;
    }
    public static string Title(IntPtr hwnd) {
        var s=new StringBuilder(1024); GetWindowText(hwnd,s,s.Capacity); return s.ToString();
    }
    public static void Message(IntPtr hwnd, uint message, ulong wp, long lp) {
        UIntPtr result;
        if(SendMessageTimeout(hwnd,message,new UIntPtr(wp),new IntPtr(lp),2,5000,out result)==IntPtr.Zero)
            throw new Exception("Window message timed out");
    }
    public static void Render(IntPtr hwnd, IntPtr dc) { Message(hwnd,0x317,unchecked((ulong)dc.ToInt64()),28); }
}
'@
$output = Join-Path (Split-Path (Resolve-Path $Executable)) 'test-output'
New-Item -ItemType Directory -Path $output -Force | Out-Null
$fixture = Join-Path $output 'sample-01.png'
if (-not (Test-Path $fixture)) { throw 'Run --selftest before the UI smoke test' }
$log = [System.Collections.Generic.List[string]]::new()
$process = Start-Process -FilePath $Executable -ArgumentList ('"' + $fixture + '"') -WindowStyle Hidden -PassThru
$window = [IntPtr]::Zero
function Assert-ViewerState([bool]$Condition, [string]$Name) {
    if (-not $Condition) { throw "UI assertion failed - $Name" }
    $log.Add("PASS  $Name")
}
function Send-ViewerCommand([int]$Command) {
    [ViewerSmokeNative]::Message($window,0x111,[uint64]$Command,0)
}
function Wait-ViewerDialog([string]$Title) {
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    do {
        $dialog = [ViewerSmokeNative]::FindClass($process.Id,'#32770',$Title)
        if ($dialog -ne [IntPtr]::Zero) {
            [ViewerSmokeNative]::Message($dialog,0,0,0)
            if ([ViewerSmokeNative]::ControlInt($dialog,1008) -gt 0 -and [ViewerSmokeNative]::ControlInt($dialog,1009) -gt 0) {
                Start-Sleep -Milliseconds 100
                return $dialog
            }
        }
        Start-Sleep -Milliseconds 50
    } while ([DateTime]::UtcNow -lt $deadline)
    throw "Dialog did not open - $Title"
}
function Close-ViewerDialog([IntPtr]$Handle, [int]$Result) {
    [ViewerSmokeNative]::Message($Handle,0x111,[uint64]$Result,0)
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    while ([ViewerSmokeNative]::IsWindow($Handle)) {
        if ([DateTime]::UtcNow -ge $deadline) { throw 'Dialog did not close' }
        Start-Sleep -Milliseconds 30
    }
    Start-Sleep -Milliseconds 100
}
function Save-ViewerScreenshot([IntPtr]$Handle, [string]$Name) {
    $bounds = [ViewerSmokeNative+Rect]::new()
    [void][ViewerSmokeNative]::GetClientRect($Handle,[ref]$bounds)
    $bitmap = [Drawing.Bitmap]::new($bounds.Right,$bounds.Bottom,[Drawing.Imaging.PixelFormat]::Format32bppRgb)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    $dc = $graphics.GetHdc()
    try { [ViewerSmokeNative]::Render($Handle,$dc) }
    finally { $graphics.ReleaseHdc($dc); $graphics.Dispose() }
    try {
        if ($bitmap.GetPixel(5,5).ToArgb() -eq [Drawing.Color]::Black.ToArgb()) {
            $log.Add("SKIP  $Name capture unavailable for hidden window")
        } else {
            $bitmap.Save((Join-Path $output $Name),[Drawing.Imaging.ImageFormat]::Png)
        }
    } finally { $bitmap.Dispose() }
}
function Send-ViewerClick([int]$X, [int]$Y) {
    $point = [long](($Y -shl 16) -bor $X)
    [ViewerSmokeNative]::Message($window,0x201,1,$point)
    [ViewerSmokeNative]::Message($window,0x202,0,$point)
}
try {
    $deadline = [DateTime]::UtcNow.AddSeconds(15)
    do {
        if ($process.HasExited) { throw 'Viewer exited before creating a window' }
        $window = [ViewerSmokeNative]::Find($process.Id)
        if ($window -ne [IntPtr]::Zero -and [ViewerSmokeNative]::Title($window).Contains('sample-01.png')) { break }
        Start-Sleep -Milliseconds 100
    } while ([DateTime]::UtcNow -lt $deadline)
    Assert-ViewerState ($window -ne [IntPtr]::Zero) 'main window created'
    Assert-ViewerState ([ViewerSmokeNative]::Title($window).Contains('sample-01.png')) 'command-line image opened'
    Assert-ViewerState ([ViewerSmokeNative]::GetMenu($window) -eq [IntPtr]::Zero) 'no duplicate native menu row'
    # Refresh the custom button rectangles before clicking them in a hidden window.
    Save-ViewerScreenshot $window 'ui-smoke.png'
    $scale = [ViewerSmokeNative]::Scale()
    $client = [ViewerSmokeNative+Rect]::new()
    [void][ViewerSmokeNative]::GetClientRect($window,[ref]$client)
    $navY = [int](($client.Bottom + 16*$scale)/2)
    Send-ViewerClick ($client.Right-[int](38*$scale)) $navY
    Assert-ViewerState ([ViewerSmokeNative]::Title($window).Contains('sample-02.jpg')) 'right-side button opens next image'
    Send-ViewerClick ([int](38*$scale)) $navY
    Assert-ViewerState ([ViewerSmokeNative]::Title($window).Contains('sample-01.png')) 'left-side button opens previous image'
    foreach ($id in @(2030,2031,2032,2033)) {
        [void][ViewerSmokeNative]::PostMessage($window,0x111,[UIntPtr][uint64]$id,[IntPtr]::Zero)
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $popup = [ViewerSmokeNative]::FindClass($process.Id,'#32768',$null)
            if ($popup -ne [IntPtr]::Zero) { break }
            Start-Sleep -Milliseconds 50
        } while ([DateTime]::UtcNow -lt $deadline)
        Assert-ViewerState ($popup -ne [IntPtr]::Zero) "grouped menu $id opens"
        [ViewerSmokeNative]::Message($window,0x1F,0,0)
    }
    [void][ViewerSmokeNative]::PostMessage($window,0x111,[UIntPtr][uint64]2028,[IntPtr]::Zero)
    $dialog = Wait-ViewerDialog '工具参数'
    Save-ViewerScreenshot $dialog 'ui-parameters.png'
    Assert-ViewerState ([ViewerSmokeNative]::SetDlgItemText($dialog,1008,'7')) 'set pen width control'
    Assert-ViewerState ([ViewerSmokeNative]::SetDlgItemText($dialog,1009,'18')) 'set mosaic control'
    Assert-ViewerState ([ViewerSmokeNative]::ControlInt($dialog,1008) -eq 7) 'pen width control updated'
    Assert-ViewerState ([ViewerSmokeNative]::ControlInt($dialog,1009) -eq 18) 'mosaic control updated'

    Close-ViewerDialog $dialog 1
    Assert-ViewerState (-not [ViewerSmokeNative]::Title($window).StartsWith('* ')) 'parameters leave image clean'
    [void][ViewerSmokeNative]::PostMessage($window,0x111,[UIntPtr][uint64]2028,[IntPtr]::Zero)
    $dialog = Wait-ViewerDialog '工具参数'
    Assert-ViewerState ([ViewerSmokeNative]::ControlInt($dialog,1008) -eq 7) 'pen width saved'
    Assert-ViewerState ([ViewerSmokeNative]::ControlInt($dialog,1009) -eq 18) 'mosaic block size saved'
    [void][ViewerSmokeNative]::SetDlgItemText($dialog,1008,'22')
    Close-ViewerDialog $dialog 2
    [void][ViewerSmokeNative]::PostMessage($window,0x111,[UIntPtr][uint64]2028,[IntPtr]::Zero)
    $dialog = Wait-ViewerDialog '工具参数'
    Assert-ViewerState ([ViewerSmokeNative]::ControlInt($dialog,1008) -eq 7) 'cancel preserves previous parameters'
    Close-ViewerDialog $dialog 2
    Send-ViewerCommand 2011
    Assert-ViewerState ([ViewerSmokeNative]::Title($window).StartsWith('* ')) 'rotate marks document dirty'
    Send-ViewerCommand 2023
    Assert-ViewerState (-not [ViewerSmokeNative]::Title($window).StartsWith('* ')) 'undo restores clean state'
    Send-ViewerCommand 2024
    Assert-ViewerState ([ViewerSmokeNative]::Title($window).StartsWith('* ')) 'redo restores dirty state'
    Send-ViewerCommand 2023
    Send-ViewerCommand 2006
    Assert-ViewerState ([ViewerSmokeNative]::Title($window).Contains('sample-02.jpg')) 'next image in folder'
    Send-ViewerCommand 2005
    Assert-ViewerState ([ViewerSmokeNative]::Title($window).Contains('sample-01.png')) 'previous image in folder'
    foreach ($id in @(2007,2008,2010,2009)) { Send-ViewerCommand $id }
    $client = [ViewerSmokeNative+Rect]::new()
    [void][ViewerSmokeNative]::GetClientRect($window,[ref]$client)
    $cx = [int]($client.Right/2)
    $cy = [int]($client.Bottom/2)
    $p1 = [long](($cy -shl 16) -bor $cx)
    $p2 = [long]((($cy+30) -shl 16) -bor ($cx+50))
    foreach ($id in @(2017,2018,2019,2020,2021)) {
        Send-ViewerCommand $id
        [ViewerSmokeNative]::Message($window,0x201,1,$p1)
        [ViewerSmokeNative]::Message($window,0x200,1,$p2)
        [ViewerSmokeNative]::Message($window,0x202,0,$p2)
        Assert-ViewerState ([ViewerSmokeNative]::Title($window).StartsWith('* ')) "drawing tool $id edits image"
        Send-ViewerCommand 2023
        Assert-ViewerState (-not [ViewerSmokeNative]::Title($window).StartsWith('* ')) "drawing tool $id supports undo"
    }
    Send-ViewerCommand 2014
    [ViewerSmokeNative]::Message($window,0x201,1,$p1)
    [ViewerSmokeNative]::Message($window,0x200,1,$p2)
    [ViewerSmokeNative]::Message($window,0x202,0,$p2)
    Send-ViewerCommand 2015
    Assert-ViewerState ([ViewerSmokeNative]::Title($window).StartsWith('* ')) 'crop selection commits edit'
    Send-ViewerCommand 2023
    Send-ViewerCommand 2016
    [void][ViewerSmokeNative]::SetWindowPos($window,[IntPtr]::Zero,0,0,[int](980*$scale),[int](540*$scale),0x16)
    Save-ViewerScreenshot $window 'ui-smoke-minimum.png'
    $client = [ViewerSmokeNative+Rect]::new()
    [void][ViewerSmokeNative]::GetClientRect($window,[ref]$client)
    $navY = [int](($client.Bottom + 16*$scale)/2)
    Send-ViewerClick ($client.Right-[int](38*$scale)) $navY
    Assert-ViewerState ([ViewerSmokeNative]::Title($window).Contains('sample-02.jpg')) 'right-side navigation at minimum window size'
    Send-ViewerClick ([int](38*$scale)) $navY
    Assert-ViewerState ([ViewerSmokeNative]::Title($window).Contains('sample-01.png')) 'left-side navigation at minimum window size'
    Save-ViewerScreenshot $window 'ui-smoke.png'
    [ViewerSmokeNative]::Message($window,0x10,0,0)
    Assert-ViewerState ($process.WaitForExit(5000)) 'clean shutdown'
    $log.Add('All UI smoke tests passed')
} finally {
    $log | Set-Content -Encoding utf8 (Join-Path $output 'ui-smoke.txt')
    $log | Write-Output
    if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force }
    $process.Dispose()
}
