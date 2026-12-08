# NIMBUS - dump the raw instruction pointers of one thread, with the raw
# values, so that guest (non-PE) addresses can be resolved by hand.
param(
    [int]$Tid,
    [int]$Samples = 20,
    [int]$IntervalMs = 100
)

if (-not ("NimbusRipDump" -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class NimbusRipDump {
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
Write-Host ("client pid=" + $proc.Id)

$seen = @{}
for ($i = 0; $i -lt $Samples; $i++) {
    $rip = [NimbusRipDump]::RipOf([uint32]$Tid)
    if ($rip -gt 0) {
        $k = "0x{0:x}" -f $rip
        if (-not $seen.ContainsKey($k)) { $seen[$k] = 0 }
        $seen[$k]++
    }
    Start-Sleep -Milliseconds $IntervalMs
}
$seen.GetEnumerator() | Sort-Object Value -Descending | ForEach-Object {
    Write-Host ("{0,4}x  0x{1}" -f $_.Value, $_.Key)
}
