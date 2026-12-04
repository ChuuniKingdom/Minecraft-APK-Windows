// NIMBUS - whole-desktop capture helper (Windows).
//
// Loaded by the acceptance scripts via:
//     Add-Type -Path <this file> -ReferencedAssemblies "System.Drawing"
//
// Takes a BitBlt of the whole virtual screen, so the picture shows what the
// user actually sees while the acceptance run is going on (the sign-in
// window, the game window and any system dialog that steps in front of
// them).  A capture of a single window can not answer that question.

using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

public static class ScreenGrab
{
    [DllImport("user32.dll")]
    static extern IntPtr GetDC(IntPtr hwnd);

    [DllImport("user32.dll")]
    static extern int ReleaseDC(IntPtr hwnd, IntPtr hdc);

    [DllImport("gdi32.dll")]
    static extern bool BitBlt(IntPtr dst, int x, int y, int w, int h, IntPtr src, int sx, int sy, uint rop);

    [DllImport("user32.dll")]
    static extern int GetSystemMetrics(int index);

    // Saves the whole virtual screen to `path` and returns its size.
    public static string Shot(string path)
    {
        int w = GetSystemMetrics(78);   // SM_CXVIRTUALSCREEN
        int h = GetSystemMetrics(79);   // SM_CYVIRTUALSCREEN
        if (w <= 0 || h <= 0) return "no virtual screen";
        using (Bitmap bmp = new Bitmap(w, h, PixelFormat.Format32bppArgb))
        using (Graphics g = Graphics.FromImage(bmp)) {
            IntPtr screen = GetDC(IntPtr.Zero);
            IntPtr hdc = g.GetHdc();
            bool ok = BitBlt(hdc, 0, 0, w, h, screen, 0, 0, 0x00CC0020 /*SRCCOPY*/);
            g.ReleaseHdc(hdc);
            ReleaseDC(IntPtr.Zero, screen);
            if (!ok) return "screen grab failed";
            bmp.Save(path, ImageFormat.Png);
        }
        return "virtual screen " + w + "x" + h;
    }
}
