// HELIX (2026-12-01): the guest's Android system-property surface.
//
// ---------------------------------------------------------------------------
// Why this file exists
// ---------------------------------------------------------------------------
// libpairipcore.so (the APK's Play Integrity / "pairip" protection library)
// imports two symbols that the win32 shim did not provide:
//
//     __system_property_read
//     __system_property_foreach
//
// so the host failed to load it with
//
//     [MinecraftUtils] Failed to load libpairipcore: dlopen failed:
//     cannot locate symbol "__system_property_read" referenced by
//     ".../android-root/game/lib/x86_64/libpairipcore.so"
//
// which left the whole integrity layer switched off. The other 67 imports of
// that library are already satisfied: 64 by this shim, fprintf/snprintf by the
// variadic forwarders that are injected into the guest's libc.so
// (win32/bridge-libc.c) and fmod/fmodf by the virtual libm.so
// (mcpelauncher-core/src/win32_os_shims.cpp). Measured against the shim
// symbol table, only the two symbols above were missing.
//
// ---------------------------------------------------------------------------
// The contract
// ---------------------------------------------------------------------------
// bionic (mcpelauncher-linker/bionic/libc/include/sys/system_properties.h):
//
//     int  __system_property_read(const prop_info* pi, char* name, char* value);
//     int  __system_property_foreach(void (*fn)(const prop_info*, void*),
//                                    void* cookie);
//     void __system_property_read_callback(const prop_info* pi,
//         void (*fn)(void* cookie, const char* name, const char* value,
//                    uint32_t serial),
//         void* cookie);
//
// The prop_info handed out here is opaque for the guest: libpairipcore.so only
// forwards the pointer it was given (measured by disassembly of the library),
// so the entry is looked up by pointer identity and the layout stays an
// implementation detail of this file. The layout below is nevertheless the
// classic bionic one, so that a guest that does dereference the pointer still
// sees a sane name/value pair.
//
// The buffers that the guest passes in are guest memory. They are normally
// writable, but the guest may hand over a pointer into a read-only page (a
// string literal), and a blind memcpy into it would raise an access violation
// that the port's crash handler would then have to repair. Every write is
// therefore guarded by a VirtualQuery check.
//
// The callbacks are Android code, i.e. System V AMD64, while this file is
// compiled as Win64 code. The calls go through sysv_abi-typed pointers (that
// is what puts the arguments into RDI/RSI/... and tells the compiler that the
// callee destroys every xmm register) and are wrapped in the GuestSseGuard
// below, which saves xmm6-xmm15 and declares them clobbered. The linker uses
// the same technique, see
// mcpelauncher-linker/public_include/mcpelauncher/guest_sse_guard.h.

#include <libc_shim.h>
#include "abi.h"

#include <cstdint>
#include <cstring>
#include <windows.h>

namespace shim::win32 {
namespace {

// bionic's classic prop_info.
struct PropInfo {
    uint32_t serial;
    uint32_t reserved;
    const char* name;
    const char* value;
};

struct PropertyEntry {
    PropInfo info;
};

// The device description the guest sees. This mirrors the table that backs
// __system_property_get in misc.cpp; both entry points have to agree, the
// guest reads the same device through either of them.
const PropertyEntry kPropertyEntries[] = {
    {{1, 0, "ro.build.version.sdk", "30"}},
    {{2, 0, "ro.build.version.release", "11"}},
    {{3, 0, "ro.build.version.incremental", "eng.mce.20261128"}},
    {{4, 0, "ro.build.fingerprint", "MCEngine/mce/mce:11/RQ3A.211001.001/eng.mce:user/dev-keys"}},
    {{5, 0, "ro.product.model", "MCEngine"}},
    {{6, 0, "ro.product.manufacturer", "MCEngine"}},
    {{7, 0, "ro.product.brand", "MCEngine"}},
    {{8, 0, "ro.product.device", "mce"}},
    {{9, 0, "ro.product.cpu.abi", "x86_64"}},
    {{10, 0, "ro.product.cpu.abilist", "x86_64"}},
    {{11, 0, "ro.zygote", "zygote64"}},
    {{12, 0, "ro.debuggable", "1"}},
    {{13, 0, "ro.secure", "0"}},
    {{14, 0, "debug.mce.emulator", "1"}},
};

constexpr size_t kPropertyCount = sizeof(kPropertyEntries) / sizeof(kPropertyEntries[0]);

// The guest never dereferences the prop_info, it only passes it back to us,
// so the identity of the pointer is the identity of the property.
const PropertyEntry* find_entry(const void* info) {
    if (!info) return nullptr;
    for (const auto& entry : kPropertyEntries) {
        if (static_cast<const void*>(&entry.info) == info) return &entry;
    }
    return nullptr;
}

// True when the buffer may be written to. A guest buffer that lives in a
// read-only page (a string literal) must not be touched.
bool is_writable(const void* buffer) {
    if (!buffer) return false;
    MEMORY_BASIC_INFORMATION information {};
    if (VirtualQuery(buffer, &information, sizeof(information)) != sizeof(information)) return false;
    if (information.State != MEM_COMMIT) return false;
    // The low byte carries the base protection; PAGE_GUARD/PAGE_NOCACHE are
    // separate flags in the high bits.
    switch (information.Protect & 0xff) {
        case PAGE_READWRITE:
        case PAGE_WRITECOPY:
        case PAGE_EXECUTE_READWRITE:
            return true;
        default:
            return false;
    }
}

// Copies a NUL terminated string into a guest buffer, if that buffer is
// writable. The copy is not padded to bionic's PROP_NAME_MAX/PROP_VALUE_MAX:
// the guest measures the result with strlen(), and padding would write past
// the end of a buffer that is only as large as the string needs.
void copy_out(char* destination, const char* source) {
    if (!destination || !source) return;
    if (!is_writable(destination)) return;
    std::memcpy(destination, source, std::strlen(source) + 1);
}

// Saves xmm6-xmm15 on construction and restores them on destruction.
//
// The registers are declared as clobbered, so the compiler spills anything it
// would otherwise keep in them across the guard's scope. A plain save/restore
// without the clobber declaration is NOT sufficient: the compiler may place
// the restore late, after the value has already been used. The measurement
// behind that statement is in emulator-dev/helix-workspace/sse_guard/.
class GuestSseGuard {
public:
    GuestSseGuard() {
        __asm__ volatile(
            "movdqu %%xmm6,  %0\n\t"
            "movdqu %%xmm7,  %1\n\t"
            "movdqu %%xmm8,  %2\n\t"
            "movdqu %%xmm9,  %3\n\t"
            "movdqu %%xmm10, %4\n\t"
            "movdqu %%xmm11, %5\n\t"
            "movdqu %%xmm12, %6\n\t"
            "movdqu %%xmm13, %7\n\t"
            "movdqu %%xmm14, %8\n\t"
            "movdqu %%xmm15, %9\n\t"
            : "=m"(saved_[0]), "=m"(saved_[1]), "=m"(saved_[2]), "=m"(saved_[3]),
              "=m"(saved_[4]), "=m"(saved_[5]), "=m"(saved_[6]), "=m"(saved_[7]),
              "=m"(saved_[8]), "=m"(saved_[9])
            :
            : "memory", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11",
              "xmm12", "xmm13", "xmm14", "xmm15");
    }

    ~GuestSseGuard() {
        __asm__ volatile(
            "movdqu %0, %%xmm6\n\t"
            "movdqu %1, %%xmm7\n\t"
            "movdqu %2, %%xmm8\n\t"
            "movdqu %3, %%xmm9\n\t"
            "movdqu %4, %%xmm10\n\t"
            "movdqu %5, %%xmm11\n\t"
            "movdqu %6, %%xmm12\n\t"
            "movdqu %7, %%xmm13\n\t"
            "movdqu %8, %%xmm14\n\t"
            "movdqu %9, %%xmm15\n\t"
            :
            : "m"(saved_[0]), "m"(saved_[1]), "m"(saved_[2]), "m"(saved_[3]),
              "m"(saved_[4]), "m"(saved_[5]), "m"(saved_[6]), "m"(saved_[7]),
              "m"(saved_[8]), "m"(saved_[9])
            : "memory", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11",
              "xmm12", "xmm13", "xmm14", "xmm15");
    }

    GuestSseGuard(const GuestSseGuard&) = delete;
    GuestSseGuard& operator=(const GuestSseGuard&) = delete;

private:
    alignas(16) unsigned char saved_[10][16];
};

// The guest's callbacks are Android code, so they are called through a
// SysV-typed pointer: that is what puts the arguments into RDI/RSI/RDX/RCX
// and tells the compiler that the callee destroys every xmm register.
typedef void (*GuestForeachCallback)(const void* prop_info, void* cookie) SHIM_SYSV;
typedef void (*GuestReadCallback)(void* cookie, const char* name, const char* value,
                                  uint32_t serial) SHIM_SYSV;

// bionic: copies the property's name and value into the caller's buffers and
// returns the length of the value. Both buffers are optional.
SHIM_SYSV int api_system_property_read(const void* info, char* name, char* value) {
    const PropertyEntry* entry = find_entry(info);
    if (!entry) {
        if (value && is_writable(value)) value[0] = '\0';
        return 0;
    }
    copy_out(name, entry->info.name);
    if (!value || !is_writable(value)) return 0;
    size_t length = std::strlen(entry->info.value);
    std::memcpy(value, entry->info.value, length + 1);
    return static_cast<int>(length);
}

// bionic: calls the callback once per property and returns the number of
// properties. The callback receives the prop_info of the property, which the
// guest may hand back to __system_property_read.
SHIM_SYSV int api_system_property_foreach(GuestForeachCallback callback, void* cookie) {
    if (!callback) return 0;
    GuestSseGuard guard;
    for (const auto& entry : kPropertyEntries) {
        callback(&entry.info, cookie);
    }
    return static_cast<int>(kPropertyCount);
}

// bionic: the modern replacement for __system_property_read. libpairipcore
// looks this one up with dlsym and falls back to __system_property_read when
// it is not available.
SHIM_SYSV void api_system_property_read_callback(const void* info, GuestReadCallback callback,
                                                  void* cookie) {
    if (!callback) return;
    const PropertyEntry* entry = find_entry(info);
    GuestSseGuard guard;
    if (!entry) {
        callback(cookie, "", "", 0);
        return;
    }
    callback(cookie, entry->info.name, entry->info.value, entry->info.serial);
}

} // namespace

void add_sysprop_symbols(std::vector<shimmed_symbol>& list) {
    list.push_back({"__system_property_read", (void*)api_system_property_read});
    list.push_back({"__system_property_foreach", (void*)api_system_property_foreach});
    list.push_back({"__system_property_read_callback", (void*)api_system_property_read_callback});
}

} // namespace shim::win32
