"""dllclosure.py -- compute the transitive runtime DLL closure of an EXE/DLL set.

Reads only the files named on the command line (PE import table walk); prints the
set of non-system DLLs that must sit next to the executable for it to load.

Usage: python -I dllclosure.py <file.exe> [file2 ...] --searchdir <dir> [--searchdir <dir2> ...]
"""
import os
import struct
import sys


def imports_of(path):
    with open(path, "rb") as f:
        d = f.read()
    if d[:2] != b"MZ":
        return []
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    if d[pe:pe + 4] != b"PE\0\0":
        return []
    nsec = struct.unpack_from("<H", d, pe + 6)[0]
    optsz = struct.unpack_from("<H", d, pe + 20)[0]
    opt = pe + 24
    magic = struct.unpack_from("<H", d, opt)[0]
    ddoff = opt + (112 if magic == 0x20B else 96)
    imp_rva, _imp_sz = struct.unpack_from("<II", d, ddoff + 8)
    secs = []
    secoff = opt + optsz
    for i in range(nsec):
        o = secoff + 40 * i
        vsz, va, rsz, ro = struct.unpack_from("<IIII", d, o + 8)
        secs.append((va, max(vsz, rsz), ro))

    def r2o(rva):
        for va, sz, ro in secs:
            if va <= rva < va + sz:
                return ro + (rva - va)
        return None

    out = []
    off = r2o(imp_rva)
    if off is None:
        return out
    while True:
        ent = d[off:off + 20]
        if len(ent) < 20 or ent == b"\0" * 20:
            break
        nrva = struct.unpack_from("<I", ent, 12)[0]
        if nrva == 0:
            break
        no = r2o(nrva)
        if no is None:
            break
        end = d.index(b"\0", no)
        out.append(d[no:end].decode("ascii", "replace"))
        off += 20
    return out


SYSTEM_PREFIXES = ("api-ms-", "ext-ms-")


def main():
    args = sys.argv[1:]
    searchdirs = []
    roots = []
    i = 0
    while i < len(args):
        if args[i] == "--searchdir":
            searchdirs.append(args[i + 1])
            i += 2
        else:
            roots.append(args[i])
            i += 1

    needed = {}          # dll name -> path
    queue = list(roots)
    seen = set()
    while queue:
        p = queue.pop()
        key = os.path.basename(p).lower()
        if key in seen:
            continue
        seen.add(key)
        for name in imports_of(p):
            low = name.lower()
            if low.startswith(SYSTEM_PREFIXES):
                continue
            if low in ("kernel32.dll", "user32.dll", "gdi32.dll", "advapi32.dll",
                       "ws2_32.dll", "shell32.dll", "ole32.dll", "oleaut32.dll",
                       "imm32.dll", "version.dll", "winmm.dll", "setupapi.dll",
                       "bcrypt.dll", "secur32.dll", "crypt32.dll", "ntdll.dll",
                       "msvcrt.dll", "combase.dll", "rpcrt4.dll", "shcore.dll",
                       "cfgmgr32.dll", "psapi.dll", "userenv.dll", "wtsapi32.dll",
                       "winhttp.dll", "iphlpapi.dll", "netapi32.dll", "dnsapi.dll",
                       "dbghelp.dll", "propsys.dll", "uxtheme.dll", "dwrite.dll",
                       "gdi32full.dll", "powrprof.dll", "wintrust.dll", "mswsock.dll",
                       "srvcli.dll", "samlib.dll", "secur32.dll", "sspicli.dll",
                       "advapi32.dll", "credui.dll", "cryptui.dll"):
                continue
            found = None
            for sd in searchdirs:
                cand = os.path.join(sd, name)
                if os.path.isfile(cand):
                    found = cand
                    break
            if found is None:
                print("MISSING  %s  (imported by %s)" % (name, os.path.basename(p)))
                continue
            needed[name] = found
            queue.append(found)
    total = 0
    for name in sorted(needed):
        sz = os.path.getsize(needed[name])
        total += sz
        print("%-28s %10d  %s" % (name, sz, needed[name]))
    print("---- %d dlls, %.2f MB total" % (len(needed), total / 1048576.0))


main()
