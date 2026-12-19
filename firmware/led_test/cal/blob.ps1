# Measure LED light in photos relative to a dark frame.
#   blob.ps1 -Dark d.jpg -Images a.jpg,b.jpg [-Roi x,y,w,h] [-Find]
# -Find: report the brightest spot (centroid) of each image after dark subtraction.
# Otherwise: sum linearised (sRGB -> linear) R,G,B over the ROI, minus dark, and
# count clipped pixels (>= 250) so saturated measurements can be thrown out.
param([string]$Dark, [string[]]$Images, [int[]]$Roi, [switch]$Find, [double[]]$MaskX, [double[]]$MaskY, [double]$MaskR = 0)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
if (-not ('Blob' -as [type])) {
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class Blob {
    static double[] lin = new double[256];
    static Blob() { for (int i = 0; i < 256; i++) { double c = i / 255.0; lin[i] = c <= 0.04045 ? c / 12.92 : Math.Pow((c + 0.055) / 1.055, 2.4); } }
    public static byte[] Load(string path, out int w, out int h) {
        using (var bmp = new Bitmap(path)) {
            w = bmp.Width; h = bmp.Height;
            var d = bmp.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
            var buf = new byte[d.Stride * h];
            Marshal.Copy(d.Scan0, buf, 0, buf.Length);
            int stride = d.Stride; bmp.UnlockBits(d);
            var px = new byte[w * h * 3];
            for (int y = 0; y < h; y++) Buffer.BlockCopy(buf, y * stride, px, y * w * 3, w * 3);
            return px;  // B,G,R
        }
    }
    // [sumR, sumG, sumB, clipped, peakX, peakY]
    public static double[] Measure(string img, string dark, int x0, int y0, int rw, int rh) {
        int w, h, w2, h2;
        var a = Load(img, out w, out h); var b = Load(dark, out w2, out h2);
        double r = 0, g = 0, bl = 0; int clip = 0; double best = -1; int bx = 0, by = 0;
        for (int y = y0; y < y0 + rh; y++) for (int x = x0; x < x0 + rw; x++) {
            int i = (y * w + x) * 3;
            double db = lin[a[i]] - lin[b[i]], dg = lin[a[i+1]] - lin[b[i+1]], dr = lin[a[i+2]] - lin[b[i+2]];
            bl += db; g += dg; r += dr;
            if (a[i] >= 250 || a[i+1] >= 250 || a[i+2] >= 250) clip++;
            double s = dr + dg + db; if (s > best) { best = s; bx = x; by = y; }
        }
        return new double[] { r, g, bl, clip, bx, by };
    }
    // Same as Measure, but skips pixels within radius rad of any (cx[k], cy[k]).
    public static double[] MeasureMasked(string img, string dark, int x0, int y0, int rw, int rh, double[] cx, double[] cy, double rad) {
        int w, h, w2, h2;
        var a = Load(img, out w, out h); var b = Load(dark, out w2, out h2);
        double r = 0, g = 0, bl = 0; int clip = 0, n = 0;
        for (int y = y0; y < y0 + rh; y++) for (int x = x0; x < x0 + rw; x++) {
            bool skip = false;
            for (int k = 0; k < cx.Length; k++) { double dx = x - cx[k], dy = y - cy[k]; if (dx * dx + dy * dy < rad * rad) { skip = true; break; } }
            if (skip) continue;
            int i = (y * w + x) * 3; n++;
            bl += lin[a[i]] - lin[b[i]]; g += lin[a[i+1]] - lin[b[i+1]]; r += lin[a[i+2]] - lin[b[i+2]];
            if (a[i] >= 250 || a[i+1] >= 250 || a[i+2] >= 250) clip++;
        }
        return new double[] { r, g, bl, clip, n };
    }
    // Centroid of one colour channel (0=R, 1=G, 2=B) only, pixels above 25% of its peak.
    // Pixels within clipRad of a clipped pixel (in either frame) are ignored, so small
    // saturated lights elsewhere in the room (a charger LED) don't win over the glow.
    public static double[] CentroidChannel(string img, string dark, int ch, int clipRad) {
        int w, h, w2, h2;
        var a = Load(img, out w, out h); var b = Load(dark, out w2, out h2);
        int o = 2 - ch;  // memory order B,G,R
        var bad = new bool[w * h];
        for (int p = 0; p < w * h; p++) {
            int i = p * 3; bool c = false;
            for (int k = 0; k < 3; k++) if (a[i + k] >= 250 || b[i + k] >= 250) c = true;
            if (!c) continue;
            int px = p % w, py = p / w;
            for (int y = Math.Max(0, py - clipRad); y <= Math.Min(h - 1, py + clipRad); y++)
                for (int x = Math.Max(0, px - clipRad); x <= Math.Min(w - 1, px + clipRad); x++) bad[y * w + x] = true;
        }
        var s = new double[w * h]; double peak = 0;
        for (int p = 0; p < w * h; p++) { if (bad[p]) continue; int i = p * 3 + o; s[p] = Math.Max(0, lin[a[i]] - lin[b[i]]); if (s[p] > peak) peak = s[p]; }
        double sx = 0, sy = 0, sw = 0; int n = 0;
        for (int p = 0; p < w * h; p++) if (s[p] > peak * 0.25) { sx += s[p] * (p % w); sy += s[p] * (p / w); sw += s[p]; n++; }
        return new double[] { sx / sw, sy / sw, peak, n };
    }
    // Light-weighted centroid of pixels above 25% of the peak (after dark subtraction).
    public static double[] Centroid(string img, string dark) {
        int w, h, w2, h2;
        var a = Load(img, out w, out h); var b = Load(dark, out w2, out h2);
        var s = new double[w * h]; double peak = 0;
        for (int p = 0; p < w * h; p++) { int i = p * 3;
            s[p] = Math.Max(0, lin[a[i]] - lin[b[i]]) + Math.Max(0, lin[a[i+1]] - lin[b[i+1]]) + Math.Max(0, lin[a[i+2]] - lin[b[i+2]]);
            if (s[p] > peak) peak = s[p]; }
        double sx = 0, sy = 0, sw = 0; int n = 0;
        for (int p = 0; p < w * h; p++) if (s[p] > peak * 0.25) { sx += s[p] * (p % w); sy += s[p] * (p / w); sw += s[p]; n++; }
        return new double[] { sx / sw, sy / sw, peak, n };
    }
}
'@
}
foreach ($img in $Images) {
    $n = Split-Path $img -Leaf
    if ($Find) {
        $c = [Blob]::Centroid($img, $Dark)
        '{0,-22} centroid=({1:N0},{2:N0}) peak={3:N3} px>25%={4}' -f $n, $c[0], $c[1], $c[2], $c[3]
    } elseif ($MaskR -gt 0) {
        $m = [Blob]::MeasureMasked($img, $Dark, $Roi[0], $Roi[1], $Roi[2], $Roi[3], $MaskX, $MaskY, $MaskR)
        '{0,-22} R={1,9:N2} G={2,9:N2} B={3,9:N2} clipped={4} px={5}' -f $n, $m[0], $m[1], $m[2], $m[3], $m[4]
    } else {
        $m = [Blob]::Measure($img, $Dark, $Roi[0], $Roi[1], $Roi[2], $Roi[3])
        '{0,-22} R={1,8:N2} G={2,8:N2} B={3,8:N2} clipped={4}' -f $n, $m[0], $m[1], $m[2], $m[3]
    }
}
