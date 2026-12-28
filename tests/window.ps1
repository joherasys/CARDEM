# Clicks through the real window and takes pictures of it. Run with powershell.exe (5.1).
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing; using System.Runtime.InteropServices;
public class W {
 [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
 [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
 [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr h, out RECT r);
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 public struct RECT { public int L,T,R,B; }
 public static string Size(IntPtr h) { RECT r; GetWindowRect(h, out r); return (r.R-r.L) + "x" + (r.B-r.T); }
 public static void Shot(IntPtr h, string p) { RECT r; GetWindowRect(h, out r); using (var b = new Bitmap(r.R-r.L, r.B-r.T)) { using (var g = Graphics.FromImage(b)) { var dc = g.GetHdc(); PrintWindow(h, dc, 2); g.ReleaseHdc(dc); } b.Save(p); } }
 public static void Key(IntPtr h, int k) { PostMessage(h, 0x100, (IntPtr)k, (IntPtr)1); }
 public static void Click(IntPtr h, float x, float y) { RECT r; GetClientRect(h, out r); float s = Math.Min(r.R/1600f, r.B/900f); int px=(int)((r.R-1600*s)/2+x*s), py=(int)((r.B-900*s)/2+y*s); var l=(IntPtr)(py<<16|px); PostMessage(h,0x201,(IntPtr)1,l); System.Threading.Thread.Sleep(80); PostMessage(h,0x202,IntPtr.Zero,l); }
}
'@
[void][W]::SetProcessDPIAware()
$root = Split-Path $PSScriptRoot
$p = Get-Process CARDEM -ErrorAction SilentlyContinue | Where-Object Path -eq "$root\CARDEM.exe" | Select-Object -First 1
if (-not $p) { $p = Start-Process "$root\CARDEM.exe" -PassThru; Start-Sleep 3 }
$p.Refresh(); $h = $p.MainWindowHandle; "window $([W]::Size($h))"
$null = $p.Handle
function Cpu($what, $s) { $p.Refresh(); $a = $p.TotalProcessorTime.TotalSeconds; Start-Sleep $s; $p.Refresh(); "{0}: {1:n0}% of one core" -f $what, (($p.TotalProcessorTime.TotalSeconds - $a) / $s * 100) }
[W]::Click($h, 330, 705); Start-Sleep 1
Cpu 'poker, cards moving' 4
[W]::Shot($h, "$root\build\real1.png")
[W]::Key($h, 0x7A); Start-Sleep 2; "full screen $([W]::Size($h))"
[W]::Shot($h, "$root\build\real2.png")
[W]::Key($h, 0x7A); Start-Sleep 1; "back to $([W]::Size($h))"
"memory {0:n0} MB" -f ($p.WorkingSet64 / 1MB)
[void][W]::PostMessage($h, 0x10, [IntPtr]::Zero, [IntPtr]::Zero); Start-Sleep 1
$p.Refresh()
if (-not $p.HasExited) { 'asked before closing (chips in the pot)'; [W]::Shot($h, "$root\build\real3.png"); [W]::Click($h, 655, 520) }
"closed: $($p.WaitForExit(5000)), exit code $($p.ExitCode)"
Get-Content "$env:APPDATA\CARDEM\profile.txt" | Select-Object -First 3
