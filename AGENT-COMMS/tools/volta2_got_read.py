"""Read the resolved JUMP_SLOT GOT entries of the loaded guest DSO from the
running client process.

WHY
---
The linker trace (MCPELAUNCHER_LINKER_VERBOSITY=2) prints every relocation,
which is far too slow to reach the guest DSO's .rela.plt within a run window.
But the *result* of that relocation is simply the 8-byte value written into
the GOT slot.  If we can read that slot after the load finished, we learn
directly which address the linker chose for `GameActivity_finish`:

  * the port's host hook address (0x7ff... , printed by "Found hook:")  -> the
    hook won, or
  * guest base + 0x885a060 (the guest's own function body)               -> the
    guest's own definition won and the hook was bypassed.

No rebuild and no trace required: just OpenProcess + ReadProcessMemory.

USAGE
    python -I volta2_got_read.py [--exe PATH] [--so PATH] [--timeout SEC]
"""

import ctypes
import ctypes.wintypes as wintypes
import datetime
import io
import mmap
import os
import re
import struct
import subprocess
import sys
import time

REPO = r"C:\Users\GALLERIA_USER\Desktop\Minecraft emulator"
EXE = os.path.join(REPO, "emulator-dev", "build-stage5-linker16", "client",
                   "mcpelauncher-client.exe")
SO = os.path.join(REPO, "emulator-dev", "android-root", "game", "lib", "x86_64",
                  "libminecraftpe.so")
OUT = r"C:\Users\GALLERIA_USER\AppData\Local\Temp\volta2-got-read.txt"

SYMBOLS = [
    "GameActivity_finish",
    "GameActivity_setWindowFlags",
    "GameActivity_showSoftInput",
    "GameActivity_restartInput",
    "GameActivity_setTextInputState",
]
CONTROL = ["write", "read"]

R_X86_64_JUMP_SLOT = 7


class Elf(object):
    def __init__(self, path):
        self.f = open(path, "rb")
        self.m = mmap.mmap(self.f.fileno(), 0, access=mmap.ACCESS_READ)
        e_shoff = struct.unpack_from("<Q", self.m, 40)[0]
        e_shentsize = struct.unpack_from("<H", self.m, 58)[0]
        e_shnum = struct.unpack_from("<H", self.m, 60)[0]
        e_shstrndx = struct.unpack_from("<H", self.m, 62)[0]
        self.sections = []
        for i in range(e_shnum):
            off = e_shoff + i * e_shentsize
            f = struct.unpack_from("<IIQQQQIIQQ", self.m, off)
            self.sections.append(dict(name=f[0], type=f[1], flags=f[2], addr=f[3],
                                      offset=f[4], size=f[5], link=f[6],
                                      info=f[7], entsize=f[9]))
        shstr = self.sections[e_shstrndx]
        for s in self.sections:
            s["sname"] = self._cstr(shstr["offset"] + s["name"])

    def _cstr(self, off):
        end = self.m.find(b"\x00", off)
        return self.m[off:end].decode("ascii", "replace")

    def section(self, name):
        for s in self.sections:
            if s["sname"] == name:
                return s
        return None

    def sym_value(self, name):
        ds = self.section(".dynsym")
        st = self.section(".dynstr")
        e = ds["entsize"] or 24
        for i in range(ds["size"] // e):
            off = ds["offset"] + i * e
            st_name = struct.unpack_from("<I", self.m, off)[0]
            if self._cstr(st["offset"] + st_name) != name:
                continue
            st_info, st_other, st_shndx, st_value, st_size = struct.unpack_from(
                "<BBHQQ", self.m, off + 4)
            return st_value, st_size
        return None, None

    def jump_slots(self):
        """name -> GOT slot address for every R_X86_64_JUMP_SLOT entry."""
        ds = self.section(".dynsym")
        st = self.section(".dynstr")
        e = ds["entsize"] or 24
        out = {}
        for sec in self.sections:
            if not sec["sname"].startswith(".rela"):
                continue
            re_ = sec["entsize"] or 24
            for i in range(sec["size"] // re_):
                off = sec["offset"] + i * re_
                r_offset, r_info, _ = struct.unpack_from("<QQq", self.m, off)
                if (r_info & 0xffffffff) != R_X86_64_JUMP_SLOT:
                    continue
                symidx = r_info >> 32
                st_name = struct.unpack_from("<I", self.m, ds["offset"] + symidx * e)[0]
                name = self._cstr(st["offset"] + st_name)
                if name and name not in out:
                    out[name] = r_offset
        return out


PROCESS_VM_READ = 0x0010
PROCESS_QUERY_INFORMATION = 0x0400


def read_memory(pid, address, size=8):
    k32 = ctypes.windll.kernel32
    h = k32.OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, False, pid)
    if not h:
        raise OSError("OpenProcess failed, err=%d" % ctypes.get_last_error())
    try:
        buf = (ctypes.c_ubyte * size)()
        got = ctypes.c_size_t(0)
        ok = k32.ReadProcessMemory(h, ctypes.c_void_p(address), buf, size,
                                   ctypes.byref(got))
        if not ok:
            raise OSError("ReadProcessMemory failed, err=%d" % ctypes.get_last_error())
        return bytes(bytearray(buf[:got.value]))
    finally:
        k32.CloseHandle(h)


def main():
    args = sys.argv[1:]
    exe, so, timeout = EXE, SO, 60.0
    i = 0
    while i < len(args):
        if args[i] == "--exe":
            exe = args[i + 1]; i += 2
        elif args[i] == "--so":
            so = args[i + 1]; i += 2
        elif args[i] == "--timeout":
            timeout = float(args[i + 1]); i += 2
        else:
            print("unknown argument: %s" % args[i]); return 2

    elf = Elf(so)
    slots = elf.jump_slots()
    out = []
    out.append("time      = %s" % datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S"))
    out.append("exe       = %s" % exe)
    out.append("so        = %s" % so)

    log_out = os.path.join(os.environ.get("TEMP", r"C:\Windows\Temp"),
                            "volta2-gotread-client.out.txt")
    log_err = os.path.join(os.environ.get("TEMP", r"C:\Windows\Temp"),
                            "volta2-gotread-client.err.txt")
    env = dict(os.environ)
    env["MCPELAUNCHER_POLL_REAL"] = "3"
    env["MCPELAUNCHER_QUIT_TRACE"] = "1"
    # the client links against the msys2 clang64 runtime (same PATH the
    # acceptance harness sets up); without it the process dies with
    # STATUS_DLL_NOT_FOUND (0xC0000135).
    env["PATH"] = r"C:\msys64\clang64\bin;" + env.get("PATH", "")

    fout = open(log_out, "wb")
    ferr = open(log_err, "wb")
    work_dir = os.path.join(REPO, "emulator-dev", "android-root", "game")
    data_dir = os.path.join(REPO, "emulator-dev", "android-root", "data")
    proc = subprocess.Popen([exe, "--data-dir", data_dir], stdout=fout,
                            stderr=ferr, cwd=work_dir, env=env)
    out.append("pid       = %d" % proc.pid)
    out.append("client log= %s" % log_out)

    base = None
    hook_addrs = {}
    deadline = time.time() + timeout
    try:
        while time.time() < deadline:
            time.sleep(1.0)
            try:
                with open(log_out, "rb") as fh:
                    data = fh.read().decode("utf-8", "replace")
            except OSError:
                data = ""
            for m in re.finditer(r"Found hook: (\S+) @ ([0-9A-Fa-f]+)", data):
                hook_addrs[m.group(1)] = int(m.group(2), 16)
            m = re.search(r"Minecraft is at offset (0x[0-9A-Fa-f]+)", data)
            if m:
                base = int(m.group(1), 16)
                out.append("guest base= 0x%x" % base)
                break
            if proc.poll() is not None:
                out.append("client exited early, code=%s" % proc.returncode)
                break
        if base is None:
            out.append("!! guest base not found within timeout")
            with io.open(OUT, "w", encoding="utf-8") as fh:
                fh.write("\n".join(out))
            return 3

        # the second load (the successful one) reports its base; make sure we
        # are not looking at a stale value
        out.append("")
        out.append("== hook addresses reported by the port ==")
        for name in SYMBOLS:
            out.append("   %-32s %s" % (name, hex(hook_addrs[name])
                                        if name in hook_addrs else "(not reported)"))
        out.append("")
        out.append("== resolved GOT slots (read from the live process) ==")
        for name in SYMBOLS + CONTROL:
            if name not in slots:
                out.append("   %-32s no JUMP_SLOT entry" % name)
                continue
            got = slots[name]
            addr = base + got
            try:
                raw = read_memory(proc.pid, addr)
            except OSError as exc:
                out.append("   %-32s slot 0x%x -> read failed: %s" % (name, got, exc))
                continue
            val = struct.unpack("<Q", raw)[0]
            own, _size = elf.sym_value(name)
            verdict = ""
            if name in hook_addrs and val == hook_addrs[name]:
                verdict = "HOST HOOK (port hook won)"
            elif own is not None and val == base + own:
                verdict = "GUEST OWN BODY (hook bypassed)"
            elif val == 0:
                verdict = "UNRESOLVED (0)"
            else:
                verdict = "other"
            out.append("   %-32s slot=0x%x addr=0x%x value=0x%016x  %s"
                       % (name, got, addr, val, verdict))
            if own is not None:
                out.append("   %-32s   guest own body would be 0x%x (base+0x%x)"
                           % ("", base + own, own))
    finally:
        try:
            proc.terminate()
            proc.wait(timeout=10)
        except Exception:
            try:
                proc.kill()
            except Exception:
                pass
        fout.close()
        ferr.close()

    out.append("")
    out.append("== client stdout tail ==")
    try:
        with open(log_out, "rb") as fh:
            data = fh.read().decode("utf-8", "replace").splitlines()
        for line in data[-25:]:
            out.append("   " + line)
    except OSError:
        pass

    with io.open(OUT, "w", encoding="utf-8") as fh:
        fh.write("\n".join(out))
    print("wrote %s" % OUT)
    return 0


if __name__ == "__main__":
    sys.exit(main())
