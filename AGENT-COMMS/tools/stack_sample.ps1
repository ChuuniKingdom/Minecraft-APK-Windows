# NIMBUS - dump the raw stack of a running thread.
#
# For the "39% stall" the interesting question is *who* calls VirtualQuery in
# a tight loop.  The instruction pointer alone cannot answer it (the thread is
# inside ntdll), so this reads RSP and walks the stack words: the return
# addresses in the client's own image can then be resolved to functions.
#
# Usage:
#   powershell -NoProfile -ExecutionPolicy Bypass -File stack-sample.ps1 -ClientPid 1234
#   powershell -NoProfile -ExecutionPolicy Bypass -File stack-sample.ps1 -Tid 1234 [-Words 24]

param(
    [int]$Tid,
    [int]$Words = 24,
    [int]$ClientPid = 0,
    [int]$WindowSec = 3,
    [int]$Top = 3
)

if (-not ("NimbusStack" -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class NimbusStack {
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
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern bool ReadProcessMemory(IntPtr hProc, IntPtr addr, byte[] buf, int size, out IntPtr read);

    public static long[] RipRsp(uint tid) {
        IntPtr h = OpenThread(0x0008 | 0x0002 | 0x0010, false, tid);
        if (h == IntPtr.Zero) return null;
        IntPtr ctx = Marshal.AllocHGlobal(1232);
        try {
            for (int i = 0; i < 1232; i++) Marshal.WriteByte(ctx, i, 0);
            Marshal.WriteInt32(ctx, 0x30, unchecked((int)0x00100001));
            SuspendThread(h);
            bool ok = GetThreadContext(h, ctx);
            long rip = Marshal.ReadInt64(ctx, 0xF8);
            long rsp = Marshal.ReadInt64(ctx, 0x98);
            ResumeThread(h);
            if (!ok) return null;
            return new long[] { rip, rsp };
        } finally {
            Marshal.FreeHGlobal(ctx);
            CloseHandle(h);
        }
    }

    public static long[] ReadWords(IntPtr hProc, long rsp, int count) {
        byte[] buf = new byte[count * 8];
        IntPtr got;
        if (!ReadProcessMemory(hProc, new IntPtr(rsp), buf, buf.Length, out got)) return null;
        long[] outv = new long[count];
        for (int i = 0; i < count; i++) outv[i] = BitConverter.ToInt64(buf, i * 8);
        return outv;
    }
}
'@
}

$proc = if ($ClientPid -gt 0) { Get-Process -Id $ClientPid -ErrorAction SilentlyContinue }
        else { Get-Process | Where-Object { $_.ProcessName -like '*mcpelauncher*' } | Select-Object -First 1 }
if (-not $proc) { Write-Host "no client process"; exit 1 }
Write-Host ("client pid=" + $proc.Id + " cumulativeCPU=" + [math]::Round($proc.TotalProcessorTime.TotalSeconds,2) + "s")

$hProc = [NimbusStack]::OpenProcess((0x0010 -bor 0x0400), $false, $proc.Id)
if ($hProc -eq [IntPtr]::Zero) { Write-Host "OpenProcess failed"; exit 2 }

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

function Resolve-Addr([long]$a) {
    foreach ($m in $mods) {
        if ($a -ge $m.Base -and $a -lt ($m.Base + $m.Size)) {
            return ("{0}+0x{1:x}" -f $m.Name, ($a - $m.Base))
        }
    }
    return $null
}

# Which threads to look at: either an explicit tid, or the hottest ones.
$tids = @()
if ($Tid -gt 0) {
    $tids = @($Tid)
} else {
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
    $tids = @($hot | ForEach-Object { $_.Tid })
}

foreach ($tid in $tids) {
    for ($t = 0; $t -lt 2; $t++) {
        $rr = [NimbusStack]::RipRsp([uint32]$tid)
        if (-not $rr) { Write-Host "cannot read context of tid $tid"; break }
        $rip = $rr[0]
        $rsp = $rr[1]
        Write-Host ""
        Write-Host ("--- tid={0} rip=0x{1:x} rsp=0x{2:x}  ({3}) ---" -f $tid, $rip, $rsp, (Resolve-Addr $rip))
        $stackWords = [NimbusStack]::ReadWords($hProc, $rsp, $Words)
        if (-not $stackWords) { Write-Host "  ReadProcessMemory failed"; continue }
        for ($i = 0; $i -lt $stackWords.Length; $i++) {
            $a = $stackWords[$i]
            $r = Resolve-Addr $a
            if ($r) { Write-Host ("  [{0,2}] 0x{1:x}  {2}" -f $i, $a, $r) }
            else    { Write-Host ("  [{0,2}] 0x{1:x}" -f $i, $a) }
        }
    }
}
