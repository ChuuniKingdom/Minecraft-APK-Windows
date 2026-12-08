# NIMBUS - histogram of where the hot threads of the client actually spend time.
#
# A single instruction-pointer sample is not enough to tell "spinning in a
# syscall" from "happened to be in a syscall": a thread that is 100% busy
# passes through many different places.  This script therefore samples the
# same threads many times and reports the distribution.
#
# Usage:
#   powershell -NoProfile -ExecutionPolicy Bypass -File rip-histogram.ps1 \
#       [-Top 4] [-Samples 40] [-IntervalMs 100] [-WindowSec 3]

param(
    [int]$Top = 4,
    [int]$Samples = 40,
    [int]$IntervalMs = 100,
    [int]$WindowSec = 3
)

if (-not ("NimbusRipHist" -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class NimbusRipHist {
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern IntPtr OpenThread(uint access, bool inherit, uint tid);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern uint SuspendThread(IntPtr h);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern int ResumeThread(IntPtr h);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern bool GetThreadContext(IntPtr hThread, IntPtr lpContext);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern bool CloseHandle(IntPtr h);

    public static long RipOf(uint tid) {
        IntPtr h = OpenThread(0x0008 | 0x0002, false, tid);
        if (h == IntPtr.Zero) return -1;
        IntPtr ctx = Marshal.AllocHGlobal(1232);
        try {
            for (int i = 0; i < 1232; i++) Marshal.WriteByte(ctx, i, 0);
            Marshal.WriteInt32(ctx, 0x30, unchecked((int)0x00100001));
            SuspendThread(h);
            bool ok = GetThreadContext(h, ctx);
            ResumeThread(h);
            if (!ok) return -1;
            return Marshal.ReadInt64(ctx, 0xF8);
        } finally {
            Marshal.FreeHGlobal(ctx);
            CloseHandle(h);
        }
    }
}
'@
}

$proc = Get-Process | Where-Object { $_.ProcessName -like '*mcpelauncher*' } | Select-Object -First 1
if (-not $proc) { Write-Host "no client process"; exit 1 }
Write-Host ("client pid=" + $proc.Id + " cumulativeCPU=" + [math]::Round($proc.TotalProcessorTime.TotalSeconds,2) + "s")

$mods = @()
try {
    foreach ($m in $proc.Modules) {
        $mods += [pscustomobject]@{
            Name = $m.ModuleName
            Base = [int64]$m.BaseAddress.ToInt64()
            Size = [int64]$m.ModuleMemorySize
        }
    }
} catch {}

# Pick the threads that burn the most CPU over the window.
$t1 = @{}
foreach ($t in $proc.Threads) { $t1[$t.Id] = $t.TotalProcessorTime.TotalSeconds }
Start-Sleep -Seconds $WindowSec
$proc.Refresh()

$hot = @()
foreach ($t in $proc.Threads) {
    $prev = if ($t1.ContainsKey($t.Id)) { $t1[$t.Id] } else { 0 }
    $d = $t.TotalProcessorTime.TotalSeconds - $prev
    if ($d -le 0.05) { continue }
    $hot += [pscustomobject]@{ Tid = $t.Id; CpuDelta = [math]::Round($d, 2) }
}
$hot = $hot | Sort-Object CpuDelta -Descending | Select-Object -First $Top
if (-not $hot) { Write-Host "no hot thread in the window"; exit 2 }
Write-Host ("hot threads: " + (($hot | ForEach-Object { "$($_.Tid)(+$($_.CpuDelta)s)" }) -join " "))

$hist = @{}
foreach ($h in $hot) {
    $hist[$h.Tid] = @{}
}

for ($i = 0; $i -lt $Samples; $i++) {
    foreach ($h in $hot) {
        $rip = [NimbusRipHist]::RipOf([uint32]$h.Tid)
        if ($rip -le 0) { continue }
        $mod = "unmapped"
        $off = 0
        foreach ($m in $mods) {
            if ($rip -ge $m.Base -and $rip -lt ($m.Base + $m.Size)) {
                $mod = $m.Name
                $off = $rip - $m.Base
                break
            }
        }
        $key = "$mod+0x{0:x}" -f $off
        if (-not $hist[$h.Tid].ContainsKey($key)) { $hist[$h.Tid][$key] = 0 }
        $hist[$h.Tid][$key]++
    }
    Start-Sleep -Milliseconds $IntervalMs
}

foreach ($h in $hot) {
    Write-Host ""
    Write-Host "=== tid=$($h.Tid) cpu+$($h.CpuDelta)s over $WindowSec ==="
    $hist[$h.Tid].GetEnumerator() |
        Sort-Object Value -Descending |
        ForEach-Object { Write-Host ("  {0,4}x  {1}" -f $_.Value, $_.Key) }
}
