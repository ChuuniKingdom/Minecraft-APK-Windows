# NIMBUS diagnostic: find where the client spins when the guest stops rendering.
#
# The guest renders for ~19 s and then the client process burns 100% CPU while
# no guest draw/present happens any more.  This script starts the client the
# same way acceptance-run.ps1 does, waits, and then samples every thread:
# its CPU time and its instruction pointer (Rip).  The Rip is mapped back to a
# module + offset so llvm-nm / llvm-addr2line can name the function.
#
# Usage:
#   powershell -NoProfile -ExecutionPolicy Bypass -File thread-sample.ps1 \
#       -Exe <client.exe> [-WaitSec 30] [-Samples 1]
param(
    [string]$Exe = "",
    [int]$WaitSec = 30,
    [int]$Samples = 1,
    [int]$SampleGapSec = 2
)

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = (Resolve-Path (Join-Path $here "..\..")).Path
if (-not $Exe) {
    $Exe = Join-Path $repoRoot "emulator-dev\build-stage5-nimbus\client\mcpelauncher-client.exe"
}
$workDir = Join-Path $repoRoot "emulator-dev\android-root\game"
$dataDir = "../data"

if (-not ("NimbusThreadSample" -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class NimbusThreadSample {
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

    // Returns the thread's Rip, or -1 if it could not be sampled.
    public static long RipOf(uint tid) {
        IntPtr h = OpenThread(0x0008 | 0x0002, false, tid);
        if (h == IntPtr.Zero) return -1;
        IntPtr ctx = Marshal.AllocHGlobal(1232);
        try {
            for (int i = 0; i < 1232; i++) Marshal.WriteByte(ctx, i, 0);
            // CONTEXT_CONTROL | CONTEXT_i386 for the x64 CONTEXT structure.
            Marshal.WriteInt32(ctx, 0x30, unchecked((int)0x00100001));
            SuspendThread(h);
            bool ok = GetThreadContext(h, ctx);
            ResumeThread(h);
            if (!ok) return -1;
            return Marshal.ReadInt64(ctx, 0xF8); // Rip
        } finally {
            Marshal.FreeHGlobal(ctx);
            CloseHandle(h);
        }
    }
}
'@
}

$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH
# Same knobs the acceptance harness sets, so the run matches the graded one.
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_CRASH_MAX = "100000"
$out = Join-Path $here "threadsamp.out.txt"
$errFile = Join-Path $here "threadsamp.err.txt"
foreach ($f in @($out, $errFile)) { if (Test-Path $f) { Remove-Item $f -Force } }

$p = Start-Process -FilePath $Exe `
    -ArgumentList @("--data-dir", "`"$dataDir`"") `
    -WorkingDirectory $workDir `
    -RedirectStandardOutput $out `
    -RedirectStandardError $errFile `
    -PassThru
$null = $p.Handle
Write-Host "client started pid=$($p.Id); sampling after ${WaitSec}s"

Start-Sleep -Seconds $WaitSec

for ($s = 0; $s -lt $Samples; $s++) {
    $proc = Get-Process -Id $p.Id -ErrorAction SilentlyContinue
    if (-not $proc) { Write-Host "client is gone"; break }

    $mods = @()
    try {
        foreach ($m in $proc.Modules) {
            $mods += [pscustomobject]@{
                Name = $m.ModuleName
                Base = [int64]$m.BaseAddress.ToInt64()
                Size = [int64]$m.ModuleMemorySize
                Path = $m.FileName
            }
        }
    } catch { Write-Host "module list failed: $($_.Exception.Message)" }

    $rows = @()
    foreach ($t in $proc.Threads) {
        $cpu = 0.0
        try { $cpu = [math]::Round($t.TotalProcessorTime.TotalSeconds, 2) } catch {}
        $rip = [NimbusThreadSample]::RipOf([uint32]$t.Id)
        $mod = "?"
        $off = 0
        if ($rip -gt 0) {
            foreach ($m in $mods) {
                if ($rip -ge $m.Base -and $rip -lt ($m.Base + $m.Size)) {
                    $mod = $m.Name
                    $off = $rip - $m.Base
                    break
                }
            }
            if ($mod -eq "?") { $mod = "unmapped" }
        }
        $rows += [pscustomobject]@{
            Tid = $t.Id
            CpuSec = $cpu
            State = "$($t.ThreadState)"
            Rip = ("0x{0:x}" -f $rip)
            Module = $mod
            Offset = ("0x{0:x}" -f $off)
        }
    }

    Write-Host ""
    Write-Host "=== sample $s (process CPU total = $([math]::Round($proc.TotalProcessorTime.TotalSeconds,1))s) ==="
    $rows | Sort-Object -Property CpuSec -Descending | Format-Table -AutoSize | Out-String -Width 200 | Write-Host

    if ($s -lt ($Samples - 1)) { Start-Sleep -Seconds $SampleGapSec }
}

Write-Host ""
Write-Host "client still running: $(-not $p.HasExited)"
if ($p.HasExited) { Write-Host "exit code: $($p.ExitCode)" }
Write-Host "stdout tail:"
Get-Content $out -Tail 8 -ErrorAction SilentlyContinue | ForEach-Object { Write-Host "  $_" }

Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
