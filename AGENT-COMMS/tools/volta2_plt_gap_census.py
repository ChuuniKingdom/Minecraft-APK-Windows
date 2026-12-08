"""PLT symbol-resolution gap census (static, zero runtime cost).

For the guest's main DSO (libminecraftpe.so) this tool builds the *import*
table (every symbol the DSO references through a dynamic relocation and does
not define itself) and classifies every import against the providers the
Windows port actually installs:

    self       the DSO defines it itself
    dso:<name> another guest DSO in the same lib dir defines it
    shim       the port's libc shim table (libc-shim/win32/*)
    libm       the port's virtual libm.so table (win32_os_shims.cpp)
    libstdcxx  the port's virtual libstdc++.so stub (4 runtime symbols)
    hook       a port hook (mcpelauncher_hook_t) - optionally with the
               runtime "Found hook:" list of a real run
    hostgl     a host OpenGL/GLES symbol (the port's GL bridge)
    GAP        no provider in the port's universe can satisfy it

Usage:
    python -I volta2_plt_gap_census.py [--guest-dir DIR] [--repo DIR]
                                       [--hooks-from FILE] [--json FILE]
                                       [--probe NAME ...]

--hooks-from takes a run log (stdout of the client) and adds every
"Found hook: <name>" line to the hook provider set.
--probe prints, for each NAME, where it is imported and who provides it.

Everything is static: no emulator run, no CPU burn beyond reading the ELF
headers and the relocation tables.
"""

import glob
import json
import mmap
import os
import re
import struct
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

SHN_UNDEF = 0
STB_GLOBAL, STB_WEAK, STB_GNU_UNIQUE = 1, 2, 10

R_TYPE_NAMES = {
    1: "R_X86_64_64",
    2: "R_X86_64_PC32",
    6: "R_X86_64_GLOB_DAT",
    7: "R_X86_64_JUMP_SLOT",
    8: "R_X86_64_RELATIVE",
    10: "R_X86_64_32",
    11: "R_X86_64_32S",
    24: "R_X86_64_PC64",
    37: "R_X86_64_IRELATIVE",
}


class Elf(object):
    """Minimal ELF64 reader (sections + dynsym + rela tables)."""

    def __init__(self, path):
        self.path = path
        self.f = open(path, "rb")
        self.m = mmap.mmap(self.f.fileno(), 0, access=mmap.ACCESS_READ)
        self.size = len(self.m)
        if self.m[:4] != b"\x7fELF":
            raise ValueError("not an ELF: %s" % path)
        if self.m[4] != 2 or self.m[5] != 1:
            raise ValueError("not ELF64/LSB: %s" % path)
        e_shoff = struct.unpack_from("<Q", self.m, 40)[0]
        e_shentsize = struct.unpack_from("<H", self.m, 58)[0]
        e_shnum = struct.unpack_from("<H", self.m, 60)[0]
        e_shstrndx = struct.unpack_from("<H", self.m, 62)[0]
        self.sections = []
        for i in range(e_shnum):
            off = e_shoff + i * e_shentsize
            (sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
             sh_link, sh_info, sh_align, sh_entsize) = struct.unpack_from(
                "<IIQQQQIIQQ", self.m, off)
            self.sections.append(dict(
                name=sh_name, type=sh_type, flags=sh_flags, addr=sh_addr,
                offset=sh_offset, size=sh_size, link=sh_link, info=sh_info,
                entsize=sh_entsize))
        shstr = self.sections[e_shstrndx]
        for s in self.sections:
            s["sname"] = self._cstr(shstr["offset"] + s["name"])
        self._dynsym = None
        self._dynstr = None

    def _cstr(self, off):
        end = self.m.find(b"\x00", off)
        return self.m[off:end].decode("ascii", "replace")

    def section(self, name):
        for s in self.sections:
            if s["sname"] == name:
                return s
        return None

    def dynsym(self):
        if self._dynsym is None:
            ds = self.section(".dynsym")
            st = self.section(".dynstr")
            self._dynsym, self._dynstr = ds, st
        return self._dynsym, self._dynstr

    def sym_name(self, idx):
        ds, st = self.dynsym()
        e = ds["entsize"] or 24
        off = ds["offset"] + idx * e
        st_name = struct.unpack_from("<I", self.m, off)[0]
        return self._cstr(st["offset"] + st_name)

    def sym(self, idx):
        ds, _ = self.dynsym()
        e = ds["entsize"] or 24
        off = ds["offset"] + idx * e
        return struct.unpack_from("<IBBHQQ", self.m, off)

    def imports(self):
        """name -> (reloc types, binding) for every UND symbol referenced."""
        out = {}
        for sec in self.sections:
            if sec["sname"] not in (".rela.plt", ".rela.dyn", ".rela.text",
                                    ".rela.data", ".rela.rodata"):
                continue
            e = sec["entsize"] or 24
            for i in range(sec["size"] // e):
                off = sec["offset"] + i * e
                r_offset, r_info, _ = struct.unpack_from("<QQq", self.m, off)
                symidx = r_info >> 32
                rtype = r_info & 0xffffffff
                st_name, st_info, st_other, st_shndx, st_value, st_size = self.sym(symidx)
                if st_shndx != SHN_UNDEF:
                    continue
                nm = self.sym_name(symidx)
                if not nm:
                    continue
                bind = st_info >> 4
                types, binds = out.setdefault(nm, (set(), set()))
                types.add(rtype)
                binds.add(bind)
        return out

    def exports(self):
        """set of globally visible defined symbol names."""
        ds, _ = self.dynsym()
        e = ds["entsize"] or 24
        out = set()
        for i in range(ds["size"] // e):
            off = ds["offset"] + i * e
            st_name, st_info, st_other, st_shndx, st_value, st_size = struct.unpack_from(
                "<IBBHQQ", self.m, off)
            if st_shndx == SHN_UNDEF:
                continue
            bind = st_info >> 4
            if bind not in (STB_GLOBAL, STB_WEAK, STB_GNU_UNIQUE):
                continue
            if st_value == 0 and st_shndx == 0:
                continue
            nm = self.sym_name(i)
            if nm:
                out.add(nm)
        return out

    def needed(self):
        """DT_NEEDED names from .dynamic."""
        dyn = self.section(".dynamic")
        if dyn is None:
            return []
        strtab = None
        for s in self.sections:
            if s["type"] == 3:  # SHT_STRTAB
                strtab = s
                break
        out = []
        e = dyn["entsize"] or 16
        for i in range(dyn["size"] // e):
            off = dyn["offset"] + i * e
            tag, val = struct.unpack_from("<qQ", self.m, off)
            if tag == 0:
                break
            if tag == 1:  # DT_NEEDED
                out.append(self._cstr(strtab["offset"] + val))
        return out

    def reloc_entries(self, name):
        """Every relocation that references `name` (UND or self-defined)."""
        out = []
        for sec in self.sections:
            if not sec["sname"].startswith(".rela"):
                continue
            e = sec["entsize"] or 24
            for i in range(sec["size"] // e):
                off = sec["offset"] + i * e
                r_offset, r_info, r_addend = struct.unpack_from("<QQq", self.m, off)
                symidx = r_info >> 32
                rtype = r_info & 0xffffffff
                if self.sym_name(symidx) != name:
                    continue
                st_name, st_info, st_other, st_shndx, st_value, st_size = self.sym(symidx)
                out.append(dict(sec=sec["sname"], got=r_offset,
                                type=R_TYPE_NAMES.get(rtype, rtype),
                                shndx=st_shndx, value=st_value, size=st_size,
                                bind=st_info >> 4, symidx=symidx))
        return out

    def preemptible_plt(self):
        """JUMP_SLOT relocs that reference a symbol the DSO defines itself.

        Such a symbol is preemptible: the call goes through the PLT and the
        dynamic linker resolves it in the *global* scope, so a port hook with
        the same name shadows the guest's own body.
        """
        out = []
        seen = set()
        for sec in self.sections:
            if not (sec["sname"].startswith(".rela.plt") or
                    sec["sname"] == ".rela.dyn"):
                continue
            e = sec["entsize"] or 24
            for i in range(sec["size"] // e):
                off = sec["offset"] + i * e
                r_offset, r_info, _ = struct.unpack_from("<QQq", self.m, off)
                symidx = r_info >> 32
                rtype = r_info & 0xffffffff
                if rtype != 7:  # R_X86_64_JUMP_SLOT
                    continue
                st_name, st_info, st_other, st_shndx, st_value, st_size = self.sym(symidx)
                if st_shndx == SHN_UNDEF:
                    continue
                nm = self.sym_name(symidx)
                if not nm or nm in seen:
                    continue
                seen.add(nm)
                out.append(dict(name=nm, got=r_offset, value=st_value,
                                bind=st_info >> 4, shndx=st_shndx))
        return out

    def plt_stub_for_got(self, got):
        """Address of the primary PLT stub (`jmp [rip+disp]`) for a GOT slot."""
        out = []
        plt = self.section(".plt")
        if plt is None:
            return out
        chunk = self.m[plt["offset"]:plt["offset"] + plt["size"]]
        i = 0
        while True:
            i = chunk.find(b"\xff\x25", i)
            if i < 0:
                break
            if i + 6 <= len(chunk):
                disp = struct.unpack_from("<i", chunk, i + 2)[0]
                if plt["addr"] + i + 6 + disp == got:
                    out.append(plt["addr"] + i)
            i += 1
        return out

    def close(self):
        try:
            self.m.close()
            self.f.close()
        except Exception:
            pass


def _read(path):
    with open(path, "rb") as fh:
        return fh.read().decode("utf-8", "replace")


def _brace_region(src, start):
    """Return the text of the {...} block that starts at/after `start`."""
    i = src.find("{", start)
    if i < 0:
        return ""
    depth = 0
    j = i
    n = len(src)
    while j < n:
        c = src[j]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return src[i:j + 1]
        j += 1
    return src[i:]


def parse_shim_symbols(repo):
    """Names registered into the virtual libc.so by the port's libc shim."""
    names = set()
    files = glob.glob(os.path.join(repo, "emulator-dev", "libc-shim", "win32", "*.cpp"))
    files += glob.glob(os.path.join(repo, "emulator-dev", "libc-shim", "win32", "*.c"))
    files += glob.glob(os.path.join(repo, "emulator-dev", "libc-shim", "src", "*.cpp"))
    pat = re.compile(r"\b(add_\w*_symbols|get_shimmed_symbols)\s*\(")
    for path in files:
        src = _read(path)
        for m in pat.finditer(src):
            region = _brace_region(src, m.end())
            for nm in re.findall(r'\{\s*"([A-Za-z_][A-Za-z0-9_]*)"\s*,', region):
                names.add(nm)
            # names registered as {"name", ...} inside a map initialiser
    return names


def parse_libm_symbols(repo):
    path = os.path.join(repo, "emulator-dev", "mcpelauncher-core", "src",
                        "win32_os_shims.cpp")
    names = set()
    if not os.path.isfile(path):
        return names
    src = _read(path)
    m = re.search(r"MceWinShims::libMSymbols\s*\(", src)
    if not m:
        return names
    region = _brace_region(src, m.end())
    for nm in re.findall(r"\bREG\s*\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)", region):
        names.add(nm)
    return names


def parse_hook_symbols(repo):
    """Names installed as port hooks (mcpelauncher_hook_t literals)."""
    names = set()
    pat = re.compile(r'mcpelauncher_hook_t\s*\{\s*"([^"]+)"')
    for path in glob.glob(os.path.join(repo, "emulator-dev", "**", "*.cpp"),
                          recursive=True):
        try:
            src = _read(path)
        except Exception:
            continue
        for nm in pat.findall(src):
            names.add(nm)
    return names


def parse_hooks_from_log(path):
    names = set()
    if not path or not os.path.isfile(path):
        return names
    for line in _read(path).splitlines():
        m = re.search(r"Found hook:\s*(\S+)", line)
        if m:
            names.add(m.group(1))
    return names


def _function_regions(src):
    """Yield (start, end, text) for every top-level {...} block."""
    i = 0
    n = len(src)
    while i < n:
        j = src.find("{", i)
        if j < 0:
            return
        depth = 0
        k = j
        while k < n:
            if src[k] == "{":
                depth += 1
            elif src[k] == "}":
                depth -= 1
                if depth == 0:
                    break
            k += 1
        yield j, k, src[j:k + 1]
        i = k + 1


def parse_android_symbols(repo):
    """The android_symbols[] header: names the port stubs into libandroid.so."""
    path = os.path.join(repo, "emulator-dev", "minecraft-imported-symbols",
                        "include", "minecraft", "imported", "android_symbols.h")
    names = set()
    if os.path.isfile(path):
        for nm in re.findall(r'"([A-Za-z_][A-Za-z0-9_]*)"', _read(path)):
            names.add(nm)
    return names


def parse_init_hybris_symbols(repo):
    """Names the port implements itself in the initHybrisHooks() functions.

    Those are registered into the virtual libandroid.so *before* the generic
    SmartStub pass, and std::unordered_map::insert() does not overwrite an
    existing key - so the real implementations win over the stubs.
    """
    names = set()
    root = os.path.join(repo, "emulator-dev", "mcpelauncher-client", "src")
    for path in glob.glob(os.path.join(root, "**", "*.cpp"), recursive=True):
        src = _read(path)
        for m in re.finditer(r"initHybrisHooks\s*\([^)]*\)\s*\{", src):
            region = _brace_region(src, m.end() - 1)
            for nm in re.findall(
                    r'syms\s*\[\s*"([A-Za-z_][A-Za-z0-9_]*)"\s*\]\s*=', region):
                names.add(nm)
    return names


def parse_liblog_symbols(repo):
    """The port's liblog.so replacement (hybris_android_log_hook.cpp)."""
    path = os.path.join(repo, "emulator-dev", "mcpelauncher-core", "src",
                        "hybris_android_log_hook.cpp")
    names = set()
    if os.path.isfile(path):
        for nm in re.findall(r'\{\s*"([A-Za-z_][A-Za-z0-9_]*)"\s*,', _read(path)):
            names.add(nm)
    return names


def parse_port_virtual_libraries(repo):
    """Virtual guest libraries the port registers (name -> symbol count)."""
    libs = {}
    roots = [os.path.join(repo, "emulator-dev", "mcpelauncher-client", "src"),
             os.path.join(repo, "emulator-dev", "mcpelauncher-core", "src")]
    files = []
    for root in roots:
        files += glob.glob(os.path.join(root, "**", "*.cpp"), recursive=True)
        files += glob.glob(os.path.join(root, "**", "*.h"), recursive=True)
    load_pat = re.compile(r'(?:load_library|loadLibraryOS|stubSymbols)\s*\(\s*"([^"]+)"')
    for path in files:
        try:
            src = _read(path)
        except Exception:
            continue
        for lib in load_pat.findall(src):
            libs.setdefault(lib, set())
    return libs


GL_PREFIXES = ("gl", "egl", "GLES", "glX")
HTTP_PAT = re.compile(
    r"(curl|ssl|SSL_|openssl|_ssl|https?_|_http|conscrypt|cert|x509|"
    r"getaddrinfo|gethostby|inet_|socket|connect|send|recv|socket_)", re.I)


def main():
    args = sys.argv[1:]
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    guest_dir = None
    hooks_from = None
    json_out = None
    probes = []
    i = 0
    while i < len(args):
        a = args[i]
        if a == "--repo" and i + 1 < len(args):
            repo = args[i + 1]; i += 2
        elif a == "--guest-dir" and i + 1 < len(args):
            guest_dir = args[i + 1]; i += 2
        elif a == "--hooks-from" and i + 1 < len(args):
            hooks_from = args[i + 1]; i += 2
        elif a == "--json" and i + 1 < len(args):
            json_out = args[i + 1]; i += 2
        elif a == "--probe" and i + 1 < len(args):
            probes.append(args[i + 1]); i += 2
        else:
            i += 1
    if guest_dir is None:
        guest_dir = os.path.join(repo, "emulator-dev", "android-root", "game",
                                 "lib", "x86_64")
    main_so = os.path.join(guest_dir, "libminecraftpe.so")

    shim = parse_shim_symbols(repo)
    libm = parse_libm_symbols(repo)
    hooks = parse_hook_symbols(repo) | parse_hooks_from_log(hooks_from)
    libstdcxx = {"_ZdlPv", "_ZdaPv", "__cxa_guard_acquire",
                 "__cxa_guard_release", "__cxa_pure_virtual"}
    virtlibs = parse_port_virtual_libraries(repo)
    android_impl = parse_init_hybris_symbols(repo)
    android_stub = parse_android_symbols(repo)
    liblog = parse_liblog_symbols(repo)
    virt_symbols = {}
    for s in android_impl:
        virt_symbols.setdefault(s, set()).add("libandroid.so(impl)")
    for s in android_stub:
        virt_symbols.setdefault(s, set()).add("libandroid.so(stub)")
    for s in liblog:
        virt_symbols.setdefault(s, set()).add("liblog.so")

    print("== providers (port side) ==")
    print("   libc shim symbols parsed : %d" % len(shim))
    print("   virtual libm symbols     : %d" % len(libm))
    print("   hook symbols parsed      : %d" % len(hooks))
    print("   libandroid.so impl/stub : %d / %d" % (len(android_impl), len(android_stub)))
    print("   liblog.so symbols        : %d" % len(liblog))
    print("   virtual libraries        : %s" % ", ".join(sorted(virtlibs)))
    print("   guest lib dir            : %s" % guest_dir)

    # ---- guest DSO universe -------------------------------------------------
    dso_exports = {}
    dso_needed = {}
    for path in sorted(glob.glob(os.path.join(guest_dir, "*.so"))):
        base = os.path.basename(path)
        try:
            e = Elf(path)
        except Exception as exc:
            print("   skip %s (%s)" % (base, exc))
            continue
        dso_exports[base] = e.exports()
        dso_needed[base] = e.needed()
        e.close()

    main_elf = Elf(main_so)
    imports = main_elf.imports()
    self_exports = dso_exports["libminecraftpe.so"]
    main_needed = dso_needed["libminecraftpe.so"]

    print("\n== guest main DSO ==")
    print("   libminecraftpe.so imports (UND symbols via relocations): %d"
          % len(imports))
    print("   libminecraftpe.so global exports: %d" % len(self_exports))
    print("   DT_NEEDED: %s" % ", ".join(main_needed))

    # ---- classify -----------------------------------------------------------
    classes = {}
    detail = {}
    for nm, (rtypes, binds) in sorted(imports.items()):
        providers = []
        if nm in self_exports:
            providers.append("self")
        for base, exps in sorted(dso_exports.items()):
            if base == "libminecraftpe.so":
                continue
            if nm in exps:
                providers.append("dso:" + base)
        if nm in shim:
            providers.append("shim")
        if nm in libm:
            providers.append("libm")
        if nm in libstdcxx:
            providers.append("libstdcxx")
        if nm in hooks:
            providers.append("hook")
        for lib in sorted(virt_symbols.get(nm, ())):
            providers.append("virt:" + lib)
        if not providers and nm.startswith(GL_PREFIXES):
            providers.append("hostgl")
        if not providers:
            providers.append("GAP")
        for p in providers:
            classes[p] = classes.get(p, 0) + 1
        detail[nm] = dict(providers=providers,
                          binds=sorted(binds),
                          relocs=sorted(R_TYPE_NAMES.get(t, str(t)) for t in rtypes))

    print("\n== classification (a symbol may have several providers) ==")
    for k in sorted(classes, key=lambda x: (-classes[x], x)):
        print("   %-24s %4d" % (k, classes[k]))
    gaps = [n for n in detail if detail[n]["providers"] == ["GAP"]]
    hard = [n for n in gaps if STB_GLOBAL in detail[n]["binds"]]
    weak = [n for n in gaps if n not in hard]
    print("\n== GAP (no provider found) : %d  (GLOBAL=%d / WEAK=%d) =="
          % (len(gaps), len(hard), len(weak)))
    for nm in gaps:
        print("   %-58s bind=%-8s %s"
              % (nm, ",".join("G" if b == STB_GLOBAL else "W" for b in detail[nm]["binds"]),
                 ",".join(detail[nm]["relocs"])))

    # ---- preemptible self-defined PLT symbols -------------------------------
    preempt = main_elf.preemptible_plt()
    preempt_hooked = [p for p in preempt if p["name"] in hooks]
    print("\n== preemptible self-defined PLT symbols : %d ==" % len(preempt))
    print("   (the DSO defines them, but the call goes through the PLT, so the")
    print("    linker resolves them in the global scope where a port hook wins)")
    print("   shadowed by a port hook : %d" % len(preempt_hooked))
    for p in preempt_hooked:
        stubs = main_elf.plt_stub_for_got(p["got"])
        print("      %-40s got=0x%-10x value=0x%-10x bind=%s plt_stub=%s"
              % (p["name"], p["got"], p["value"], p["bind"],
                 ["0x%x" % s for s in stubs] or "NONE"))

    # ---- HTTP / TLS subset --------------------------------------------------
    http = [n for n in sorted(detail) if HTTP_PAT.search(n)]
    print("\n== HTTP/TLS/network-related imports : %d ==" % len(http))
    for nm in http:
        print("   %-58s %s" % (nm, ",".join(detail[nm]["providers"])))

    # ---- probes -------------------------------------------------------------
    if probes:
        print("\n== probes ==")
        for nm in probes:
            print("   %s" % nm)
            if nm in detail:
                print("      imported: providers=%s relocs=%s bind=%s"
                      % (",".join(detail[nm]["providers"]),
                         ",".join(detail[nm]["relocs"]),
                         ",".join("G" if b == STB_GLOBAL else "W"
                                  for b in detail[nm]["binds"])))
            else:
                print("      NOT imported by libminecraftpe.so")
            where = []
            for base in sorted(dso_exports):
                if nm in dso_exports[base]:
                    where.append("defined-by:" + base)
            print("      %s" % ("; ".join(where) if where else "defined-by:NOBODY"))
            # relocation detail inside the guest DSO itself (UND *and* self)
            for ent in main_elf.reloc_entries(nm):
                kind = "UND" if ent["shndx"] == 0 else "DEF(shndx=%d)" % ent["shndx"]
                stubs = main_elf.plt_stub_for_got(ent["got"])
                print("      %s: got=0x%x type=%s %s value=0x%x bind=%s plt_stub=%s"
                      % (ent["sec"], ent["got"], ent["type"], kind, ent["value"],
                         ent["bind"], ["0x%x" % s for s in stubs] or "NONE"))

    if json_out:
        with open(json_out, "wb") as fh:
            fh.write(json.dumps(dict(
                guest_dir=guest_dir,
                import_count=len(imports),
                classes=classes,
                gaps=gaps,
                hard_gaps=hard,
                weak_gaps=weak,
                detail=detail,
                needed=main_needed,
                provider_counts=dict(shim=len(shim), libm=len(libm),
                                     hooks=len(hooks)),
                virtlibs={k: sorted(v) for k, v in virtlibs.items()},
            ), indent=1, sort_keys=True).encode("utf-8"))
        print("\nwrote %s" % json_out)

    main_elf.close()


if __name__ == "__main__":
    main()
