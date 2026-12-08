# NIMBUS - resolve a Windows PE export name and syscall stub at an RVA.
#
# The spinning threads of the client were sampled inside ntdll, so the
# question is "which syscall".  ntdll's syscall stubs are exported, and each
# stub is "mov r10, rcx; mov eax, <service number>; syscall; ret", so the
# export name plus the immediate gives the exact syscall.
#
# Usage:
#     python3 -I pe-rva-bytes.py <pe-file> <rva> [rva ...]

import struct
import sys


def read(path):
    with open(path, "rb") as fh:
        return fh.read()


def sections(data):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    assert data[pe:pe + 4] == b"PE\0\0", "not a PE"
    coff = pe + 4
    nsec = struct.unpack_from("<H", data, coff + 2)[0]
    opt_size = struct.unpack_from("<H", data, coff + 16)[0]
    opt = coff + 20
    magic = struct.unpack_from("<H", data, opt)[0]
    pe32plus = magic == 0x20B
    image_base = struct.unpack_from("<Q", data, opt + 24)[0] if pe32plus else 0
    dd = opt + (112 if pe32plus else 96)
    export_rva, export_size = struct.unpack_from("<II", data, dd)
    secs = []
    table = opt + opt_size
    for i in range(nsec):
        off = table + i * 40
        name = data[off:off + 8].rstrip(b"\0").decode("ascii", "replace")
        vsize, vaddr, rsize, raddr = struct.unpack_from("<IIII", data, off + 8)
        secs.append((name, vaddr, vsize, raddr, rsize))
    return export_rva, export_size, image_base, secs


def rva_to_offset(secs, rva):
    for name, vaddr, vsize, raddr, rsize in secs:
        if vaddr <= rva < vaddr + max(vsize, rsize):
            return raddr + (rva - vaddr)
    return None


def exports(data, export_rva, secs):
    if not export_rva:
        return []
    off = rva_to_offset(secs, export_rva)
    if off is None:
        return []
    nfunc, nname = struct.unpack_from("<II", data, off + 20)
    func_rva = struct.unpack_from("<I", data, off + 28)[0]
    name_rva = struct.unpack_from("<I", data, off + 32)[0]
    ord_rva = struct.unpack_from("<I", data, off + 36)[0]
    func_off = rva_to_offset(secs, func_rva)
    name_off = rva_to_offset(secs, name_rva)
    ord_off = rva_to_offset(secs, ord_rva)
    out = []
    for i in range(nname):
        nrva = struct.unpack_from("<I", data, name_off + i * 4)[0]
        noff = rva_to_offset(secs, nrva)
        if noff is None:
            continue
        end = data.index(b"\0", noff)
        name = data[noff:end].decode("ascii", "replace")
        ordv = struct.unpack_from("<H", data, ord_off + i * 2)[0]
        frva = struct.unpack_from("<I", data, func_off + ordv * 4)[0]
        out.append((frva, name))
    out.sort()
    return out


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    path = sys.argv[1]
    data = read(path)
    export_rva, _size, image_base, secs = sections(data)
    exp = exports(data, export_rva, secs)
    for raw in sys.argv[2:]:
        rva = int(raw, 16)
        off = rva_to_offset(secs, rva)
        if off is None:
            print("0x%x -> no section contains it" % rva)
            continue
        chunk = data[off:off + 24]
        best = None
        for frva, name in exp:
            if frva <= rva:
                best = (frva, name)
            else:
                break
        ssn = None
        # "mov eax, imm32" is B8 xx xx xx xx.
        for i in range(len(chunk) - 4):
            if chunk[i] == 0xB8:
                ssn = struct.unpack_from("<I", chunk, i + 1)[0]
                break
        print("0x%x  bytes=%s" % (rva, chunk.hex(" ")))
        if best:
            print("      nearest export: %s +0x%x" % (best[1], rva - best[0]))
        print("      syscall number: %s" % ("0x%x" % ssn if ssn is not None else "?"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
