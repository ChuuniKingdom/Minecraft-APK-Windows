#!/usr/bin/env python3
"""ARGUS - all-thread census of a running (stalled) Minecraft client.

Why this exists: argus_rip_census.py samples the *hottest* threads, because
"where does the CPU go" is a question about the busy threads.  The 39% stall
turned out to need the opposite question: "which thread is *not* running, and
where is it parked".  A thread that waits on something never shows up in a
CPU ranking, so the loading thread of the guest was never looked at.

This tool therefore walks *every* thread of the process:

  1. CPU delta per thread over a short window (who is busy, who is idle),
  2. one SuspendThread + GetThreadContext per thread (rip / rsp),
  3. a 32 KB stack read above rsp, page by page, and every word that points
     into a mapped image or into the guest's own libminecraftpe.so is resolved
     to a symbol.

The stack read is a *word scan*, not a real unwind: the frame order is the
order the words appear on the stack, which is the return-address order for a
SysV guest frame but only approximate for a host frame.  It is good enough to
name the guest function a thread sits in.

Usage:
    python -I argus_thread_census.py --pid 1234 --guest-base 0x13CCF300000 \
        --guest-sym emulator-dev/gamma-workspace/mcpe-dynsyms.txt \
        [--cpu-window 3] [--stack-bytes 0x8000] [--frames 14]
"""
import argparse
import collections
import ctypes
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import argus_rip_census as R  # noqa: E402  (same directory, shared helpers)

# Host functions that mean "this thread is parked, not running".
BLOCKING_HINTS = (
    "WaitForSingleObject", "WaitForMultipleObjects", "Sleep", "SleepEx",
    "NtWaitForSingleObject", "WaitOnAddress", "pthread_cond_wait",
    "pthread_join", "SRWLock", "WaitForSingleObjectEx",
)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pid", type=int, required=True)
    ap.add_argument("--exe", default=None)
    ap.add_argument("--cpu-window", type=float, default=3.0)
    ap.add_argument("--stack-bytes", type=int, default=0x8000)
    ap.add_argument("--frames", type=int, default=14)
    ap.add_argument("--guest-base", type=lambda v: int(v, 0), default=0)
    ap.add_argument("--guest-sym", default=None)
    ap.add_argument("--nm", default=r"C:\msys64\clang64\bin\llvm-nm.exe")
    ap.add_argument("--out", default=None)
    args = ap.parse_args()
    pid = args.pid

    mods = R.list_modules(pid)
    for m in mods:
        m["sym"] = R.nm_symbols(args.nm, m["path"]) if m["path"] else None
    gsym = None
    if args.guest_base and args.guest_sym:
        gsym = R.guest_symbols(args.guest_sym)

    def module_of(addr):
        for m in mods:
            if m["base"] <= addr < m["base"] + m["size"]:
                return m
        return None

    def describe(addr):
        """(tag, symbol) for one address, or (None, None)."""
        m = module_of(addr)
        if m:
            sym = R.lookup(m.get("sym"), addr)
            tag = "%s+0x%x" % (m["name"], addr - m["base"])
            return tag, sym
        if args.guest_base and gsym:
            off = addr - args.guest_base
            if 0 <= off < 0x20000000:
                sym = R.lookup(gsym, off)
                return "guest+0x%x" % off, sym
        return None, None

    # 1. CPU ranking over *all* threads.
    tids = R.list_threads(pid)
    handles = {}
    c0 = {}
    for tid in tids:
        h = R.k32.OpenThread(R.THREAD_GET_CONTEXT | R.THREAD_SUSPEND_RESUME |
                             R.THREAD_QUERY_INFORMATION | 0x0800, False, tid)
        if not h:
            continue
        handles[tid] = h
        c0[tid] = R.thread_cpu_seconds(h)
    time.sleep(args.cpu_window)
    cpu = {}
    for tid, h in handles.items():
        cpu[tid] = R.thread_cpu_seconds(h) - c0.get(tid, 0.0)
    total = sum(cpu.values())
    print("=== all-thread census: pid=%d threads=%d cpu-window=%.1fs total=%.2fs "
          "(%.2f cores) guest_base=%s ===" %
          (pid, len(handles), args.cpu_window, total,
           total / args.cpu_window if args.cpu_window else 0,
           ("0x%x" % args.guest_base) if args.guest_base else "none"))

    hp = R.k32.OpenProcess(R.PROCESS_QUERY_INFORMATION | R.PROCESS_VM_READ,
                           False, pid)
    out = open(args.out, "w") if args.out else None

    def emit(line):
        print(line)
        if out:
            out.write(line + "\n")

    summary = []
    for tid, h in sorted(handles.items(), key=lambda kv: -cpu.get(kv[0], 0.0)):
        buf = ctypes.create_string_buffer(R.CONTEXT_SIZE)
        struct.pack_into("<I", buf, 0x30, R.CONTEXT_FULL)
        if R.k32.SuspendThread(h) == 0xFFFFFFFF:
            continue
        try:
            if not R.k32.GetThreadContext(h, buf):
                continue
            rip = struct.unpack_from("<Q", buf.raw, 0xF8)[0]
            rsp = struct.unpack_from("<Q", buf.raw, 0x98)[0]
        finally:
            R.k32.ResumeThread(h)
        tag, sym = describe(rip)
        rip_desc = ("%s [%s]" % (tag, sym)) if tag else ("0x%x" % rip)
        pct = cpu.get(tid, 0.0) / args.cpu_window * 100 if args.cpu_window else 0
        emit("--- tid=%-6d cpu=+%.2fs (%3.0f%% of one core) rip=%s" %
             (tid, cpu.get(tid, 0.0), pct, rip_desc))
        data = R.read_stack(hp, rsp, args.stack_bytes) if hp else b""
        shown = 0
        guest_frames = 0
        blocking = None
        for off in range(0, len(data) - 8, 8):
            val = struct.unpack_from("<Q", data, off)[0]
            if not val:
                continue
            tag, sym = describe(val)
            if not tag:
                continue
            if tag.startswith("guest+"):
                guest_frames += 1
            if blocking is None and sym and any(hint in sym for hint in BLOCKING_HINTS):
                blocking = sym
            emit("    rsp+0x%-6x %s%s" % (off, tag, (" [%s]" % sym) if sym else ""))
            shown += 1
            if shown >= args.frames:
                break
        kind = "IDLE"
        if pct >= 50:
            kind = "HOT"
        elif blocking:
            kind = "WAIT:%s" % blocking
        elif guest_frames:
            kind = "GUEST"
        summary.append((tid, cpu.get(tid, 0.0), pct, kind, rip_desc, guest_frames))
        emit("    -> %s (guest frames on stack: %d)" % (kind, guest_frames))

    emit("=== summary (tid, cpu%, kind) ===")
    for tid, c, pct, kind, rip_desc, gf in summary:
        emit("    tid=%-6d %6.2f%%  %-28s %s" % (tid, pct, kind, rip_desc))
    counts = collections.Counter(s[3].split(":")[0] for s in summary)
    emit("=== kinds: %s ===" % dict(counts))
    if out:
        out.close()
    if hp:
        R.k32.CloseHandle(hp)
    for h in handles.values():
        R.k32.CloseHandle(h)


if __name__ == "__main__":
    main()
