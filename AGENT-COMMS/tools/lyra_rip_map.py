#!/usr/bin/env python3
"""LYRA - runtime RIP sampler that maps guest addresses back to guest symbols.

Why: the team disagrees about which guest code burns the CPU.  ARGENT says the
hot threads sit in the port's poll/select shim, LYRA says they sit in swappy's
choreographer thread.  Only a measurement settles that, and this machine has no
lldb/gdb/cdb - so we read the threads' RIP directly (OpenThread +
SuspendThread + GetThreadContext) and translate the resulting runtime address
into a guest virtual address (the guest ELF is mapped by the port's loader, not
by the Windows loader, so it is invisible to Process.Modules).

The guest base is taken from the port's own log line ("Minecraft is at offset
0x...") or discovered by scanning the process memory for the ELF header.

Usage:
    python -I lyra_rip_map.py --so <libminecraftpe.so> [--pid N] [--exe NAME]
                              [--path <full exe path>] [--base 0x...]
                              [--delay SEC] [--seconds SEC] [--samples N]
                              [--interval-ms MS] [--min-cpu PCT]
"""
import bisect
import ctypes
import ctypes.wintypes as wt
import os
import struct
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
TH32CS_SNAPPROCESS = 0x00000002
TH32CS_SNAPMODULE = 0x00000008
TH32CS_SNAPMODULE32 = 0x00000010


class FILETIME(ctypes.Structure):
    _fields_ = [("low", wt.DWORD), ("high", wt.DWORD)]


class MBI(ctypes.Structure):
    _fields_ = [
        ("BaseAddress", ctypes.c_void_p),
        ("AllocationBase", ctypes.c_void_p),
        ("AllocationProtect", wt.DWORD),
        ("_pad1", wt.DWORD),
        ("RegionSize", ctypes.c_size_t),
        ("State", wt.DWORD),
        ("Protect", wt.DWORD),
        ("Type", wt.DWORD),
        ("_pad2", wt.DWORD),
    ]


class THREADENTRY32(ctypes.Structure):
    # NOTE: on 64-bit Windows the toolhelp thread entry keeps the 32-bit
    # layout (the ULONG_PTR fields are 4 bytes).  Passing the 64-bit layout
    # makes Thread32First fail with ERROR_INVALID_HANDLE.
    _fields_ = [
        ("dwSize", wt.DWORD),
        ("cntUsage", wt.DWORD),
        ("th32ThreadID", wt.DWORD),
        ("th32OwnerProcessID", wt.DWORD),
        ("tpBasePri", wt.DWORD),
        ("tpDeltaPri", wt.DWORD),
        ("dwFlags", wt.DWORD),
    ]


class PENTRY32(ctypes.Structure):
    _fields_ = [
        ("dwSize", wt.DWORD),
        ("cntUsage", wt.DWORD),
        ("th32ProcessID", wt.DWORD),
        ("th32DefaultHeapID", ctypes.c_size_t),
        ("th32ModuleID", wt.DWORD),
        ("cntThreads", wt.DWORD),
        ("th32ParentProcessID", wt.DWORD),
        ("pcPriClassBase", ctypes.c_long),
        ("dwFlags", wt.DWORD),
        ("szExeFile", ctypes.c_char * 260),
    ]


class MODULEENTRY32W(ctypes.Structure):
    # modBaseAddr is a BYTE[8] union member, not a pointer.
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


class MODULEINFO(ctypes.Structure):
    _fields_ = [
        ("cb", wt.DWORD),
        ("lpBaseOfDll", ctypes.c_void_p),
        ("SizeOfImage", wt.DWORD),
        ("EntryPoint", ctypes.c_void_p),
    ]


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
k32.ReadProcessMemory.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.c_void_p,
                                  ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
k32.ReadProcessMemory.restype = wt.BOOL
k32.VirtualQueryEx.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.POINTER(MBI),
                               ctypes.c_size_t]
k32.VirtualQueryEx.restype = ctypes.c_size_t
k32.CreateToolhelp32Snapshot.argtypes = [wt.DWORD, wt.DWORD]
k32.CreateToolhelp32Snapshot.restype = wt.HANDLE
k32.Thread32First.argtypes = [wt.HANDLE, ctypes.POINTER(THREADENTRY32)]
k32.Thread32First.restype = wt.BOOL
k32.Thread32Next.argtypes = [wt.HANDLE, ctypes.POINTER(THREADENTRY32)]
k32.Thread32Next.restype = wt.BOOL
k32.Process32First.argtypes = [wt.HANDLE, ctypes.POINTER(PENTRY32)]
k32.Process32First.restype = wt.BOOL
k32.Process32Next.argtypes = [wt.HANDLE, ctypes.POINTER(PENTRY32)]
k32.Process32Next.restype = wt.BOOL
k32.Module32FirstW.argtypes = [wt.HANDLE, ctypes.POINTER(MODULEENTRY32W)]
k32.Module32FirstW.restype = wt.BOOL
k32.Module32NextW.argtypes = [wt.HANDLE, ctypes.POINTER(MODULEENTRY32W)]
k32.Module32NextW.restype = wt.BOOL
k32.CloseHandle.argtypes = [wt.HANDLE]
k32.CloseHandle.restype = wt.BOOL
k32.QueryFullProcessImageNameW.argtypes = [wt.HANDLE, wt.DWORD, wt.LPWSTR,
                                          ctypes.POINTER(wt.DWORD)]
k32.QueryFullProcessImageNameW.restype = wt.BOOL
psapi.EnumProcessModules.argtypes = [wt.HANDLE, ctypes.c_void_p, wt.DWORD,
                                     ctypes.POINTER(wt.DWORD)]
psapi.EnumProcessModules.restype = wt.BOOL
psapi.GetModuleBaseNameW.argtypes = [wt.HANDLE, ctypes.c_void_p, wt.LPWSTR,
                                      ctypes.POINTER(wt.DWORD)]
psapi.GetModuleBaseNameW.restype = wt.BOOL
psapi.GetModuleInformation.argtypes = [wt.HANDLE, ctypes.c_void_p,
                                        ctypes.POINTER(MODULEINFO), wt.DWORD]
psapi.GetModuleInformation.restype = wt.BOOL


def image_path(hp):
    size = wt.DWORD(1024)
    buf = ctypes.create_unicode_buffer(size.value)
    if k32.QueryFullProcessImageNameW(hp, 0, buf, ctypes.byref(size)):
        return buf.value
    return ""


# --------------------------------------------------------------------------
# guest ELF (static)
# --------------------------------------------------------------------------
class GuestElf:
    def __init__(self, path):
        self.path = path
        with open(path, "rb") as fh:
            self.magic = fh.read(16)
        with open(path, "rb") as fh:
            hdr = fh.read(64)
        e_phoff = struct.unpack_from("<Q", hdr, 0x20)[0]
        e_shoff = struct.unpack_from("<Q", hdr, 0x28)[0]
        e_phentsize, e_phnum = struct.unpack_from("<HH", hdr, 0x36)
        e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", hdr, 0x3A)
        with open(path, "rb") as fh:
            fh.seek(e_phoff)
            ph = fh.read(e_phentsize * e_phnum)
        self.loads = []          # (vaddr, filesz, memsz, offset)
        for i in range(e_phnum):
            off = i * e_phentsize
            p_type, = struct.unpack_from("<I", ph, off)
            p_offset, p_vaddr = struct.unpack_from("<QQ", ph, off + 8)
            p_filesz, p_memsz = struct.unpack_from("<QQ", ph, off + 32)
            if p_type == 1:      # PT_LOAD
                self.loads.append((p_vaddr, p_filesz, p_memsz, p_offset))
        self.loads.sort()
        self.first_load_vaddr = self.loads[0][0] if self.loads else 0
        self.max_end = max((v + m for v, _, m, _ in self.loads), default=0)
        self.syms = self._read_syms(e_shoff, e_shentsize, e_shnum)
        self.sym_values = [s[0] for s in self.syms]

    def _read_syms(self, e_shoff, e_shentsize, e_shnum):
        out = []
        with open(self.path, "rb") as fh:
            fh.seek(e_shoff)
            sh = fh.read(e_shentsize * e_shnum)
            names = []
            for i in range(e_shnum):
                off = i * e_shentsize
                (sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
                 sh_link, sh_info, sh_align, sh_entsize) = struct.unpack_from(
                    "<IIQQQQIIQQ", sh, off)
                names.append((sh_type, sh_offset, sh_size, sh_link, sh_entsize))
            for (sh_type, sh_offset, sh_size, sh_link, sh_entsize) in names:
                if sh_type != 11:  # SHT_DYNSYM
                    continue
                str_off = names[sh_link][1]
                fh.seek(sh_offset)
                blob = fh.read(sh_size)
                fh.seek(str_off)
                strblob = fh.read(names[sh_link][2])
                n = sh_size // sh_entsize if sh_entsize else 0
                for i in range(n):
                    off = i * sh_entsize
                    (st_name, st_info, st_other, st_shndx, st_value,
                     st_size) = struct.unpack_from("<IBBHQQ", blob, off)
                    end = strblob.find(b"\0", st_name)
                    name = strblob[st_name:end].decode("ascii", "replace")
                    out.append((st_value, st_size, name, st_shndx))
        out.sort()
        return out

    def lookup(self, vaddr):
        """(kind, name, symbol_vaddr, size, offset) for a guest vaddr."""
        i = bisect.bisect_right(self.sym_values, vaddr) - 1
        best = None
        while i >= 0:
            val, size, name, shndx = self.syms[i]
            if name and val and size and vaddr < val + size:
                best = (val, size, name)
                break
            if name and val and val <= vaddr:
                best = (val, size, name)
                break
            i -= 1
        if best is None:
            return ("unknown", "", 0, 0, 0)
        val, size, name = best
        kind = "inside" if (vaddr < val + size) else "below"
        return (kind, name, val, size, vaddr - val)


# --------------------------------------------------------------------------
# process helpers
# --------------------------------------------------------------------------
def read_mem(hp, addr, size):
    """Read up to `size` bytes; stops at the first unreadable page.

    A single ReadProcessMemory fails as a whole when the range crosses an
    unmapped page, so the read is done page by page and whatever was read up
    to that point is returned.
    """
    buf = ctypes.create_string_buffer(size)
    got = ctypes.c_size_t(0)
    read = 0
    buf_addr = ctypes.addressof(buf)
    while read < size:
        chunk = min(0x1000, size - read)
        # NOTE: the destination must be passed as a plain address.  Handing a
        # byref() object to a c_void_p parameter makes ctypes pass the address
        # of the byref object itself, which silently reads the wrong memory.
        if not k32.ReadProcessMemory(hp, ctypes.c_void_p(addr + read),
                                     ctypes.c_void_p(buf_addr + read), chunk,
                                     ctypes.byref(got)):
            break
        read += got.value
        if got.value != chunk:
            break
    if read == 0:
        return None
    return buf.raw[:read]


def find_guest_base(hp, elf):
    """Scan the process memory for the guest ELF header."""
    addr = 0x10000
    limit = 0x7FFFFFFF0000
    hits = []
    while addr < limit:
        mbi = MBI()
        n = k32.VirtualQueryEx(hp, ctypes.c_void_p(addr), ctypes.byref(mbi),
                                ctypes.sizeof(mbi))
        if n == 0:
            break
        base = mbi.BaseAddress or 0
        size = int(mbi.RegionSize)
        if mbi.State == 0x1000 and not (mbi.Protect & 0x100):
            chunk = read_mem(hp, base, min(size, 0x1000))
            if chunk:
                idx = 0
                while True:
                    idx = chunk.find(b"\x7fELF", idx)
                    if idx < 0:
                        break
                    cand = base + idx
                    head = read_mem(hp, cand, 16)
                    if head and head == elf.magic[:16]:
                        hits.append(cand)
                    idx += 1
        nxt = base + size
        if nxt <= addr:
            break
        addr = nxt
    return hits


def thread_list(pid):
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)
    if snap == ctypes.c_void_p(-1).value:
        return []
    out = []
    ent = THREADENTRY32()
    ent.dwSize = ctypes.sizeof(THREADENTRY32)
    if k32.Thread32First(snap, ctypes.byref(ent)):
        while True:
            if ent.th32OwnerProcessID == pid:
                out.append(int(ent.th32ThreadID))
            if not k32.Thread32Next(snap, ctypes.byref(ent)):
                break
    k32.CloseHandle(snap)
    return out


def thread_cpu(h):
    c, e, k, u = FILETIME(), FILETIME(), FILETIME(), FILETIME()
    if not k32.GetThreadTimes(h, ctypes.byref(c), ctypes.byref(e),
                              ctypes.byref(k), ctypes.byref(u)):
        return 0.0
    return ((k.high << 32 | k.low) + (u.high << 32 | u.low)) / 1e7


def rip_of(h, ctxbuf):
    prev = k32.SuspendThread(h)
    ok = k32.GetThreadContext(h, ctxbuf)
    if prev != 0xFFFFFFFF:
        k32.ResumeThread(h)
    if not ok:
        return 0, 0
    rip = struct.unpack_from("<Q", ctxbuf.raw, 0xF8)[0]
    rsp = struct.unpack_from("<Q", ctxbuf.raw, 0x98)[0]
    return rip, rsp


def read_stack(hp, rsp, size):
    """Read `size` bytes above rsp, skipping over unreadable pages.

    A stack walk needs the *whole* chain: the frame of the function that is
    on top (the UCRT select() copies three fd_sets, so its frame is over a
    kilobyte) pushes the caller of the shim far above rsp.  A single
    ReadProcessMemory stops at the first unreadable page, so the pages are
    read one by one and the unreadable ones are filled with zeros.
    """
    out = bytearray()
    addr = rsp
    end = rsp + size
    while addr < end:
        chunk = min(0x1000, end - addr)
        raw = read_mem(hp, addr, chunk)
        if raw is None:
            out.extend(b"\0" * chunk)
        else:
            out.extend(raw[:chunk].ljust(chunk, b"\0"))
        addr += chunk
    return bytes(out)


def image_size(hp, base):
    """SizeOfImage of a loaded PE image, read from the process itself.

    psapi's GetModuleInformation returns a struct whose layout does not match
    what this build writes (the "size" comes back as a pointer), so the value
    is taken from the PE header of the mapped image instead.
    """
    head = read_mem(hp, base, 0x400)
    if not head or len(head) < 0x40:
        return 0
    e_lfanew = struct.unpack_from("<I", head, 0x3C)[0]
    if e_lfanew + 0x100 > len(head):
        return 0
    if head[e_lfanew:e_lfanew + 4] != b"PE\0\0":
        return 0
    opt = e_lfanew + 24
    magic, = struct.unpack_from("<H", head, opt)
    # SizeOfImage sits at offset 0x38 in the optional header of both PE32 and
    # PE32+ (the difference between the two layouts is the width of
    # ImageBase, which is *before* that field, plus the extra BaseOfData in
    # PE32 - the two cancel out).
    size, = struct.unpack_from("<I", head, opt + 0x38)
    return size


def module_list(hp, pid):
    """[(base, size, name)] of the modules loaded in the process.

    The toolhelp module snapshot does not work on this machine (Module32First
    always fails with ERROR_INVALID_HANDLE), so the list comes from psapi.
    EnumProcessModules only reports the base address; the size of the image
    is read from the PE header, which is what makes the attribution exact.
    """
    mods = []
    arr = (ctypes.c_void_p * 1024)()
    need = wt.DWORD(0)
    if not psapi.EnumProcessModules(hp, arr, ctypes.sizeof(arr),
                                    ctypes.byref(need)):
        print("EnumProcessModules failed err=%d" % ctypes.get_last_error())
        return mods
    count = need.value // ctypes.sizeof(ctypes.c_void_p)
    for i in range(count):
        base = arr[i]
        if not base:
            continue
        size = wt.DWORD(0)
        namebuf = ctypes.create_unicode_buffer(260)
        name = "?"
        if psapi.GetModuleBaseNameW(hp, ctypes.c_void_p(base), namebuf,
                                    ctypes.byref(size)):
            name = namebuf.value
        mods.append((int(base), image_size(hp, int(base)), name))
    return mods


EXPORT_CACHE = {}


def pe_exports(path):
    """[(rva, name)] of a PE image, sorted by rva."""
    if path in EXPORT_CACHE:
        return EXPORT_CACHE[path]
    out = []
    try:
        with open(path, "rb") as fh:
            data = fh.read()
        e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
        assert data[e_lfanew:e_lfanew + 4] == b"PE\0\0"
        coff = e_lfanew + 4
        nsec, = struct.unpack_from("<H", data, coff + 2)
        optsz, = struct.unpack_from("<H", data, coff + 16)
        opt = coff + 20
        magic, = struct.unpack_from("<H", data, opt)
        dd = opt + (112 if magic == 0x20b else 96)
        exp_rva, exp_size = struct.unpack_from("<II", data, dd)
        secs = []
        so = opt + optsz
        for i in range(nsec):
            off = so + i * 40
            name = data[off:off + 8].rstrip(b"\0")
            vsize, vaddr, rsize, roff = struct.unpack_from("<IIII", data, off + 8)
            secs.append((vaddr, vsize, roff, rsize))

        def rva2off(rva):
            for vaddr, vsize, roff, rsize in secs:
                if vaddr <= rva < vaddr + max(vsize, rsize):
                    return roff + (rva - vaddr)
            return None

        if exp_rva:
            eo = rva2off(exp_rva)
            if eo is not None:
                # export directory: Characteristics, TimeDateStamp,
                # Major/MinorVersion, Name, Base, NumberOfFunctions,
                # NumberOfNames, AddressOfFunctions, AddressOfNames,
                # AddressOfNameOrdinals
                (chars, ts, mj, mn, dll_name_rva, ord_base, nfunc, nnames,
                 addr_rva, names_rva, ords_rva) = struct.unpack_from(
                    "<IIHHIIIIIII", data, eo)
                no = rva2off(names_rva)
                ao = rva2off(addr_rva)
                oo = rva2off(ords_rva)
                if no is None or ao is None or oo is None:
                    raise ValueError("export tables are not mapped")
                for i in range(nnames):
                    nrva, = struct.unpack_from("<I", data, no + i * 4)
                    fo = rva2off(nrva)
                    if fo is None:
                        continue
                    end = data.find(b"\0", fo)
                    nm = data[fo:end].decode("ascii", "replace")
                    ordi, = struct.unpack_from("<H", data, oo + i * 2)
                    rva, = struct.unpack_from("<I", data, ao + ordi * 4)
                    out.append((rva, nm))
    except Exception as exc:  # pragma: no cover - diagnostics only
        print("pe_exports(%s) failed: %s" % (path, exc))
    out.sort()
    EXPORT_CACHE[path] = out
    return out


SYSTEM_DIRS = [r"C:\Windows\System32", r"C:\Windows\SysWOW64"]


def export_at(module_name, offset):
    """Name the exported symbol that covers an offset of a system module.

    Returns "Name+0xDELTA (next Other-0xDELTA)" so that the function the
    address sits in can be bounded from both sides.
    """
    for d in SYSTEM_DIRS:
        p = os.path.join(d, module_name)
        if not os.path.exists(p):
            continue
        exps = pe_exports(p)
        if not exps:
            return None
        below = None
        above = None
        for rva, nm in exps:
            if rva <= offset:
                below = (rva, nm)
            else:
                above = (rva, nm)
                break
        clean = lambda s: "".join(c if 32 <= ord(c) < 127 else "?" for c in s)
        if below is None:
            if above is None:
                return None
            return "<before %s-0x%X>" % (clean(above[1]), above[0] - offset)
        txt = "%s+0x%X" % (clean(below[1]), offset - below[0])
        if above:
            txt += " (next %s-0x%X)" % (clean(above[1]), above[0] - offset)
        return txt
    return None


def main(argv):
    so = None
    pid = None
    exe = "mcpelauncher-client"
    path = None
    base = None
    delay = 0.0
    seconds = 0.0
    samples = 250
    interval_ms = 3
    min_cpu = 0.5
    stack_slots = 2048
    i = 1
    while i < len(argv):
        a = argv[i]
        if a == "--so":
            so = argv[i + 1]; i += 2
        elif a == "--pid":
            pid = int(argv[i + 1]); i += 2
        elif a == "--exe":
            exe = argv[i + 1]; i += 2
        elif a == "--path":
            path = argv[i + 1]; i += 2
        elif a == "--base":
            base = int(argv[i + 1], 0); i += 2
        elif a == "--delay":
            delay = float(argv[i + 1]); i += 2
        elif a == "--seconds":
            seconds = float(argv[i + 1]); i += 2
        elif a == "--samples":
            samples = int(argv[i + 1]); i += 2
        elif a == "--interval-ms":
            interval_ms = int(argv[i + 1]); i += 2
        elif a == "--min-cpu":
            min_cpu = float(argv[i + 1]); i += 2
        elif a == "--stack-slots":
            stack_slots = int(argv[i + 1]); i += 2
        else:
            print("unknown arg", a)
            return 2
    if so is None:
        print("--so is required")
        return 2

    elf = GuestElf(so)
    print("guest .so  : %s" % so)
    print("elf loads  : %s" % ", ".join(
        "v=0x%X off=0x%X fsz=0x%X msz=0x%X" % (l[0], l[3], l[1], l[2])
        for l in elf.loads[:6]))
    print("max vaddr  : 0x%X" % elf.max_end)

    if pid is None:
        pids = []
        snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
        if snap != ctypes.c_void_p(-1).value:
            ent = PENTRY32()
            ent.dwSize = ctypes.sizeof(PENTRY32)
            if k32.Process32First(snap, ctypes.byref(ent)):
                while True:
                    nm = ent.szExeFile.decode("ascii", "replace")
                    if nm.lower() in (exe.lower(), exe.lower() + ".exe"):
                        pids.append(int(ent.th32ProcessID))
                    if not k32.Process32Next(snap, ctypes.byref(ent)):
                        break
            k32.CloseHandle(snap)
        if path:
            picked = []
            for p in pids:
                h = k32.OpenProcess(PROCESS_QUERY_INFORMATION, False, p)
                if not h:
                    continue
                ip = image_path(h)
                k32.CloseHandle(h)
                print("  candidate pid=%d path=%s" % (p, ip))
                if ip.lower() == path.lower():
                    picked.append(p)
            pids = picked
        if not pids:
            print("no process named %s (path filter %s)" % (exe, path))
            return 1
        pid = pids[0]
        print("candidates : %s -> using %d" % (pids, pid))
    print("pid        : %d" % pid)

    hp = k32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, False, pid)
    if not hp:
        print("OpenProcess failed err=%d" % ctypes.get_last_error())
        return 1

    if base is not None:
        load_base = base
        print("load base  : 0x%X (given)" % load_base)
    else:
        hits = find_guest_base(hp, elf)
        if not hits:
            print("guest ELF header not found in the process")
            return 1
        load_base = hits[0] - elf.first_load_vaddr
        print("elf header : 0x%X (candidates %s)" %
              (hits[0], ", ".join("0x%X" % h for h in hits)))
        print("load base  : 0x%X  (guest vaddr = runtime - 0x%X)" %
              (load_base, load_base))
    guest_end = load_base + elf.max_end

    if delay:
        print("waiting %.1fs before sampling ..." % delay)
        time.sleep(delay)

    mods = module_list(hp, pid)
    mods.sort()
    print("modules    : %d" % len(mods))
    for base, size, name in mods:
        if name.lower() in ("ntdll.dll", "kernel32.dll", "kernelbase.dll",
                            "ws2_32.dll", "mswsock.dll", "winhttp.dll"):
            print("    %-16s base=0x%X size=0x%X" % (name, base, size))

    def mod_of(a):
        """(module name, offset) for a host address, or (None, 0)."""
        best = None
        for base, size, name in mods:
            if base <= a:
                if size and a < base + size:
                    return (name, a - base)
                if best is None or base > best[0]:
                    best = (base, name)
        if best and a - best[0] < 0x1000000:
            return (best[1], a - best[0])
        return (None, 0)

    def describe_host(a):
        """'module+0xOFF [export]' for a host code address."""
        mn, mo = mod_of(a)
        if not mn:
            return "(host, unmapped)"
        txt = "%s+0x%X" % (mn, mo)
        if mn.lower().endswith(".dll"):
            hit = export_at(mn, mo)
            if hit:
                txt += "  [%s]" % hit
        return txt

    tids = thread_list(pid)
    handles = {}
    for t in tids:
        h = k32.OpenThread(THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME |
                           THREAD_QUERY_INFORMATION |
                           THREAD_QUERY_LIMITED_INFORMATION, False, t)
        if h:
            handles[t] = h
    print("threads    : %d (opened %d)" % (len(tids), len(handles)))

    cpu0 = {t: thread_cpu(h) for t, h in handles.items()}
    hist = {t: {} for t in handles}
    ctxbuf = ctypes.create_string_buffer(1232)
    struct.pack_into("<I", ctxbuf, 0x30, CONTEXT_FULL)
    last_rsp = {}
    stacks = {}
    t0 = time.time()
    done = 0
    next_stack = 0.0
    while True:
        for t, h in list(handles.items()):
            try:
                rip, rsp = rip_of(h, ctxbuf)
            except Exception:
                continue
            if not rip:
                continue
            last_rsp[t] = rsp
            d = hist[t]
            d[rip] = d.get(rip, 0) + 1
        now = time.time()
        if now >= next_stack:
            # The stack has to be read *while* the thread is alive: the client
            # can die (and its stacks be unmapped) before the end of the
            # sampling window, and then the chain is gone.
            next_stack = now + 0.5
            span = max(now - t0, 0.001)
            for t, h in handles.items():
                pct = 100.0 * (thread_cpu(h) - cpu0.get(t, 0.0)) / span
                if pct < 20.0:
                    continue
                rsp = last_rsp.get(t)
                if not rsp:
                    continue
                raw = read_stack(hp, rsp, stack_slots * 8)
                if raw:
                    stacks[t] = (rsp, raw)
        done += 1
        if samples and done >= samples:
            break
        if seconds and (time.time() - t0) >= seconds:
            break
        if interval_ms:
            time.sleep(interval_ms / 1000.0)
    elapsed = time.time() - t0
    cpu1 = {t: thread_cpu(h) for t, h in handles.items()}

    print("")
    print("elapsed %.2fs  samples/thread %d" % (elapsed, done))
    print("")
    rows = []
    for t, h in handles.items():
        d = cpu1[t] - cpu0.get(t, 0.0)
        pct = 100.0 * d / elapsed if elapsed > 0 else 0.0
        rows.append((pct, t, d))
    rows.sort(reverse=True)
    for pct, t, d in rows:
        if pct < min_cpu:
            continue
        total = sum(hist[t].values())
        print("tid=%-6d cpu=%7.3fs %6.1f%%  samples=%d" %
              (t, d, pct, total))
        top = sorted(hist[t].items(), key=lambda kv: -kv[1])[:8]
        for rip, n in top:
            frac = 100.0 * n / max(total, 1)
            if load_base <= rip < guest_end:
                v = rip - load_base
                kind, name, sym, size, off = elf.lookup(v)
                print("    %6.2f%%  rip=0x%X  guest+0x%X  %s %s (sym 0x%X+%d)"
                      % (frac, rip, v, kind, name, sym, off))
            else:
                print("    %6.2f%%  rip=0x%X  %s" %
                      (frac, rip, describe_host(rip)))
                raw = read_mem(hp, rip, 32)
                if raw and len(raw) >= 16:
                    ssn = None
                    # ntdll syscall stub: mov r10,rcx / mov eax,<ssn> / ... /
                    # syscall / ret
                    for off in range(0, 12):
                        if raw[off] == 0xB8 and off + 5 <= len(raw):
                            ssn = struct.unpack_from("<I", raw, off + 1)[0]
                            break
                    tag = ""
                    if raw[:3] == b"\x4c\x8b\xd1":
                        tag = " [syscall stub"
                        if ssn is not None:
                            tag += " ssn=%d" % ssn
                        tag += "]"
                    print("        bytes: %s%s" %
                          (" ".join("%02x" % b for b in raw[:24]), tag))
        # return addresses on the stack
        snap = stacks.get(t)
        if snap:
            rsp, raw = snap
            entries = []
            for k in range(stack_slots):
                if k * 8 + 8 > len(raw):
                    break
                v = struct.unpack_from("<Q", raw, k * 8)[0]
                if not v:
                    continue
                if load_base <= v < guest_end:
                    gv = v - load_base
                    kind, name, sym, size, off = elf.lookup(gv)
                    entries.append("guest+0x%X %s+0x%X" % (gv, name, off))
                else:
                    mn, mo = mod_of(v)
                    if mn and v > 0x7FF000000000:
                        txt = "%s+0x%X" % (mn, mo)
                        if mn.lower().endswith(".dll"):
                            hit = export_at(mn, mo)
                            if hit:
                                txt += " [%s]" % hit
                        entries.append(txt)
            if entries:
                print("      stack (rsp=0x%X): %s" %
                      (rsp, " <- ".join(entries[:40])))
            else:
                print("      stack (rsp=0x%X): no code pointers in %d slots"
                      % (rsp, stack_slots))
        print("")

    for h in handles.values():
        k32.CloseHandle(h)
    k32.CloseHandle(hp)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
