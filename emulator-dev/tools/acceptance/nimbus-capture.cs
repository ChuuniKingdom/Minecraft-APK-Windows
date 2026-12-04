// NIMBUS — acceptance capture + synthetic input helper (Windows).
//
// Loaded by capture-window.ps1 / acceptance-run.ps1 via:
//     Add-Type -Path <this file>
//
// Everything here is observation-only: it looks at the client window that the
// port creates, renders it into a bitmap and reports a coarse "is anything
// drawn" signal. It never touches product code.
//
// Capture methods, in order of reliability:
//   * Screen  — BitBlt of the window's screen rectangle. Works for OpenGL
//               windows, but needs the window to be visible on the desktop.
//   * Print   — PrintWindow(PW_RENDERFULLCONTENT). Does not need the window to
//               be visible, but often returns black for GL surfaces.
// Callers compare both and report whichever is informative.
//
// IMPORTANT: only the CLIENT area is measured. The client area is the GL
// surface the guest draws into; the window frame and the desktop behind it
// contribute colours that have nothing to do with what the guest rendered, and
// counting them turns an empty window into a false "the guest drew a frame".

using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Threading;

public static class NimbusCapture
{
    // ---- Win32 -------------------------------------------------------------
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    public static extern IntPtr FindWindow(string cls, string title);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool GetClientRect(IntPtr hwnd, out RECT rect);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool ClientToScreen(IntPtr hwnd, ref POINT pt);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool IsWindowVisible(IntPtr hwnd);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool PrintWindow(IntPtr hwnd, IntPtr hdc, uint flags);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool SetForegroundWindow(IntPtr hwnd);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool BringWindowToTop(IntPtr hwnd);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool ShowWindow(IntPtr hwnd, int cmd);

    // ExactSpelling must be true: with CharSet.Unicode the CLR otherwise
    // appends another "W" to the name and looks for "GetWindowTextWW", which
    // does not exist. The entry point is then never found and the call fails.
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode, ExactSpelling = true)]
    public static extern bool GetWindowTextW(IntPtr hwnd, System.Text.StringBuilder s, int max);

    // Same CharSet rule as GetWindowTextW above: without CharSet.Unicode the
    // UTF-16 class name lands in an ANSI buffer and reads back truncated at
    // the first NUL ("GLFW30" -> "G", "XalWebViewEmbedWindow" -> "X").
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode, ExactSpelling = true)]
    public static extern int GetClassNameW(IntPtr hwnd, System.Text.StringBuilder s, int max);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool EnumWindows(EnumWindowsProc cb, IntPtr lparam);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool PostMessage(IntPtr hwnd, uint msg, IntPtr wp, IntPtr lp);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool SetCursorPos(int x, int y);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool GetCursorPos(out POINT p);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern void mouse_event(uint flags, uint dx, uint dy, uint data, IntPtr extra);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern void keybd_event(byte vk, byte scan, uint flags, IntPtr extra);

    public delegate bool EnumWindowsProc(IntPtr hwnd, IntPtr lparam);

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }

    [StructLayout(LayoutKind.Sequential)]
    public struct POINT { public int X, Y; }

    public const uint WM_MOUSEMOVE = 0x0200;
    public const uint WM_LBUTTONDOWN = 0x0201;
    public const uint WM_LBUTTONUP = 0x0202;
    public const uint WM_KEYDOWN = 0x0100;
    public const uint WM_KEYUP = 0x0101;
    public const uint WM_CHAR = 0x0102;
    public const uint MOUSEEVENTF_LEFTDOWN = 0x0002;
    public const uint MOUSEEVENTF_LEFTUP = 0x0004;
    public const uint MOUSEEVENTF_ABSOLUTE = 0x8000;
    public const uint KEYEVENTF_KEYUP = 0x0002;

    // ---- public API --------------------------------------------------------

    // Titles of every visible top-level window owned by a given pid,
    // separated by '|'. Used to discover the real window title.
    public static string Titles(uint targetPid)
    {
        System.Text.StringBuilder sb = new System.Text.StringBuilder();
        EnumWindows(delegate(IntPtr hwnd, IntPtr lparam) {
            uint pid;
            GetWindowThreadProcessId(hwnd, out pid);
            if (pid == targetPid && IsWindowVisible(hwnd)) {
                System.Text.StringBuilder t = new System.Text.StringBuilder(256);
                GetWindowTextW(hwnd, t, 256);
                sb.Append(t.ToString()).Append("|");
            }
            return true;
        }, IntPtr.Zero);
        return sb.ToString();
    }

    // Inventory of every visible top-level window of a pid, one entry per
    // line: "hwnd=0x.. title='..' class='..' size=WxH at=X,Y".
    // The client may own more than one window (game window, helper windows),
    // so the caller can pick the right one instead of guessing by title.
    public static string Inventory(uint targetPid)
    {
        System.Text.StringBuilder sb = new System.Text.StringBuilder();
        EnumWindows(delegate(IntPtr hwnd, IntPtr lparam) {
            uint pid;
            GetWindowThreadProcessId(hwnd, out pid);
            if (pid != targetPid || !IsWindowVisible(hwnd)) return true;
            System.Text.StringBuilder t = new System.Text.StringBuilder(256);
            GetWindowTextW(hwnd, t, 256);
            System.Text.StringBuilder c = new System.Text.StringBuilder(256);
            GetClassNameW(hwnd, c, 256);
            RECT r;
            GetWindowRect(hwnd, out r);
            sb.Append("hwnd=0x").Append(hwnd.ToString("X"))
              .Append(" title='").Append(t.ToString()).Append("'")
              .Append(" class='").Append(c.ToString()).Append("'")
              .Append(" size=").Append(r.Right - r.Left).Append("x").Append(r.Bottom - r.Top)
              .Append(" at=").Append(r.Left).Append(",").Append(r.Top)
              .Append("|");
            return true;
        }, IntPtr.Zero);
        return sb.ToString();
    }

    // Handle of the largest visible top-level window of a pid. The client can
    // own helper windows; the game window is the big one.
    public static IntPtr FindLargestByPid(uint targetPid)
    {
        IntPtr found = IntPtr.Zero;
        long bestArea = -1;
        EnumWindows(delegate(IntPtr hwnd, IntPtr lparam) {
            uint pid;
            GetWindowThreadProcessId(hwnd, out pid);
            if (pid != targetPid || !IsWindowVisible(hwnd)) return true;
            RECT r;
            if (!GetWindowRect(hwnd, out r)) return true;
            long area = (long)(r.Right - r.Left) * (r.Bottom - r.Top);
            if (area > bestArea) { bestArea = area; found = hwnd; }
            return true;
        }, IntPtr.Zero);
        return found;
    }

    // Handle of the first visible top-level window owned by a given pid
    // whose title contains 'needle' (empty needle = any window).
    public static IntPtr FindByPid(uint targetPid, string needle)
    {
        IntPtr found = IntPtr.Zero;
        EnumWindows(delegate(IntPtr hwnd, IntPtr lparam) {
            if (found != IntPtr.Zero) return false;
            uint pid;
            GetWindowThreadProcessId(hwnd, out pid);
            if (pid != targetPid || !IsWindowVisible(hwnd)) return true;
            System.Text.StringBuilder t = new System.Text.StringBuilder(256);
            GetWindowTextW(hwnd, t, 256);
            string title = t.ToString();
            if (needle == null || needle.Length == 0 || title.IndexOf(needle, StringComparison.OrdinalIgnoreCase) >= 0) {
                found = hwnd;
                return false;
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }

    // Geometry of one window: "win=WxH at=X,Y".  Used to reject the
    // 0x0 helper windows the port creates before its real window appears.
    public static string Geometry(IntPtr hwnd)
    {
        RECT r;
        if (!GetWindowRect(hwnd, out r)) return "win=0x0 at=0,0";
        return "win=" + (r.Right - r.Left) + "x" + (r.Bottom - r.Top) +
               " at=" + r.Left + "," + r.Top;
    }

    public static void Raise(IntPtr hwnd)
    {
        ShowWindow(hwnd, 5 /*SW_SHOW*/);
        BringWindowToTop(hwnd);
        SetForegroundWindow(hwnd);
    }

    // Saves a bitmap of the window's CLIENT area to `path` and returns metrics:
    //   "size=WxH distinctColors=N nonBlackRatio=P% modalRatio=Q%"
    // `method` is "screen" or "print".
    //
    // modalRatio is the share of sampled pixels that carry the single most
    // common colour. It is the honest "is anything there" signal: a window
    // that never received a frame is one flat colour and scores ~95-100%,
    // while a rendered frame (even a mostly uniform one) has texture.
    public static string Shot(IntPtr hwnd, string path, string method, out string err)
    {
        if (method == "print") return ShotPrint(hwnd, path, out err);
        return CaptureTo(hwnd, path, false, out err);
    }

    // How long a print capture may take before it is given up on.
    public const int PrintCaptureTimeoutMs = 4000;

    // PrintWindow sends WM_PRINT/WM_PRINTCLIENT to the target window and waits
    // for that window to process them.  A guest that has stopped pumping its
    // message loop - which is exactly what a busy-looping client does - never
    // processes them, so PrintWindow never returns and the whole acceptance
    // harness deadlocks inside a capture with no verdict at all.
    //
    // Doing the print capture on a worker thread with a join timeout keeps the
    // harness alive.  The worker owns its own GDI objects, so abandoning it on
    // timeout only leaks those objects in a short-lived test process; the
    // screen capture (BitBlt) is unaffected and still works on a hung window.
    static string ShotPrint(IntPtr hwnd, string path, out string err)
    {
        err = "";
        string result = "";
        string failure = "";
        ManualResetEvent done = new ManualResetEvent(false);
        Thread worker = new Thread(delegate() {
            try {
                string e = "";
                result = CaptureTo(hwnd, path, true, out e);
                failure = e;
            } catch (Exception ex) {
                failure = ex.Message;
            } finally {
                done.Set();
            }
        });
        worker.IsBackground = true;   // never keep the process alive
        worker.Start();
        if (!done.WaitOne(PrintCaptureTimeoutMs)) {
            err = "print capture timed out (" + PrintCaptureTimeoutMs + "ms, window not responding)";
            return "";
        }
        err = failure;
        return result;
    }

    static string CaptureTo(IntPtr hwnd, string path, bool usePrint, out string err)
    {
        err = "";
        RECT wr, cr;
        if (!GetWindowRect(hwnd, out wr)) { err = "GetWindowRect failed"; return ""; }
        if (!GetClientRect(hwnd, out cr)) { err = "GetClientRect failed"; return ""; }
        POINT origin;
        origin.X = 0;
        origin.Y = 0;
        if (!ClientToScreen(hwnd, ref origin)) { err = "ClientToScreen failed"; return ""; }

        int ww = wr.Right - wr.Left, wh = wr.Bottom - wr.Top;
        int cw = cr.Right - cr.Left, ch = cr.Bottom - cr.Top;
        if (ww <= 0 || wh <= 0) { err = "empty window rect " + ww + "x" + wh; return ""; }
        if (cw <= 0 || ch <= 0) { err = "empty client rect " + cw + "x" + ch; return ""; }

        using (Bitmap full = new Bitmap(ww, wh, PixelFormat.Format32bppArgb))
        using (Graphics g = Graphics.FromImage(full)) {
            bool ok;
            if (usePrint) {
                IntPtr hdc = g.GetHdc();
                ok = PrintWindow(hwnd, hdc, 2); // PW_RENDERFULLCONTENT
                if (!ok) ok = PrintWindow(hwnd, hdc, 0);
                g.ReleaseHdc(hdc);
            } else {
                IntPtr screen = GetDC(IntPtr.Zero);
                IntPtr hdc = g.GetHdc();
                ok = BitBlt(hdc, 0, 0, ww, wh, screen, wr.Left, wr.Top, 0x00CC0020 /*SRCCOPY*/);
                g.ReleaseHdc(hdc);
                ReleaseDC(IntPtr.Zero, screen);
            }
            if (!ok) { err = (usePrint ? "print" : "screen") + " capture failed"; return ""; }

            // Crop to the client area. The client origin in window coordinates
            // is the screen origin minus the window origin.
            int cx = origin.X - wr.Left, cy = origin.Y - wr.Top;
            if (cx < 0) cx = 0;
            if (cy < 0) cy = 0;
            if (cx + cw > ww) cw = ww - cx;
            if (cy + ch > wh) ch = wh - cy;
            if (cw <= 0 || ch <= 0) { err = "client rect outside window rect"; return ""; }

            using (Bitmap bmp = new Bitmap(cw, ch, PixelFormat.Format32bppArgb)) {
                using (Graphics cg = Graphics.FromImage(bmp)) {
                    cg.DrawImage(full, new Rectangle(0, 0, cw, ch),
                                 new Rectangle(cx, cy, cw, ch), GraphicsUnit.Pixel);
                }
                bmp.Save(path, ImageFormat.Png);
                return Metrics(bmp);
            }
        }
    }

    [DllImport("user32.dll", SetLastError = true)]
    static extern IntPtr GetDC(IntPtr hwnd);

    [DllImport("user32.dll", SetLastError = true)]
    static extern int ReleaseDC(IntPtr hwnd, IntPtr hdc);

    [DllImport("gdi32.dll", SetLastError = true)]
    static extern bool BitBlt(IntPtr dst, int x, int y, int w, int h, IntPtr src, int sx, int sy, uint rop);

    // Coarse content signal over a downsampled grid.
    static string Metrics(Bitmap bmp)
    {
        int w = bmp.Width, h = bmp.Height;
        Dictionary<int, int> hist = new Dictionary<int, int>();
        long total = 0, nonBlack = 0;
        int stepX = Math.Max(1, w / 64), stepY = Math.Max(1, h / 64);
        for (int y = 0; y < h; y += stepY) {
            for (int x = 0; x < w; x += stepX) {
                Color c = bmp.GetPixel(x, y);
                int key = c.ToArgb();
                int n;
                hist.TryGetValue(key, out n);
                hist[key] = n + 1;
                total++;
                if (c.R > 8 || c.G > 8 || c.B > 8) nonBlack++;
            }
        }
        int modal = 0;
        foreach (KeyValuePair<int, int> kv in hist) {
            if (kv.Value > modal) modal = kv.Value;
        }
        return "size=" + w + "x" + h + " distinctColors=" + hist.Count
             + " nonBlackRatio=" + (total > 0 ? (nonBlack * 100.0 / total).ToString("F1") : "0.0")
             + " modalRatio=" + (total > 0 ? (modal * 100.0 / total).ToString("F1") : "0.0");
    }

    // Fraction of pixels that differ between two PNGs (0..100). Used as the
    // "the window content actually changed" signal.
    public static string Diff(string pathA, string pathB)
    {
        using (Bitmap a = new Bitmap(pathA))
        using (Bitmap b = new Bitmap(pathB)) {
            int w = Math.Min(a.Width, b.Width), h = Math.Min(a.Height, b.Height);
            if (w <= 0 || h <= 0) return "diff=0.0";
            long total = 0, diff = 0;
            int stepX = Math.Max(1, w / 64), stepY = Math.Max(1, h / 64);
            for (int y = 0; y < h; y += stepY) {
                for (int x = 0; x < w; x += stepX) {
                    Color ca = a.GetPixel(x, y), cb = b.GetPixel(x, y);
                    total++;
                    if (Math.Abs(ca.R - cb.R) > 6 || Math.Abs(ca.G - cb.G) > 6 || Math.Abs(ca.B - cb.B) > 6) diff++;
                }
            }
            return "diff=" + (total > 0 ? (diff * 100.0 / total).ToString("F1") : "0.0");
        }
    }

    // Delivers synthetic input to the client window.
    //   mode "post" — Win32 messages only (what GLFW/SDL read from the queue)
    //   mode "send" — real SendInput-equivalent (mouse_event/keybd_event)
    //   mode "both"
    // Returns a short description of what was posted.
    public static string Input(IntPtr hwnd, string mode, int cx, int cy, int[] keys)
    {
        var sb = new System.Text.StringBuilder();
        RECT r;
        GetWindowRect(hwnd, out r);
        // (cx, cy) is a CLIENT-area coordinate.  The physical path has to
        // convert it to a screen coordinate, and the conversion is not
        // "window origin + client point": the window rect includes the
        // caption and the border, so that lands about 31 px below the
        // requested point and clicks the wrong control (measured
        // 2026-12-04: a click meant for the Settings button opened
        // Settings, while the same point meant for Realms hit Settings
        // instead).  ClientToScreen does the conversion properly.
        POINT origin = new POINT();
        origin.X = cx;
        origin.Y = cy;
        ClientToScreen(hwnd, ref origin);
        int wx = origin.X, wy = origin.Y;
        IntPtr lp = (IntPtr)((cy << 16) | (cx & 0xFFFF));

        if (mode == "post" || mode == "both") {
            PostMessage(hwnd, WM_MOUSEMOVE, IntPtr.Zero, lp);
            PostMessage(hwnd, WM_LBUTTONDOWN, (IntPtr)1, lp);
            PostMessage(hwnd, WM_LBUTTONUP, IntPtr.Zero, lp);
            sb.Append("post:mouse(").Append(cx).Append(",").Append(cy).Append(") ");
        }
        if (mode == "send" || mode == "both") {
            POINT saved;
            GetCursorPos(out saved);
            SetCursorPos(wx, wy);
            mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, IntPtr.Zero);
            mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, IntPtr.Zero);
            SetCursorPos(saved.X, saved.Y);
            sb.Append("send:click(").Append(wx).Append(",").Append(wy).Append(") client(").Append(cx).Append(",").Append(cy).Append(") ");
        }
        if (keys != null) {
            foreach (int vk in keys) {
                if (mode == "post" || mode == "both") {
                    PostMessage(hwnd, WM_KEYDOWN, (IntPtr)vk, IntPtr.Zero);
                    PostMessage(hwnd, WM_CHAR, (IntPtr)vk, IntPtr.Zero);
                    PostMessage(hwnd, WM_KEYUP, (IntPtr)vk, IntPtr.Zero);
                }
                if (mode == "send" || mode == "both") {
                    keybd_event((byte)vk, 0, 0, IntPtr.Zero);
                    keybd_event((byte)vk, 0, KEYEVENTF_KEYUP, IntPtr.Zero);
                }
                sb.Append("key(0x").Append(vk.ToString("X")).Append(") ");
            }
        }
        return sb.ToString().Trim();
    }
}
