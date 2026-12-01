#!/usr/bin/env python3
"""ARGUS - time-weighted RIP census of a running (stalled) client process.

Why: the stack dump that NIMBUS's tool produces gives the *outermost* frames
that happen to fit into the captured words, and it resolves only Windows
modules.  That is not enough to answer "which code burns the CPU", because the
interesting caller (a static library linked into the client exe) leaves no
Windows module frame on the stack.

This sampler instead reads the *instruction pointer* of the hottest threads
many times per second and counts where the time actually goes:

  1. take a CPU snapshot of every thread (GetThreadTimes), wait, take a
     second snapshot and rank the threads by CPU delta,
  2. RIP-sample the hottest threads only (SuspendThread + GetThreadContext),
  3. map every sample to a module, and - for the client exe and for any DLL
     with a symbol/export table - to a symbol name.

The result is a *distribution*: "this thread spent 78% of its samples inside
libcurl!curl_easy_perform" is a statement about where the CPU goes, not about
which function happened to be on the stack once.

Usage:
    python -I argus_rip_census.py --pid 1234 [--exe path\\client.exe]
                                   [--seconds 6] [--interval-ms 2]
                                   [--threads 8] [--nm path\\llvm-nm.exe]
"""
import bisect
import collections
import ctypes
import ctypes.wintypes as wt
import os
import struct
import subprocess
import sys
import time

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
psapi = ctypes.WinDLL("psapi", use_last_error=True)

PROCESS_QUERY_INFORMATION = 0x0400
PROCESS_VM_READ = 0x0010
THREAD_GET_CONTEXT = 0x0008
THREAD_SUSPEND_RESUME = 0x0002
THREAD_QUERY_INFORMATION = 0x0040
THREAD_QUERY_LIMITED_INFORMATION = 0x0800
CONTEXT_FULL = 0x0010003F
TH32CS_SNAPTHREAD = 0x00000004
TH32CS_SNAPMODULE = 0x00000008
TH32CS_SNAPMODULE32 = 0x00000010
LIST_MODULES_ALL = 0x03


class FILETIME(ctypes.Structure):
    _fields_ = [("dwLowDateTime", wt.DWORD), ("dwHighDateTime", wt.DWORD)]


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


class MODULEINFO(ctypes.Structure):
    _fields_ = [
        ("lpBaseOfDll", ctypes.c_void_p),
        ("SizeOfImage", wt.DWORD),
        ("EntryPoint", ctypes.c_void_p),
    ]


class CONTEXT(ctypes.Structure):
    # Only the part up to Rip is needed, but the struct must be big enough for
    # GetThreadContext(CONTEXT_FULL).
    _fields_ = [
        ("P1Home", ctypes.c_uint64),
        ("P2Home", ctypes.c_uint64),
        ("P3Home", ctypes.c_uint64),
        ("P4Home", ctypes.c_uint64),
        ("P5Home", ctypes.c_uint64),
        ("P6Home", ctypes.c_uint64),
        ("ContextFlags", ctypes.c_uint32),
        ("MxCsr", ctypes.c_uint32),
        ("SegCs", ctypes.c_uint16),
        ("SegDs", ctypes.c_uint16),
        ("SegEs", ctypes.c_uint16),
        ("SegFs", ctypes.c_uint16),
        ("SegGs", ctypes.c_uint16),
        ("SegSs", ctypes.c_uint16),
        ("EFlags", ctypes.c_uint32),
        ("Rax", ctypes.c_uint64),
        ("Rcx", ctypes.c_uint64),
        ("Rdx", ctypes.c_uint64),
        ("Rbx", ctypes.c_uint64),
        ("Rsp", ctypes.c_uint64),
        ("Rbp", ctypes.c_uint64),
        ("Rsi", ctypes.c_uint64),
        ("Rdi", ctypes.c_uint64),
        ("R8", ctypes.c_uint64),
        ("R9", ctypes.c_uint64),
        ("R10", ctypes.c_uint64),
        ("R11", ctypes.c_uint64),
        ("R12", ctypes.c_uint64),
        ("R13", ctypes.c_uint64),
        ("R14", ctypes.c_uint64),
        ("R15", ctypes.c_uint64),
        ("Rip", ctypes.c_uint64),
    ]


assert CONTEXT.Rip.offset == 0xC8, CONTEXT.Rip.offset
CONTEXT_SIZE = 1232  # sizeof(CONTEXT) on x64


k32.OpenProcess.argtypes = [wt.DWORD, wt.BOOL, wt.DWORD]
k32.OpenProcess.restype = wt.HANDLE
k32.OpenThread.argtypes = [wt.DWORD, wt.BOOL, wt.DWORD]
k32.OpenThread.restype = wt.HANDLE
k32.SuspendThread.argtypes = [wt.HANDLE]
k32.SuspendThread.restype = wt.DWORD
k32.ResumeThread.argtypes = [wt.HANDLE]
k32.ResumeThread.restype = wt.DWORD
k32.GetThreadContext.argtypes = [wt.HANDLE, ctypes.c_void_p]
k32.GetThreadContext.restype = wt.BOOL
k32.GetThreadTimes.argtypes = [wt.HANDLE] + [ctypes.POINTER(FILETIME)] * 4
k32.GetThreadTimes.restype = wt.BOOL
k32.CreateToolhelp32Snapshot.argtypes = [wt.DWORD, wt.DWORD]
k32.CreateToolhelp32Snapshot.restype = wt.HANDLE
k32.Thread32First.argtypes = [wt.HANDLE, ctypes.POINTER(THREADENTRY32)]
k32.Thread32First.restype = wt.BOOL
k32.Thread32Next.argtypes = [wt.HANDLE, ctypes.POINTER(THREADENTRY32)]
k32.Thread32Next.restype = wt.BOOL
k32.CloseHandle.argtypes = [wt.HANDLE]
k32.CloseHandle.restype = wt.BOOL
psapi.EnumProcessModules.argtypes = [wt.HANDLE, ctypes.c_void_p, wt.DWORD,
                                     ctypes.POINTER(wt.DWORD)]
psapi.EnumProcessModules.restype = wt.BOOL
psapi.GetModuleBaseNameW.argtypes = [wt.HANDLE, ctypes.c_void_p, wt.LPWSTR,
                                      ctypes.POINTER(wt.DWORD)]
psapi.GetModuleBaseNameW.restype = wt.BOOL
psapi.GetModuleInformation.argtypes = [wt.HANDLE, wt.HMODULE,
                                        ctypes.POINTER(MODULEINFO), wt.DWORD]
psapi.GetModuleInformation.restype = wt.BOOL
psapi.GetModuleFileNameExW.argtypes = [wt.HANDLE, wt.HMODULE, wt.LPWSTR, wt.DWORD]
psapi.GetModuleFileNameExW.restype = wt.DWORD


def filetime_value(ft):
    return (ft.dwHighDateTime << 32) | ft.dwLowDateTime


def thread_cpu_seconds(h):
    c, e, k, u = FILETIME(), FILETIME(), FILETIME(), FILETIME()
    if not k32.GetThreadTimes(h, ctypes.byref(c), ctypes.byref(e),
                              ctypes.byref(k), ctypes.byref(u)):
        return 0.0
    return (filetime_value(k) + filetime_value(u)) / 1e7


def list_threads(pid):
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)
    out = []
    ent = THREADENTRY32()
    ent.dwSize = ctypes.sizeof(ent)
    if k32.Thread32First(snap, ctypes.byref(ent)):
        while True:
            if ent.th32OwnerProcessID == pid:
                out.append(ent.th32ThreadID)
            if not k32.Thread32Next(snap, ctypes.byref(ent)):
                break
    k32.CloseHandle(snap)
    return out


class MODULEENTRY32W(ctypes.Structure):
    # NOTE: modBaseAddr is a BYTE[8] union member, not a pointer.
    _fields_ = [
        ("dwSize", wt.DWORD),
        ("th32ModuleID", wt.DWORD),
        ("th32ProcessID", wt.DWORD),
        ("GlblcntUsage", wt.DWORD),
        ("ProccntUsage", wt.DWORD),
        ("modBaseAddr", ctypes.c_ubyte * 8),
        ("modBaseSize", wt.DWORD),
        ("hModule", wt.HMODULE),
        ("szModule", wt.WCHAR * 256),
        ("szExePath", wt.WCHAR * 260),
    ]


k32.Module32FirstW.argtypes = [wt.HANDLE, ctypes.POINTER(MODULEENTRY32W)]
k32.Module32FirstW.restype = wt.BOOL
k32.Module32NextW.argtypes = [wt.HANDLE, ctypes.POINTER(MODULEENTRY32W)]
k32.Module32NextW.restype = wt.BOOL


def list_modules(pid):
    # Toolhelp gives base address and size directly; the psapi route needs a
    # process handle that a 64 bit python must not open with the wrong rights.
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid)
    mods = []
    ent = MODULEENTRY32W()
    ent.dwSize = ctypes.sizeof(ent)
    ok = k32.Module32FirstW(snap, ctypes.byref(ent))
    if os.environ.get("ARGUS_DEBUG"):
        print("    Module32FirstW ok=%s lasterr=%d snap=0x%x" %
              (bool(ok), ctypes.get_last_error(), snap))
    if ok:
        while True:
            base = int.from_bytes(bytes(ent.modBaseAddr), "little")
            mods.append({
                "name": ent.szModule,
                "path": ent.szExePath,
                "base": base,
                "size": int(ent.modBaseSize),
            })
            if not k32.Module32NextW(snap, ctypes.byref(ent)):
                break
    k32.CloseHandle(snap)
    if not mods:
        # Fallback: psapi.  GetModuleInformation needs the module handle and
        # a process handle with query rights.
        hp = k32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, False, pid)
        handles = (wt.HMODULE * 1024)()
        needed = wt.DWORD(0)
        if hp and psapi.EnumProcessModules(hp, ctypes.byref(handles),
                                           ctypes.sizeof(handles), ctypes.byref(needed)):
            count = needed.value // ctypes.sizeof(wt.HMODULE)
            for i in range(count):
                h = handles[i]
                mi = MODULEINFO()
                if not psapi.GetModuleInformation(hp, h, ctypes.byref(mi),
                                                  ctypes.sizeof(mi)):
                    continue
                name = ctypes.create_unicode_buffer(260)
                sz = wt.DWORD(0)
                psapi.GetModuleBaseNameW(hp, h, name, ctypes.byref(sz))
                path = ctypes.create_unicode_buffer(1024)
                psapi.GetModuleFileNameExW(hp, h, path, 1024)
                mods.append({
                    "name": name.value,
                    "path": path.value,
                    "base": int(mi.lpBaseOfDll or 0),
                    "size": int(mi.SizeOfImage),
                })
        if hp:
            k32.CloseHandle(hp)
    return mods


def read_stack(hp, rsp, size):
    """Read `size` bytes above rsp, skipping over unreadable pages."""
    out = bytearray()
    addr = rsp
    end = rsp + size
    while addr < end:
        chunk = min(0x1000, end - addr)
        buf = ctypes.create_string_buffer(chunk)
        got = ctypes.c_size_t(0)
        if not k32.ReadProcessMemory(hp, ctypes.c_void_p(addr), buf, chunk,
                                     ctypes.byref(got)):
            out.extend(b"\0" * chunk)
        else:
            out.extend(buf.raw[:got.value])
            if got.value < chunk:
                out.extend(b"\0" * (chunk - got.value))
        addr += chunk
    return bytes(out)


def guest_symbols(path):
    """Parse a readelf-style dynsym dump: [(vaddr, name), ...] sorted."""
    entries = []
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as fh:
            for line in fh:
                parts = line.split()
                if len(parts) < 8:
                    continue
                # "2317: 0000000008743fd0 365 FUNC GLOBAL DEFAULT 12 name"
                if not parts[0].endswith(":"):
                    continue
                try:
                    vaddr = int(parts[1], 16)
                except ValueError:
                    continue
                if vaddr == 0:
                    continue
                entries.append((vaddr, parts[-1]))
    except OSError:
        return None
    if not entries:
        return None
    entries.sort()
    return [e[0] for e in entries], [e[1] for e in entries]


def nm_symbols(nm, path):
    """{module_name: (sorted_addrs, [names])} for an image with a symbol table."""
    try:
        out = subprocess.run([nm, "--defined-only", path], capture_output=True,
                             text=True, errors="replace").stdout
    except OSError:
        return None
    entries = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) < 3:
            continue
        try:
            addr = int(parts[0], 16)
        except ValueError:
            continue
        if not (1 << 32) < addr < (1 << 48):
            continue
        entries.append((addr, parts[2]))
    if not entries:
        return None
    entries.sort()
    return [e[0] for e in entries], [e[1] for e in entries]


def lookup(symtab, addr):
    if not symtab:
        return None
    addrs, names = symtab
    i = bisect.bisect_right(addrs, addr) - 1
    if i < 0:
        return None
    return names[i]


def main():
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("--pid", type=int, required=True)
    ap.add_argument("--exe", default=None)
    ap.add_argument("--seconds", type=float, default=6.0)
    ap.add_argument("--interval-ms", type=int, default=2)
    ap.add_argument("--threads", type=int, default=8)
    ap.add_argument("--cpu-window", type=float, default=3.0)
    ap.add_argument("--stack", type=int, default=0,
                    help="stack-walk the N hottest threads")
    ap.add_argument("--stack-bytes", type=int, default=0x8000)
    ap.add_argument("--guest-base", type=lambda v: int(v, 0), default=0)
    ap.add_argument("--guest-sym", default=None)
    ap.add_argument("--stack-dump", default=None)
    ap.add_argument("--nm", default=r"C:\msys64\clang64\bin\llvm-nm.exe")
    args = ap.parse_args()
    pid = args.pid

    mods = list_modules(pid)
    if os.environ.get("ARGUS_DEBUG"):
        print("=== modules: %d ===" % len(mods))
        for m in mods[:10]:
            print("    %-28s base=0x%x size=0x%x" % (m["name"], m["base"], m["size"]))
    for m in mods:
        m["sym"] = nm_symbols(args.nm, m["path"]) if m["path"] else None
    exe_base = 0
    exe_name = ""
    for m in mods:
        if args.exe and os.path.basename(m["path"]).lower() == os.path.basename(args.exe).lower():
            exe_base, exe_name = m["base"], m["name"]
    if not exe_base:
        for m in mods:
            if m["name"].lower().endswith(".exe"):
                exe_base, exe_name = m["base"], m["name"]
                break

    def module_of(addr):
        for m in mods:
            if m["base"] <= addr < m["base"] + m["size"]:
                return m
        return None

    # 1. CPU ranking
    tids = list_threads(pid)
    handles = {}
    c0 = {}
    for tid in tids:
        # THREAD_GET_CONTEXT (0x0008) and THREAD_SUSPEND_RESUME (0x0002) are
        # both needed: GetThreadContext fails with ERROR_ACCESS_DENIED without
        # the first one.
        h = k32.OpenThread(THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME |
                           THREAD_QUERY_INFORMATION | 0x0800, False, tid)
        if not h:
            continue
        handles[tid] = h
        c0[tid] = thread_cpu_seconds(h)
    time.sleep(args.cpu_window)
    ranked = []
    for tid, h in handles.items():
        d = thread_cpu_seconds(h) - c0.get(tid, 0.0)
        ranked.append((d, tid))
    ranked.sort(reverse=True)
    hot = [t for _, t in ranked[:args.threads]]
    total = sum(d for d, _ in ranked)
    print("=== CPU ranking (delta over %.1fs, total %.2fs across %d threads) ==="
          % (args.cpu_window, total, len(handles)))
    for d, tid in ranked[:args.threads]:
        print("    tid=%-6d cpu=+%.2fs  (%.0f%% of one core)" % (tid, d, d / args.cpu_window * 100))

    # 2. RIP sampling of the hot threads
    samples = {tid: [] for tid in hot}
    end = time.time() + args.seconds
    while time.time() < end:
        for tid in hot:
            h = handles.get(tid)
            if not h:
                continue
            # GetThreadContext(CONTEXT_FULL) writes sizeof(CONTEXT) bytes, so
            # the buffer has to be the full 1232 bytes, not just the part the
            # struct above describes.  Rip sits at 0xF8 in the buffer (the
            # layout that the kernel actually writes - see LYRA's
            # lyra_rip_map.py, which reads the same offset).
            buf = ctypes.create_string_buffer(CONTEXT_SIZE)
            struct.pack_into("<I", buf, 0x30, CONTEXT_FULL)
            if k32.SuspendThread(h) == 0xFFFFFFFF:
                continue
            try:
                if k32.GetThreadContext(h, buf):
                    samples[tid].append(struct.unpack_from("<Q", buf.raw, 0xF8)[0])
            finally:
                k32.ResumeThread(h)
        time.sleep(args.interval_ms / 1000.0)

    # 3. stack walk of the hottest threads: who calls into Winsock?
    gsym = None
    if args.guest_base and args.guest_sym:
        gsym = guest_symbols(args.guest_sym)
        if os.environ.get("ARGUS_DEBUG"):
            print("    guest symbols: %s" % ("loaded" if gsym else "none"))
    dump = open(args.stack_dump, "w") if args.stack_dump else None
    if args.stack:
        hp = k32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, False, pid)
        for tid in hot[:args.stack]:
            h = handles.get(tid)
            if not h or not hp:
                continue
            buf = ctypes.create_string_buffer(CONTEXT_SIZE)
            struct.pack_into("<I", buf, 0x30, CONTEXT_FULL)
            if k32.SuspendThread(h) == 0xFFFFFFFF:
                continue
            try:
                if not k32.GetThreadContext(h, buf):
                    continue
                rip = struct.unpack_from("<Q", buf.raw, 0xF8)[0]
                rsp = struct.unpack_from("<Q", buf.raw, 0x98)[0]
            finally:
                k32.ResumeThread(h)
            data = read_stack(hp, rsp, args.stack_bytes)
            print("=== tid=%d stack walk (rsp=0x%x, rip=0x%x) ===" % (tid, rsp, rip))
            if dump:
                dump.write("### tid=%d rsp=0x%x rip=0x%x\n" % (tid, rsp, rip))
                for off in range(0, len(data) - 8, 8):
                    val = struct.unpack_from("<Q", data, off)[0]
                    if val:
                        dump.write("0x%x 0x%x\n" % (off, val))
            shown = 0
            for off in range(0, len(data) - 8, 8):
                val = struct.unpack_from("<Q", data, off)[0]
                if not val:
                    continue
                m = module_of(val)
                if not m:
                    # guest code (libminecraftpe.so) is mapped by the port's
                    # loader, so it is invisible to Process.Modules; it is
                    # resolved through the port's own "Minecraft is at offset"
                    # line and the guest's dynsym table.
                    if args.guest_base and gsym:
                        off_g = val - args.guest_base
                        if 0 <= off_g < 0x20000000:
                            sym = lookup(gsym, off_g)
                            if sym:
                                print("    rsp+0x%-6x GUEST+0x%x [%s]" % (off, off_g, sym))
                                shown += 1
                                if shown >= 40:
                                    break
                    continue
                sym = lookup(m.get("sym"), val)
                tag = "%s+0x%x" % (m["name"], val - m["base"])
                if sym:
                    tag += " [%s]" % sym
                print("    rsp+0x%-6x %s" % (off, tag))
                shown += 1
                if shown >= 40:
                    break
        if hp:
            k32.CloseHandle(hp)
    if dump:
        dump.close()

    for tid in hot:
        s = samples[tid]
        if not s:
            continue
        if os.environ.get("ARGUS_DEBUG"):
            print("    raw rips:", [hex(r) for r in s[:6]])
        by_mod = collections.Counter()
        by_sym = collections.Counter()
        for rip in s:
            m = module_of(rip)
            if not m:
                by_mod["<unmapped>"] += 1
                continue
            name = m["name"]
            sym = lookup(m.get("sym"), rip)
            if sym:
                name = "%s!%s" % (m["name"], sym)
            elif m["base"] == exe_base:
                name = "%s+0x%x" % (m["name"], rip - m["base"])
            else:
                name = "%s+0x%x" % (m["name"], rip - m["base"])
            by_mod[name] += 1
        print("=== tid=%d  samples=%d ===" % (tid, len(s)))
        for name, n in by_mod.most_common(8):
            print("    %6.2f%%  %s" % (n * 100.0 / len(s), name))
    for h in handles.values():
        k32.CloseHandle(h)


if __name__ == "__main__":
    main()
