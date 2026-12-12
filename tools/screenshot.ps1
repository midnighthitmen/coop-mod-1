# Dev: screenshot of the BioShock window -> path given as first argument
param([string]$Out, [string]$Crop = "")   # Crop: "x,y,w,h" as fractions of the window -> full-resolution cut-out
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public class W { [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
 public struct RECT { public int L, T, R, B; } }
"@
$p = Get-Process BioshockHD -ErrorAction Stop | Select-Object -First 1
$h = $p.MainWindowHandle
$r = New-Object W+RECT; [W]::GetWindowRect($h, [ref]$r) | Out-Null
$w = $r.R - $r.L; $hgt = $r.B - $r.T
$bmp = New-Object System.Drawing.Bitmap $w, $hgt
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($r.L, $r.T, 0, 0, $bmp.Size)
if ($Crop) {
  $c = $Crop.Split(',') | ForEach-Object { [double]$_ }
  $rect = New-Object System.Drawing.Rectangle ([int]($c[0]*$w)), ([int]($c[1]*$hgt)), ([int]($c[2]*$w)), ([int]($c[3]*$hgt))
  $bmp.Clone($rect, $bmp.PixelFormat).Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
} else {
  $small = New-Object System.Drawing.Bitmap $bmp, ([int]($w/2)), ([int]($hgt/2))
  $small.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
}
"saved $Out ($w x $hgt)"
