# ARGUS - per-thread CPU census of a *stalled* Minecraft client.
#
# NIMBUS's census (emulator-dev/nimbus-workspace/dump-all-stacks.ps1) already
# takes a CPU delta per thread and dumps the stack words, but it resolves only
# Windows modules: the guest's own libraries are not Windows modules, so a
# guest return address on the stack cannot be named.  NIMBUS's own report says
# so ("guest frames were not resolvable without the linker base map"), which
# leaves the question open: are the 100% CPU threads guest threads at all, or
# are they host-only Winsock threads?
#
# This wrapper does three things the raw tool does not:
#   1. it starts *my* client binary (so a concurrent run by another agent on
#      another binary is never mistaken for mine),
#   2. it identifies the process by exe path, not by process name,
#   3. it writes the stderr next to the census, because the linker's
#      "mcpelauncher_linker_notifylldb <path> <base>" lines - the guest base
#      map - live in the stderr and are what makes the guest frames
#      resolvable afterwards.
#
# The stack words are printed raw as well as module-resolved, so the guest
# addresses can be resolved offline with AGENT-COMMS/tools/resolve_guest_addr.py.
#
# Usage:
#   powershell -NoProfile -ExecutionPolicy Bypass -File argus_stall_census.ps1 `
#       -Exe <client.exe> -WorkDir <game dir> -DataDir <data dir> `
#       -OutDir <dir> [-SampleAtSec 12] [-WindowSec 8] [-Words 32] [-MinCpu 0.05]
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$WorkDir,
    [Parameter(Mandatory = $true)][string]$DataDir,
    [Parameter(Mandatory = $true)][string]$OutDir,
    [int]$SampleAtSec = 12,
    [int]$WindowSec = 8,
    [int]$Words = 32,
    [double]$MinCpu = 0.05,
    [int]$TimeoutSec = 120,
    # The net probe calls PeekNamedPipe once per descriptor per select() call,
    # and the guest makes ~12 000 select() calls per second, so the probe
    # itself is an AFD ioctl storm.  The control arm therefore runs the very
    # same binary with the probe *off*: if the hot threads are still hot, the
    # CPU is the guest's; if they cool down, the census was measuring the
    # probe.
    [string]$NetTrace = "1"
)

$ErrorActionPreference = 'Continue'
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
if (-not $scriptDir) { $scriptDir = (Get-Location).Path }
$repoRoot = (Resolve-Path (Join-Path $scriptDir "..\..")).Path
if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Force -Path $OutDir | Out-Null }
$Exe = (Resolve-Path $Exe).Path
$WorkDir = (Resolve-Path $WorkDir).Path
$stackTool = Join-Path $repoRoot "emulator-dev\nimbus-workspace\dump-all-stacks.ps1"

$out = Join-Path $OutDir "client.out.txt"
$err = Join-Path $OutDir "client.err.txt"
foreach ($f in @($out, $err)) { if (Test-Path $f) { Remove-Item $f -Force -Confirm:$false } }

# The same knobs the acceptance harness sets, plus the net trace that names
# the guest's select() calls and the thread that makes them.
$env:MCPELAUNCHER_NET_TRACE = $NetTrace
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_CRASH_MAX = "100000"
# The client links against libcurl / SDL3 / libcrypto from the MSYS2 clang64
# tree; without this PATH the process dies at load time with
# 0xC0000135 (STATUS_DLL_NOT_FOUND) and there is nothing to measure.
$clientDir = Split-Path -Parent $Exe
$buildDir = Split-Path -Parent $clientDir
$env:PATH = "C:\msys64\clang64\bin;$clientDir;$buildDir;" + $env:PATH

$p = Start-Process -FilePath $Exe `
    -ArgumentList @("--data-dir", "`"$DataDir`"") `
    -WorkingDirectory $WorkDir `
    -RedirectStandardOutput $out `
    -RedirectStandardError $err `
    -PassThru
$null = $p.Handle
Write-Host ("ARGUS-CENSUS client started pid=" + $p.Id + " exe=" + $Exe)

# Wait for the stall to develop (the bar freezes well before this) and for the
# guest to start drawing, then take the census.
Start-Sleep -Seconds $SampleAtSec
if ($p.HasExited) {
    Write-Host ("ARGUS-CENSUS client already exited code=" + $p.ExitCode)
} else {
    $census = Join-Path $OutDir "census-stacks.txt"
    & powershell -NoProfile -ExecutionPolicy Bypass -File $stackTool `
        -ClientPid $p.Id -WindowSec $WindowSec -Words $Words -MinCpu $MinCpu `
        > $census 2>&1
    Get-Content $census | ForEach-Object { Write-Host $_ }

    # Who *created* the hot threads?  The stack words say what they are doing
    # now; the thread's start address says which component owns them.  A start
    # address inside mcpelauncher-client.exe or libwinpthread means the port
    # created the thread (a guest thread); 0x3ffffffc means Windows does not
    # report it, i.e. the thread is an OS-internal one.
    if (-not ("ArgusStartAddr" -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class ArgusStartAddr {
    [DllImport("ntdll.dll")]
    public static extern int NtQueryInformationThread(IntPtr h, int cls, IntPtr info, int len, out int ret);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern IntPtr OpenThread(uint access, bool inherit, uint tid);

    public static long StartAddress(uint tid) {
        IntPtr h = OpenThread(0x0008 | 0x0040, false, tid);
        if (h == IntPtr.Zero) return -1;
        IntPtr buf = Marshal.AllocHGlobal(8);
        try {
            int ret;
            int st = NtQueryInformationThread(h, 9 /* ThreadQuerySetWin32StartAddress */, buf, 8, out ret);
            if (st != 0) return -1;
            return Marshal.ReadInt64(buf);
        } finally {
            Marshal.FreeHGlobal(buf);
        }
    }
}
'@
    }
    $proc2 = Get-Process -Id $p.Id -ErrorAction SilentlyContinue
    if ($proc2) {
        # Which sockets does this process own, and which non-system modules are
        # loaded?  A hot thread that calls send() without any port frame comes
        # from a host library, and the endpoint list says what it is talking to.
        Write-Host "=== process sockets (netstat) ==="
        try {
            (netstat -ano -p TCP,UDP) | Select-String -Pattern ("\s" + $p.Id + "\s*$") | ForEach-Object { Write-Host ("    " + $_.ToString().Trim()) }
        } catch { Write-Host "    netstat failed: $($_.Exception.Message)" }
        Write-Host "=== non-system modules ==="
        try {
            foreach ($m in $proc2.Modules) {
                if ($m.FileName -notlike "C:\Windows\*") { Write-Host ("    " + $m.ModuleName + "  " + $m.FileName) }
            }
        } catch {}
        $mods2 = @()
        try {
            foreach ($m in $proc2.Modules) {
                $mods2 += [pscustomobject]@{ Name = $m.ModuleName; Base = [int64]$m.BaseAddress.ToInt64(); Size = [int64]$m.ModuleMemorySize }
            }
        } catch {}
        $cpu1 = @{}
        foreach ($t in $proc2.Threads) { $cpu1[$t.Id] = $t.TotalProcessorTime.TotalSeconds }
        Start-Sleep -Seconds 5
        $proc2.Refresh()
        $rows2 = @()
        foreach ($t in $proc2.Threads) {
            $prev = if ($cpu1.ContainsKey($t.Id)) { $cpu1[$t.Id] } else { 0 }
            $rows2 += [pscustomobject]@{ Tid = $t.Id; Cpu = $t.TotalProcessorTime.TotalSeconds - $prev }
        }
        $rows2 = $rows2 | Sort-Object Cpu -Descending | Select-Object -First 6
        Write-Host "=== start addresses of the hottest threads ==="
        foreach ($r in $rows2) {
            $sa = [ArgusStartAddr]::StartAddress([uint32]$r.Tid)
            $owner = "?"
            foreach ($m in $mods2) {
                if ($sa -ge $m.Base -and $sa -lt ($m.Base + $m.Size)) { $owner = ("{0}+0x{1:x}" -f $m.Name, ($sa - $m.Base)); break }
            }
            if ($owner -eq "?" -and $sa -eq 0x3ffffffc) { $owner = "UNKNOWN(0x3ffffffc) => OS-internal thread" }
            Write-Host ("    tid={0} cpu=+{1:N2}s start=0x{2:x} owner={3}" -f $r.Tid, $r.Cpu, $sa, $owner)
        }
    }
}

if (-not $p.HasExited) {
    # Give the guest a few more seconds so the select() counters keep filling
    # while the census runs, then stop it.
    Start-Sleep -Seconds 5
    Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
    Write-Host "ARGUS-CENSUS client stopped"
} else {
    Write-Host ("ARGUS-CENSUS client exited on its own code=" + $p.ExitCode)
}
Write-Host ("ARGUS-CENSUS stderr: " + $err)
Write-Host ("ARGUS-CENSUS census:  " + (Join-Path $OutDir "census-stacks.txt"))
