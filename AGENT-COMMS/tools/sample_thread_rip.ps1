# NIMBUS - print the instruction pointer of the hottest threads of a process.
#
# Usage: powershell -File thread-rip.ps1 [-Pid <pid>] [-Top 8] [-WindowSec 3]
# Without -Pid the first running mcpelauncher-client is used.

param(
    [int]$Pid0 = 0,
    [int]$Top = 8,
    [int]$WindowSec = 3
)

if (-not ("NimbusThreadRip" -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class NimbusThreadRip {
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

$proc = $null
if ($Pid0 -gt 0) {
    $proc = Get-Process -Id $Pid0 -ErrorAction SilentlyContinue
} else {
    $proc = Get-Process | Where-Object { $_.ProcessName -like '*mcpelauncher*' } | Select-Object -First 1
}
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

$t1 = @{}
foreach ($t in $proc.Threads) { $t1[$t.Id] = $t.TotalProcessorTime.TotalSeconds }
Start-Sleep -Seconds $WindowSec
$proc.Refresh()

$rows = @()
foreach ($t in $proc.Threads) {
    $prev = if ($t1.ContainsKey($t.Id)) { $t1[$t.Id] } else { 0 }
    $d = $t.TotalProcessorTime.TotalSeconds - $prev
    if ($d -le 0.05) { continue }
    $rip = [NimbusThreadRip]::RipOf([uint32]$t.Id)
    $mod = "unmapped"
    $off = 0
    foreach ($m in $mods) {
        if ($rip -ge $m.Base -and $rip -lt ($m.Base + $m.Size)) {
            $mod = $m.Name
            $off = $rip - $m.Base
            break
        }
    }
    $rows += [pscustomobject]@{
        Tid = $t.Id
        CpuDelta = [math]::Round($d, 2)
        State = "$($t.ThreadState)"
        Rip = ("0x{0:x}" -f $rip)
        Module = $mod
        Offset = ("0x{0:x}" -f $off)
    }
}
$rows | Sort-Object CpuDelta -Descending | Select-Object -First $Top | Format-Table -AutoSize | Out-String -Width 200 | Write-Host
