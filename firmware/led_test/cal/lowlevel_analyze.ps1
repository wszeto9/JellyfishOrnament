# Analyses a lowlevel.ps1 run: total light (linear R, G, B) from the LEDs in each
# state, minus the dark frame at the same exposure. For each state it uses the
# longest exposure with nothing clipped, scaled to the shortest exposure
# (each step of exposure doubles the light).
#   lowlevel_analyze.ps1 -Dir <run folder> [-Roi x,y,w,h]
param([string]$Dir, [int[]]$Roi = @(640, 500, 460, 320))
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
if (-not ('LowLevel' -as [type])) {
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class LowLevel {
    static double[] lin = new double[256];
    static LowLevel() { for (int i = 0; i < 256; i++) { double c = i / 255.0; lin[i] = c <= 0.04045 ? c / 12.92 : Math.Pow((c + 0.055) / 1.055, 2.4); } }
    static byte[] Load(string path, out int w, out int stride) {
        using (var bmp = new Bitmap(path)) {
            w = bmp.Width;
            var d = bmp.LockBits(new Rectangle(0, 0, bmp.Width, bmp.Height), ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
            var buf = new byte[d.Stride * bmp.Height]; Marshal.Copy(d.Scan0, buf, 0, buf.Length);
            stride = d.Stride; bmp.UnlockBits(d); return buf;
        }
    }
    // [R, G, B, clipped pixels]
    public static double[] Measure(string img, string dark, int x0, int y0, int rw, int rh) {
        int w, s, w2, s2; var a = Load(img, out w, out s); var b = Load(dark, out w2, out s2);
        double r = 0, g = 0, bl = 0; int clip = 0;
        for (int y = y0; y < y0 + rh; y++) for (int x = x0; x < x0 + rw; x++) {
            int i = y * s + x * 3;
            bl += lin[a[i]] - lin[b[i]]; g += lin[a[i + 1]] - lin[b[i + 1]]; r += lin[a[i + 2]] - lin[b[i + 2]];
            if (a[i] >= 250 || a[i + 1] >= 250 || a[i + 2] >= 250) clip++;
        }
        return new double[] { r, g, bl, clip };
    }
}
'@
}
$states = Get-Content (Join-Path $Dir 'states.csv') | Where-Object { $_.Trim() -and -not $_.StartsWith('#') } | ForEach-Object { , ($_.Split(',') | ForEach-Object { $_.Trim() }) }
$exps = Get-ChildItem $Dir -Filter 'e*_dark.jpg' | ForEach-Object { [int]($_.Name -replace '^e(\d+)_dark\.jpg$', '$1') } | Sort-Object -Descending   # 8 = 2^-8 s, shortest, first
$base = $exps[0]
foreach ($s in $states) {
    $best = $null
    foreach ($e in $exps) {
        $img = Join-Path $Dir ("e{0}_{1}.jpg" -f $e, $s[0])
        if (-not (Test-Path $img)) { continue }
        $m = [LowLevel]::Measure($img, (Join-Path $Dir "e${e}_dark.jpg"), $Roi[0], $Roi[1], $Roi[2], $Roi[3])
        if ($m[3] -gt 0) { continue }                       # clipped
        $k = [math]::Pow(2, $e - $base)                     # longer exposures (smaller e) gather more light
        $best = [pscustomobject]@{ state = $s[0]; rgb = $s[1]; exp = -$e; R = $m[0] * $k; G = $m[1] * $k; B = $m[2] * $k }
    }
    if (-not $best) { $best = [pscustomobject]@{ state = $s[0]; rgb = $s[1]; exp = 'clip'; R = 0; G = 0; B = 0 } }
    $best
}
