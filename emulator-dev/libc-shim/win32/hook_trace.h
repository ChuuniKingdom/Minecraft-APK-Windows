// ARGENT 2026-12-02: opt-in trace of the guest-side hook installation.
//
// Why this exists
// ---------------
// The port hands the guest linker a hook vector through the dlextinfo
// (minecraft_utils.cpp:1126-1129), the linker installs the entries into the
// library's hook map (linker.cpp:710-733) and the symbol lookup consults that
// map first (linker_soinfo.cpp:330-355), so by design the port's
// `GameActivity_finish` replacement should win the guest's relocation.
//
// Measured, it does not: the guest's own body ran (it wrote the 32-byte
// "finish" record into the work pipe) and the port's close callback never
// fired.  This tracer answers the remaining question at runtime: what does the
// guest's GOT slot for that symbol actually contain after the load?
//
//   MCPELAUNCHER_HOOK_TRACE=1
//     [hook-trace] hook_trace=on
//     [hook-trace] image=libminecraftpe.so base=0x7ff6e0000000 images=1 \
//         slot=base+0x1835c308 addr=0x7ff6e1835c308 value=0x7ff6e885a060 \
//         class=guest_def guest_def=0x7ff6e885a060 plt=0x7ff6e179898e0 host=0x7ff7cbebfe20
//     [hook-trace] dladdr(value) fname=... sname=GameActivity_finish fbase=0x...
//
// `class` is one of:
//   guest_def  the guest's own definition won the relocation
//   plt_stub   the slot still holds the PLT stub (the relocation never ran)
//   host_hook  the port's close callback won
//   other      something else (or the slot was not readable)
//
// Everything is opt-in: with MCPELAUNCHER_HOOK_TRACE unset the header does
// nothing at all and the default path stays byte-identical.

#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <mcpelauncher/linker.h>

namespace argent {

// Mirror of bionic's dl_phdr_info (x86_64 layout).
//
// The ported linker's public header only forward-declares the type, and the
// vendored <link.h> that carries the real definition is not on the client's
// include path (the linker's include/ directory is PRIVATE), so the layout is
// mirrored here instead of pulling that header in.
struct GuestPhdrInfo {
    uint64_t dlpi_addr;
    const char* dlpi_name;
    const void* dlpi_phdr;
    uint16_t dlpi_phnum;
    unsigned long long dlpi_adds;
    unsigned long long dlpi_subs;
    size_t dlpi_tls_modid;
    void* dlpi_tls_data;
};

// Mirror of Elf64_Phdr (x86_64).
struct GuestPhdr64 {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
};

struct HookTraceContext {
    const char* wanted = nullptr;
    uint64_t base = 0;
    uint64_t span = 0;  // highest PT_LOAD (p_vaddr + p_memsz)
    int matches = 0;
};

inline bool hookTraceEnabled() {
    static const bool enabled = []() {
        const char* value = getenv("MCPELAUNCHER_HOOK_TRACE");
        return value && value[0] && strcmp(value, "0") != 0;
    }();
    return enabled;
}

inline int hookTracePhdrCallback(struct dl_phdr_info* info, size_t, void* data) {
    auto* self = reinterpret_cast<const GuestPhdrInfo*>(info);
    if (!self || !self->dlpi_name)
        return 0;

    // Basename match: the linker reports the full path of the guest image.
    const char* name = self->dlpi_name;
    const char* base = name;
    for (const char* p = name; *p; ++p) {
        if (*p == '/' || *p == '\\')
            base = p + 1;
    }

    auto* ctx = static_cast<HookTraceContext*>(data);
    if (!ctx->wanted || strcmp(base, ctx->wanted) != 0)
        return 0;

    ctx->matches++;
    if (!self->dlpi_addr)
        return 0;

    ctx->base = self->dlpi_addr;
    ctx->span = 0;
    const auto* phdrs = reinterpret_cast<const GuestPhdr64*>(self->dlpi_phdr);
    for (uint16_t i = 0; i < self->dlpi_phnum; ++i) {
        if (phdrs[i].p_type != 1 /* PT_LOAD */)
            continue;
        const uint64_t end = phdrs[i].p_vaddr + phdrs[i].p_memsz;
        if (end > ctx->span)
            ctx->span = end;
    }
    return 0;  // keep iterating: the count of matching images is interesting too
}

// Reads the guest's GOT slot for one symbol and reports what is in there.
//
//   imageName     guest image to look for (basename)
//   slotOffset    offset of the GOT slot inside the image
//   guestDefOffset offset of the guest's own definition of the symbol
//   pltOffset     offset of the guest's PLT stub for the symbol
//   hostHook      address of the port's replacement function
inline void hookTraceGotSlot(const char* imageName, uint64_t slotOffset, uint64_t guestDefOffset,
                             uint64_t pltOffset, const void* hostHook) {
    static bool done = false;
    static bool announced = false;
    static int attempts = 0;
    if (done || !hookTraceEnabled())
        return;

    // The guest image is mapped long before the guest calls ALooper_prepare,
    // so the first attempt normally succeeds.  The cap only keeps the retry
    // path from walking the whole solist on every poll in a spin loop.
    if (++attempts > 256) {
        done = true;
        return;
    }

    if (!announced) {
        announced = true;
        fprintf(stderr, "[hook-trace] hook_trace=on\n");
        fflush(stderr);
    }

    HookTraceContext ctx;
    ctx.wanted = imageName;
    linker::dl_iterate_phdr(&hookTracePhdrCallback, &ctx);
    if (ctx.matches == 0 || ctx.base == 0) {
        // The guest image is not mapped yet - stay armed and try again later.
        return;
    }

    const uint64_t base = ctx.base;
    const uint64_t slotAddr = base + slotOffset;
    const uint64_t guestDef = base + guestDefOffset;
    const uint64_t pltStub = base + pltOffset;
    const uint64_t hostAddr = reinterpret_cast<uint64_t>(hostHook);

    // Only read inside the image's mapped range.
    const bool inRange = ctx.span != 0 && slotAddr >= base && slotAddr < base + ctx.span;
    uint64_t value = 0;
    if (inRange)
        memcpy(&value, reinterpret_cast<const void*>(slotAddr), sizeof(value));

    const char* klass = "other";
    if (inRange) {
        if (value == guestDef) {
            klass = "guest_def";
        } else if (value == pltStub || value == pltStub + 6) {
            // The lazy stub's initial GOT value points at the pushq behind the
            // jmpq (PLT entry + 6).
            klass = "plt_stub";
        } else if (value == hostAddr) {
            klass = "host_hook";
        }
    }

    fprintf(stderr,
            "[hook-trace] image=%s base=0x%llx images=%d slot=base+0x%llx addr=0x%llx "
            "value=0x%llx class=%s guest_def=0x%llx plt=0x%llx host=0x%llx\n",
            imageName, (unsigned long long)base, ctx.matches, (unsigned long long)slotOffset,
            (unsigned long long)slotAddr, (unsigned long long)value, klass,
            (unsigned long long)guestDef, (unsigned long long)pltStub, (unsigned long long)hostAddr);
    fflush(stderr);

    // Second opinion: what does the linker think the slot points at?
    Dl_info dlInfo;
    memset(&dlInfo, 0, sizeof(dlInfo));
    if (inRange && value != 0 && linker::dladdr(reinterpret_cast<void*>(value), &dlInfo) != 0) {
        fprintf(stderr, "[hook-trace] dladdr(value) fname=%s sname=%s fbase=0x%llx\n",
                dlInfo.dli_fname ? dlInfo.dli_fname : "(null)",
                dlInfo.dli_sname ? dlInfo.dli_sname : "(null)",
                (unsigned long long)reinterpret_cast<uint64_t>(dlInfo.dli_fbase));
        fflush(stderr);
    }

    done = true;
}

}  // namespace argent
