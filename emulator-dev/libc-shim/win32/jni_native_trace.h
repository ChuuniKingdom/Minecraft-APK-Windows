// ARGENT 2026-12-02: opt-in trace of the guest JNI natives the port
// registers.
//
// Why this exists
// ---------------
// The port gives the guest its own libminecraftpe.so implementation of
// MainActivity.nativeSetIntegrityToken: jni/jni_support.cpp:160 resolves the
// symbol with linker::dlsym (main.cpp:674), so the pointer that is handed to
// RegisterNatives is the guest's own definition at libminecraftpe.so+0x8e5a760.
// The sibling native nativeSetIntegrityTokenErrorMessage
// (libminecraftpe.so+0x8e5a930) is registered as well: since 6532284 ("Enable
// Play Integrity error path for Windows sign-in") jni_support.cpp registers it
// next to the token native.  It is the only guest function that calls
// GameActivity_finish, i.e. the guest's quit path.
//
// This tracer answers three questions at runtime:
//   * is the guest's nativeSetIntegrityToken registered at all?
//   * does the port ever call it?
//   * is nativeSetIntegrityTokenErrorMessage registered, i.e. is the guest's
//     quit path reachable from the port's Java surface?
//
//   MCPELAUNCHER_JNI_NATIVE_TRACE=1
//     [jni-native-trace] jni_native_trace=on
//     [jni-native-trace] base=0x219ba340000 token_def=0x219c319a760 \
//         token_hits=6 token_patched=2 error_def=0x219c319a930 \
//         error_hits=6 error_patched=2 scanned=1639481344
//     [jni-native-trace] call method=nativeSetIntegrityToken env=0x... obj=0x... arg=0x...
//
// (measured 2026-12-03: both natives are registered - "error_patched=2" - so
// the tracer patches two slots for each of them.  The old comment here said
// the error native was NOT registered; that was true before 6532284 only.)
//
// How it works
// ------------
// jnivm keeps the registered function pointer in the host heap
// (jnivm/vm.cpp:263 `clazz->natives[name] = fnPtr` and vm.cpp:272
// `m->native = fnPtr`), so the tracer looks for that pointer value in the
// host's writable memory, checks that the method name sits right next to it
// and replaces it with a logging wrapper.  The wrapper calls the guest's own
// definition directly - never the patched slot - so the guest keeps running
// exactly as before and there is no recursion.
//
// The scan skips the guest's own image (the value would also appear in the
// guest's vtables) and the host's module image, so it only walks the host
// heap.
//
// Everything is opt-in: with MCPELAUNCHER_JNI_NATIVE_TRACE unset the header
// does nothing at all and the default path stays byte-identical.

#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <windows.h>

#include "hook_trace.h"

#if defined(_WIN32) && (defined(__clang__) || defined(__GNUC__))
#define ARGENT_JNI_TRACE_SYSV __attribute__((sysv_abi))
#else
#define ARGENT_JNI_TRACE_SYSV
#endif

namespace argent {

// The guest image's own symbol offsets (llvm-nm -D libminecraftpe.so).
constexpr uint64_t kGuestNativeSetIntegrityToken = 0x8e5a760;
constexpr uint64_t kGuestNativeSetIntegrityTokenError = 0x8e5a930;

// The host modules are mapped around 0x7ff6... (about 140 TB); the guest image
// is mapped around 0x2c25ff40000 (about 46 TB).  The host heap lives far
// below both, so the scan stops here and skips the guest image explicitly.
constexpr uintptr_t kJniTraceScanLimit = 0x0000700000000000ULL;

using GuestTokenNative = void (*)(void*, void*, void*);
// The APK's DEX (classes6.dex, Lcom/mojang/minecraftpe/MainActivity;) declares
// nativeSetIntegrityTokenErrorMessage as (Ljava/lang/String;)V, so the guest's
// implementation takes (JNIEnv*, jobject, jstring).
using GuestErrorNative = void (*)(void*, void*, void*);

inline GuestTokenNative& jniTraceTokenOriginal() {
    static GuestTokenNative fn = nullptr;
    return fn;
}

inline GuestErrorNative& jniTraceErrorOriginal() {
    static GuestErrorNative fn = nullptr;
    return fn;
}

// The wrappers are entered from jnivm, which calls a registered native
// through a `void(JNIVM_SYSV*)(JNIEnv*, jobject, ...)` pointer
// (jnivm/include/jnivm/method.h:102), so they carry the SysV attribute.
static ARGENT_JNI_TRACE_SYSV void jniTraceSetIntegrityToken(void* env, void* obj, void* arg) {
    fprintf(stderr, "[jni-native-trace] call method=nativeSetIntegrityToken env=%p obj=%p arg=%p\n", env, obj, arg);
    fflush(stderr);
    auto fn = jniTraceTokenOriginal();
    if (fn)
        fn(env, obj, arg);
}

static ARGENT_JNI_TRACE_SYSV void jniTraceSetIntegrityTokenError(void* env, void* obj, void* arg) {
    fprintf(stderr, "[jni-native-trace] call method=nativeSetIntegrityTokenErrorMessage env=%p obj=%p arg=%p\n", env, obj, arg);
    fflush(stderr);
    auto fn = jniTraceErrorOriginal();
    if (fn)
        fn(env, obj, arg);
}

inline bool jniNativeTraceEnabled() {
    static const bool enabled = []() {
        const char* value = getenv("MCPELAUNCHER_JNI_NATIVE_TRACE");
        return value && value[0] && strcmp(value, "0") != 0;
    }();
    return enabled;
}

// Is [addr, addr+len) inside one committed, readable host region?
inline bool jniTraceRangeReadable(uintptr_t addr, size_t len) {
    if (addr == 0 || len == 0)
        return false;
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery((LPCVOID)addr, &mbi, sizeof(mbi)) != sizeof(mbi))
        return false;
    if (mbi.State != MEM_COMMIT)
        return false;
    if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))
        return false;
    uintptr_t start = (uintptr_t)mbi.BaseAddress;
    uintptr_t end = start + mbi.RegionSize;
    return addr >= start && addr + len <= end;
}

// Does the NUL-terminated string at `addr` contain `needle`?
inline bool jniTraceStringContains(uintptr_t addr, const char* needle) {
    if (!jniTraceRangeReadable(addr, 1))
        return false;
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery((LPCVOID)addr, &mbi, sizeof(mbi)) != sizeof(mbi))
        return false;
    uintptr_t end = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
    size_t avail = (size_t)(end - addr);
    if (avail > 256)
        avail = 256;
    const size_t needleLen = strlen(needle);
    if (avail < needleLen)
        return false;
    const char* text = (const char*)addr;
    for (size_t i = 0; i + needleLen <= avail; ++i) {
        if (memcmp(text + i, needle, needleLen) == 0)
            return true;
    }
    return false;
}

struct JniNativeScanResult {
    unsigned hits = 0;
    unsigned patched = 0;
    size_t scannedBytes = 0;
    // One line per hit: the strings that sit right next to the pointer.
    std::vector<std::string> hitNotes;
};

// Reads up to `maxLen` characters of the NUL-terminated string at `addr`.
inline std::string jniTraceReadString(uintptr_t addr) {
    if (!jniTraceRangeReadable(addr, 1))
        return std::string();
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery((LPCVOID)addr, &mbi, sizeof(mbi)) != sizeof(mbi))
        return std::string();
    uintptr_t end = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
    size_t avail = (size_t)(end - addr);
    if (avail > 64)
        avail = 64;
    const char* text = (const char*)addr;
    size_t len = 0;
    while (len < avail && text[len] != '\0')
        ++len;
    if (len == 0)
        return std::string();
    return std::string(text, len);
}

// Looks for `value` in the host's writable memory and replaces every hit that
// is provably the registration of `methodName` with `wrapper`.
inline JniNativeScanResult jniTraceScanFor(uint64_t value, const char* methodName, void* wrapper,
                                            uint64_t guestBase, uint64_t guestSpan) {
    JniNativeScanResult result;
    const size_t kChunk = 64 * 1024;
    std::vector<unsigned char> buffer(kChunk);

    uintptr_t addr = 0;
    while (addr < kJniTraceScanLimit) {
        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery((LPCVOID)addr, &mbi, sizeof(mbi)) == 0)
            break;
        uintptr_t regionStart = (uintptr_t)mbi.BaseAddress;
        uintptr_t regionEnd = regionStart + mbi.RegionSize;
        if (regionEnd <= regionStart)
            break;

        const bool writable = (mbi.State == MEM_COMMIT) && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
                              (mbi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE));
        // Skip the guest image (its vtables hold the very value we look for)
        // and anything above the host heap.
        const bool inGuestImage = guestSpan != 0 && regionEnd > guestBase && regionStart < guestBase + guestSpan;

        if (writable && !inGuestImage) {
            uintptr_t pos = (regionStart + 7) & ~(uintptr_t)7;
            while (pos + 8 <= regionEnd) {
                size_t len = (size_t)(regionEnd - pos);
                if (len > kChunk)
                    len = kChunk;
                size_t got = 0;
                if (ReadProcessMemory(GetCurrentProcess(), (LPCVOID)pos, buffer.data(), len, &got) && got >= 8) {
                    for (size_t i = 0; i + 8 <= got; i += 8) {
                        uint64_t found = 0;
                        memcpy(&found, buffer.data() + i, 8);
                        if (found != value)
                            continue;
                        const uintptr_t hit = pos + i;
                        result.hits++;

                        // The method name has to sit within the 96 bytes in front
                        // of the slot: jnivm's Method object keeps name and
                        // signature next to the pointer, and so does the
                        // std::map node of clazz->natives.
                        bool confirmed = false;
                        std::string neighbour;
                        for (int back = -96; back <= -8; back += 8) {
                            const uintptr_t slot = hit + (uintptr_t)back;
                            if (!jniTraceRangeReadable(slot, 8))
                                continue;
                            uint64_t candidate = 0;
                            memcpy(&candidate, (const void*)slot, 8);
                            if (jniTraceStringContains((uintptr_t)candidate, methodName)) {
                                confirmed = true;
                                break;
                            }
                            // Not the method we look for - remember what sits
                            // there so an unidentified hit can be named.
                            if (neighbour.empty()) {
                                const std::string text = jniTraceReadString((uintptr_t)candidate);
                                if (text.size() >= 3) {
                                    bool printable = true;
                                    for (char ch : text) {
                                        if (ch < 0x20 || ch > 0x7e) {
                                            printable = false;
                                            break;
                                        }
                                    }
                                    if (printable)
                                        neighbour = text;
                                }
                            }
                        }
                        if (!confirmed) {
                            char note[256];
                            snprintf(note, sizeof(note), "hit=%p confirmed=0 near=\"%s\"",
                                     (void*)hit, neighbour.c_str());
                            if (result.hitNotes.size() < 16)
                                result.hitNotes.push_back(note);
                            continue;
                        }
                        if (!jniTraceRangeReadable(hit, 8))
                            continue;
                        memcpy((void*)hit, &wrapper, sizeof(wrapper));
                        result.patched++;
                    }
                }
                result.scannedBytes += got;
                pos += len;
            }
        }
        addr = regionEnd;
    }
    return result;
}

// One scan pass.  Returns true when the guest's nativeSetIntegrityToken was
// found and patched (the interesting case); false means "not registered yet,
// try again later".
inline bool jniNativeTraceScan(const char* imageName) {
    HookTraceContext ctx;
    ctx.wanted = imageName;
    linker::dl_iterate_phdr(&hookTracePhdrCallback, &ctx);
    if (ctx.matches == 0 || ctx.base == 0)
        return false;

    const uint64_t base = ctx.base;
    const uint64_t tokenDef = base + kGuestNativeSetIntegrityToken;
    const uint64_t errorDef = base + kGuestNativeSetIntegrityTokenError;

    // The wrappers always call the guest's own definition, never the patched
    // slot, so a second registration of the same pointer cannot recurse.
    if (!jniTraceTokenOriginal())
        jniTraceTokenOriginal() = (GuestTokenNative)tokenDef;
    if (!jniTraceErrorOriginal())
        jniTraceErrorOriginal() = (GuestErrorNative)errorDef;

    const auto tokenResult = jniTraceScanFor(tokenDef, "nativeSetIntegrityToken",
                                             (void*)&jniTraceSetIntegrityToken, base, ctx.span);
    const auto errorResult = jniTraceScanFor(errorDef, "nativeSetIntegrityTokenErrorMessage",
                                             (void*)&jniTraceSetIntegrityTokenError, base, ctx.span);

    fprintf(stderr,
            "[jni-native-trace] base=0x%llx token_def=0x%llx token_hits=%u token_patched=%u "
            "error_def=0x%llx error_hits=%u error_patched=%u scanned=%zu\n",
            (unsigned long long)base, (unsigned long long)tokenDef, tokenResult.hits, tokenResult.patched,
            (unsigned long long)errorDef, errorResult.hits, errorResult.patched,
            tokenResult.scannedBytes + errorResult.scannedBytes);
    for (const auto& note : tokenResult.hitNotes)
        fprintf(stderr, "[jni-native-trace] token %s\n", note.c_str());
    for (const auto& note : errorResult.hitNotes)
        fprintf(stderr, "[jni-native-trace] error %s\n", note.c_str());
    fflush(stderr);

    return tokenResult.patched > 0;
}

}  // namespace argent
