#!/usr/bin/env python3
"""ARGENT: sample the instruction pointer of every thread of a running client.

The guest runs as native x86-64 code inside the host process, so the host
thread context's RIP *is* the guest instruction pointer.  Sampling it tells
us where the guest is spinning, which is what the 39%-loading-stall blocker
needs and what the exception-only crash trace cannot provide.

The guest's ELF images are mapped by the port's own linker, so they are not
Windows modules and do not show up in the module list.  The port prints one
line per mapped guest library ("mcpelauncher_linker_notifylldb <path> 0x<base>"),
so the base map is taken from the run's stderr log.

Host RIPs land inside ntdll syscall stubs (the stub is only 0x14 bytes long:
mov r10,rcx / mov eax,<id> / syscall).  Resolving the stub against ntdll's
export table tells us *which* Windows syscall the guest is making, and the
argument registers tell us what it asked for.

Usage:
    python -I AGENT-COMMS/tools/sample_guest_rip.py --pid 1234 --err <run.err.txt> \
            --seconds 10 --interval-ms 20
    python -I AGENT-COMMS/tools/sample_guest_rip.py --exe mcpelauncher-client.exe \
            --err <run.err.txt> --seconds 10
    python -I AGENT-COMMS/tools/sample_guest_rip.py --pid 1234 --err <run.err.txt> \
            --ntdll-exports ntdll_exports.txt --seconds 10
"""

import argparse
import bisect
import collections
import ctypes
import ctypes.wintypes as wt
import os
import re
import sys
import time

sys.stdout.reconfigure(encoding="utf-8")

kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

TH32CS_SNAPTHREAD = 0x00000004
TH32CS_SNAPMODULE = 0x00000008
TH32CS_SNAPMODULE32 = 0x00000010
INVALID_HANDLE_VALUE = ctypes.c_void_p(-1).value

THREAD_SUSPEND_RESUME = 0x0002
THREAD_GET_CONTEXT = 0x0008
THREAD_QUERY_INFORMATION = 0x0040

# CONTEXT_CONTROL alone (0x100001) returns ONLY Rip/Rsp on this x64 Windows:
# every other general register comes back as zero.  CONTEXT_ALL does fill them,
# so ask for the full context and pay the (small) copy cost.
CONTEXT_ALL = 0x0010003F

# Offsets of the registers inside the x64 CONTEXT structure.
OFF = {"rax": 0x78, "rcx": 0x80, "rdx": 0x88, "rbx": 0x90,
       "rsp": 0x98, "rbp": 0xA0, "rsi": 0xA8, "rdi": 0xB0,
       "r8": 0xB8, "r9": 0xC0, "r10": 0xC8, "r11": 0xD0,
       "r12": 0xD8, "r13": 0xE0, "r14": 0xE8, "r15": 0xF0, "rip": 0xF8}


class MODULEENTRY32W(ctypes.Structure):
    _fields_ = [
        ("dwSize", wt.DWORD),
        ("th32ModuleID", wt.DWORD),
        ("th32ProcessID", wt.DWORD),
        ("GlblcntUsage", wt.DWORD),
        ("ProccntUsage", wt.DWORD),
        ("modBaseAddr", ctypes.POINTER(ctypes.c_byte)),
        ("modBaseSize", wt.DWORD),
        ("hModule", wt.HMODULE),
        ("szModule", wt.WCHAR * 256),
        ("szExePath", wt.WCHAR * 260),
    ]


class THREADENTRY32(ctypes.Structure):
    _fields_ = [
        ("dwSize", wt.DWORD),
        ("cntUsage", wt.DWORD),
        ("th32ThreadID", wt.DWORD),
        ("th32OwnerProcessID", wt.DWORD),
        ("tpBasePri", wt.LONG),
        ("tpDeltaPri", wt.LONG),
        ("dwFlags", wt.DWORD),
    ]


kernel32.CreateToolhelp32Snapshot.restype = wt.HANDLE
kernel32.Module32FirstW.restype = wt.BOOL
kernel32.Module32NextW.restype = wt.BOOL
kernel32.Thread32First.restype = wt.BOOL
kernel32.Thread32Next.restype = wt.BOOL
kernel32.OpenThread.restype = wt.HANDLE
kernel32.OpenProcess.restype = wt.HANDLE
kernel32.GetThreadContext.restype = wt.BOOL
kernel32.GetThreadTimes.restype = wt.BOOL
kernel32.ReadProcessMemory.restype = wt.BOOL


def snapshot_modules(pid):
    """PE modules of the process (host exe + host DLLs)."""
    out = []
    h = kernel32.CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid)
    if h == INVALID_HANDLE_VALUE:
        return out
    try:
        entry = MODULEENTRY32W()
        entry.dwSize = ctypes.sizeof(MODULEENTRY32W)
        if kernel32.Module32FirstW(h, ctypes.byref(entry)):
            while True:
                base = ctypes.cast(entry.modBaseAddr, ctypes.c_void_p).value or 0
                out.append((base, entry.modBaseSize, entry.szModule))
                if not kernel32.Module32NextW(h, ctypes.byref(entry)):
                    break
    finally:
        kernel32.CloseHandle(h)
    return out


def snapshot_threads(pid):
    out = []
    h = kernel32.CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)
    if h == INVALID_HANDLE_VALUE:
        return out
    try:
        entry = THREADENTRY32()
        entry.dwSize = ctypes.sizeof(entry)
        if kernel32.Thread32First(h, ctypes.byref(entry)):
            while True:
                if entry.th32OwnerProcessID == pid:
                    out.append(entry.th32ThreadID)
                if not kernel32.Thread32Next(h, ctypes.byref(entry)):
                    break
    finally:
        kernel32.CloseHandle(h)
    return out


def thread_cpu_times(tid):
    """(user, kernel) FILETIME-ish 100 ns units."""
    h = kernel32.OpenThread(THREAD_QUERY_INFORMATION, False, tid)
    if not h:
        return None
    creation, exit_, kernel, user = wt.FILETIME(), wt.FILETIME(), wt.FILETIME(), wt.FILETIME()
    ok = kernel32.GetThreadTimes(h, ctypes.byref(creation), ctypes.byref(exit_),
                                 ctypes.byref(kernel), ctypes.byref(user))
    kernel32.CloseHandle(h)
    if not ok:
        return None
    return (kernel.dwHighDateTime << 32 | kernel.dwLowDateTime,
            user.dwHighDateTime << 32 | user.dwLowDateTime)


def sample_thread_regs(tid):
    """Return the thread's registers (rip, rsp, rcx, rdx, r8, r9, rax), or None."""
    h = kernel32.OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION,
                             False, tid)
    if not h:
        return None
    ctx = ctypes.create_string_buffer(0x1000)
    flags = wt.DWORD(CONTEXT_ALL)
    ctypes.memmove(ctypes.byref(ctx, 0x30), ctypes.byref(flags), 4)
    out = {}
    try:
        if kernel32.SuspendThread(h) == 0xFFFFFFFF:
            return None
        try:
            if not kernel32.GetThreadContext(h, ctypes.byref(ctx)):
                return None
            for k, off in OFF.items():
                out[k] = ctypes.c_uint64.from_buffer(ctx, off).value
        finally:
            kernel32.ResumeThread(h)
    finally:
        kernel32.CloseHandle(h)
    return out


def read_memory(pid, address, size):
    """Read the target process' memory (needs a real process handle)."""
    PROCESS_VM_READ = 0x0010
    PROCESS_QUERY_INFORMATION = 0x0400
    h = kernel32.OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, False, pid)
    if not h:
        return None
    buf = ctypes.create_string_buffer(size)
    got = ctypes.c_size_t(0)
    try:
        ok = kernel32.ReadProcessMemory(h, ctypes.c_void_p(address), buf, size,
                                        ctypes.byref(got))
    finally:
        kernel32.CloseHandle(h)
    if not ok:
        return None
    return buf.raw[: got.value]


def stack_candidates(pid, rsp, words=64):
    """Qwords on the guest stack that look like code addresses (return addresses)."""
    raw = read_memory(pid, rsp, words * 8)
    if not raw:
        return []
    out = []
    for i in range(0, len(raw) - 7, 8):
        v = int.from_bytes(raw[i:i + 8], "little")
        out.append((i // 8, v))
    return out


def load_nm(path):
    """[(va, name)] of a binary's symbols, from `llvm-nm --defined-only` output."""
    rows = []
    if not path or not os.path.exists(path):
        return rows
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            parts = line.split()
            if len(parts) == 3 and re.fullmatch(r"[0-9a-fA-F]+", parts[0]):
                rows.append((int(parts[0], 16), parts[2]))
    rows.sort()
    return rows


def pe_image_base(path):
    """ImageBase of a PE file (the address llvm-nm prints against)."""
    try:
        with open(path, "rb") as f:
            f.seek(0x3C)
            pe_off = int.from_bytes(f.read(4), "little")
            f.seek(pe_off + 4 + 20)          # skip signature + COFF header
            magic = int.from_bytes(f.read(2), "little")
            f.seek(pe_off + 4 + 20 + 32 if magic == 0x20B else pe_off + 4 + 20 + 28)
            return int.from_bytes(f.read(8 if magic == 0x20B else 4), "little")
    except (OSError, ValueError):
        return 0


NOTIFY_RE = re.compile(r"mcpelauncher_linker_notifylldb\s+(.*?)\s+(0x[0-9a-fA-F]+)\s*$")
EXPORT_RE = re.compile(r"^\s*\d+\s+0x([0-9a-fA-F]+)\s+(\S+)\s*$")


def guest_base_map(err_path):
    """{base: path} of the guest images the port mapped, from the run's stderr."""
    bases = {}
    if not err_path or not os.path.exists(err_path):
        return bases
    with open(err_path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = NOTIFY_RE.search(line.rstrip("\n"))
            if m:
                bases[int(m.group(2), 16)] = m.group(1)
    return bases


def load_exports(path):
    """[(rva, name)] of a PE export table, from `llvm-objdump -p` output."""
    rows = []
    if not path or not os.path.exists(path):
        return rows
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = EXPORT_RE.match(line.rstrip("\n"))
            if m:
                rows.append((int(m.group(1), 16), m.group(2)))
    rows.sort()
    return rows


def find_pid(exe_name):
    # use a snapshot over all processes
    h = kernel32.CreateToolhelp32Snapshot(0x00000002, 0)  # TH32CS_SNAPPROCESS
    if h == INVALID_HANDLE_VALUE:
        return []
    pids = []
    try:
        class PROCESSENTRY32W(ctypes.Structure):
            _fields_ = [("dwSize", wt.DWORD), ("cntUsage", wt.DWORD),
                        ("th32ProcessID", wt.DWORD), ("th32DefaultHeapID", ctypes.c_void_p),
                        ("th32ModuleID", wt.DWORD), ("cntThreads", wt.DWORD),
                        ("th32ParentProcessID", wt.DWORD), ("pcPriClassBase", ctypes.c_long),
                        ("dwFlags", wt.DWORD), ("szExeFile", wt.WCHAR * 260)]
        entry = PROCESSENTRY32W()
        entry.dwSize = ctypes.sizeof(entry)
        if kernel32.Process32FirstW(h, ctypes.byref(entry)):
            while True:
                if exe_name.lower() in entry.szExeFile.lower():
                    pids.append(entry.th32ProcessID)
                if not kernel32.Process32NextW(h, ctypes.byref(entry)):
                    break
    finally:
        kernel32.CloseHandle(h)
    return pids


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pid", type=int, default=0)
    ap.add_argument("--exe", default="")
    ap.add_argument("--err", default="")
    ap.add_argument("--seconds", type=float, default=10.0)
    ap.add_argument("--interval-ms", type=int, default=20)
    ap.add_argument("--top", type=int, default=25)
    ap.add_argument("--per-thread-top", type=int, default=4)
    ap.add_argument("--stack-tid", type=int, default=0,
                    help="dump candidate return addresses from this thread's stack")
    ap.add_argument("--stack-words", type=int, default=96)
    ap.add_argument("--ntdll-exports", default="",
                    help="llvm-objdump -p output of ntdll.dll, to name the syscall stubs")
    ap.add_argument("--nm", default="",
                    help="llvm-nm --defined-only output of the client exe, to name its symbols")
    ap.add_argument("--capture-stacks", action="store_true",
                    help="snapshot the stack of a thread the first time it is seen inside "
                         "a host syscall stub, so the caller of the syscall is visible")
    ap.add_argument("--min-cpu", type=float, default=1.0,
                    help="only report threads that burned at least this many CPU seconds")
    args = ap.parse_args()

    pids = [args.pid] if args.pid else find_pid(args.exe)
    if not pids:
        print("no process found (--pid or --exe)")
        return 3
    pid = pids[0]
    if len(pids) > 1:
        print("candidates:", pids)

    guest_bases = guest_base_map(args.err)
    modules = snapshot_modules(pid)
    exports = load_exports(args.ntdll_exports)
    export_rvas = [r for r, _ in exports]
    nm = load_nm(args.nm)
    nm_vas = [v for v, _ in nm]
    nm_base = pe_image_base(args.nm) if args.nm else 0
    print("pid=%d  host modules=%d  guest images=%d  ntdll exports=%d  symbols=%d"
          % (pid, len(modules), len(guest_bases), len(exports), len(nm)))

    # Each guest image owns [base, base + size) where size is the ELF's own
    # file size.  Do NOT use the next image's base as the end: the images are
    # sparse in the guest address space, so an address in the gap between two
    # of them would be attributed to the lower one with an offset of hundreds
    # of megabytes (e.g. "libmaesdk.so+0x12466a10" for a 7 MB library), which
    # is a data pointer in the guest heap, not a code frame.  Clipping at the
    # file size may cut off a BSS tail, which is the safe direction to err in.
    ordered = sorted(guest_bases.items())
    guest_ranges = []
    for base, path in ordered:
        try:
            size = os.path.getsize(path)
        except OSError:
            size = 0
        if size:
            guest_ranges.append((base, base + size, path))

    samples = collections.Counter()          # rip -> count
    per_thread = collections.defaultdict(collections.Counter)
    regs = collections.defaultdict(collections.Counter)   # (tid, rip) -> reg tuple
    last_rsp = {}
    stacks = {}            # (tid, stub name) -> (rsp, [qwords])
    deadline = time.time() + args.seconds
    rounds = 0
    while time.time() < deadline:
        rounds += 1
        for tid in snapshot_threads(pid):
            got = sample_thread_regs(tid)
            if got:
                rip = got["rip"]
                samples[rip] += 1
                per_thread[tid][rip] += 1
                regs[(tid, rip)][(got["rcx"], got["rdx"], got["r8"], got["r9"], got["r10"])] += 1
                if got["rsp"]:
                    last_rsp[tid] = got["rsp"]
                if args.capture_stacks and exports:
                    # A thread sitting in an ntdll syscall stub is inside a host
                    # API call: snapshot its stack *there*, because the caller
                    # frames are only visible from inside the call.
                    mod_off = None
                    for base, size, mname in modules:
                        if base and base <= rip < base + size:
                            mod_off = (mname, rip - base)
                            break
                    if mod_off and "ntdll" in mod_off[0].lower():
                        i = bisect.bisect_right(export_rvas, mod_off[1]) - 1
                        if i >= 0 and mod_off[1] - export_rvas[i] <= 0x20:
                            key = (tid, exports[i][1])
                            if key not in stacks:
                                raw = read_memory(pid, got["rsp"], 48 * 8)
                                if raw:
                                    stacks[key] = (got["rsp"], [
                                        int.from_bytes(raw[i:i + 8], "little")
                                        for i in range(0, len(raw) - 7, 8)])
        time.sleep(args.interval_ms / 1000.0)

    total = sum(samples.values())
    print("rounds=%d samples=%d" % (rounds, total))
    if not total:
        print("no samples")
        return 1

    def resolve(rip):
        # A guest image owns only its own mapped ELF (base .. base+filesize);
        # addresses in the gaps between images belong to nobody and are
        # reported as unknown rather than blamed on the nearest library.
        for base, end, path in guest_ranges:
            if base <= rip < end:
                return (os.path.basename(path), rip - base, path)
        for base, size, name in modules:
            if base and base <= rip < base + size:
                return (name, rip - base, "")
        return ("<unknown>", rip, "")

    def sym_name(name, off):
        """Symbol of the client exe at a given offset from its image base.

        llvm-nm prints addresses against the PE's *preferred* ImageBase, but
        the module is loaded at a random base, so the offset has to be
        translated through the preferred base rather than the loaded one.
        """
        if not nm or "mcpelauncher-client" not in name.lower():
            return None
        if not nm_base:
            return None
        va = nm_base + off
        i = bisect.bisect_right(nm_vas, va) - 1
        if i < 0 or va - nm_vas[i] > 0x8000:
            return None
        return "%s+0x%x" % (nm[i][1], va - nm_vas[i])

    def stub_name(module, off):
        """Name of the ntdll syscall stub the RIP is in (the stub is 0x14 long)."""
        if not exports or "ntdll" not in module.lower():
            return None
        i = bisect.bisect_right(export_rvas, off) - 1
        if i < 0:
            return None
        rva, name = exports[i]
        if off - rva > 0x20:
            return None
        return "%s+0x%x" % (name, off - rva)

    def cpu_seconds(tid):
        c = thread_cpu_times(tid)
        return (c[0] + c[1]) / 1e7 if c else 0.0

    print("\n== threads by CPU time (100ns units) ==")
    for tid in sorted(per_thread, key=lambda t: -cpu_seconds(t)):
        cpu = thread_cpu_times(tid)
        cpu_txt = "cpu=k/u %s/%s" % (cpu[0], cpu[1]) if cpu else "cpu=?"
        print("  tid=%-6d samples=%-5d %s" % (tid, sum(per_thread[tid].values()), cpu_txt))
        for rip, n in per_thread[tid].most_common(args.per_thread_top):
            name, off, path = resolve(rip)
            share = 100.0 * n / sum(per_thread[tid].values())
            stub = stub_name(name, off)
            print("      %-6d %s+0x%x  (%.0f%% of thread)%s"
                  % (n, name, off, share, ("  [%s]" % stub) if stub else ""))
            hot = regs[(tid, rip)].most_common(1)
            if hot:
                rcx, rdx, r8, r9, r10 = hot[0][0]
                # In an NT syscall stub the first argument is in R10 (the stub
                # does "mov r10, rcx"); RCX is clobbered by the CPU.
                print("            r10=0x%x rcx=0x%x rdx=0x%x r8=0x%x r9=0x%x (x%d)"
                      % (r10, rcx, rdx, r8, r9, hot[0][1]))

    print("\n== hottest addresses (all threads) ==")
    for rip, n in samples.most_common(args.top):
        name, off, path = resolve(rip)
        stub = stub_name(name, off)
        print("  %-18s +0x%-9x %6d hits  %5.1f%%%s"
              % (name, off, n, 100.0 * n / total, ("  [%s]" % stub) if stub else ""))

    print("\n== host syscall stubs, by hits ==")
    stubs = collections.Counter()
    for rip, n in samples.items():
        name, off, path = resolve(rip)
        stub = stub_name(name, off)
        if stub:
            stubs[stub.split("+")[0]] += n
    for name, n in stubs.most_common(20):
        print("  %-36s %6d hits" % (name, n))

    # ---- stacks captured while a thread was inside a syscall --------------
    if stacks:
        print("\n== stacks captured inside a syscall (caller chain) ==")
        for (tid, stub), (rsp, qwords) in sorted(stacks.items()):
            print("  tid=%d  %s  rsp=0x%x" % (tid, stub, rsp))
            for idx, v in enumerate(qwords):
                name, off, path = resolve(v)
                if name == "<unknown>":
                    continue
                sym = sym_name(name, off)
                print("    [rsp+%3d] 0x%016x  %s+0x%x%s"
                      % (idx * 8, v, name, off, ("  " + sym) if sym else ""))

    # ---- stack of one thread: candidate return addresses -------------------
    target = args.stack_tid
    if not target and per_thread:
        # pick the thread that has burned the most CPU, not the most samples
        target = max(per_thread, key=cpu_seconds)
    for tid in ([target] if target else []):
        if tid not in last_rsp:
            continue
        rsp = last_rsp[tid]
        print("\n== stack candidates for tid=%d (rsp=0x%x) ==" % (tid, rsp))
        cands = stack_candidates(pid, rsp, args.stack_words)
        if not cands:
            print("  (stack unreadable)")
        for idx, v in cands:
            name, off, path = resolve(v)
            if name == "<unknown>":
                continue
            print("  [rsp+%4d] 0x%016x  %s+0x%x  %s" % (idx * 8, v, name, off, path))
    return 0


if __name__ == "__main__":
    sys.exit(main())
