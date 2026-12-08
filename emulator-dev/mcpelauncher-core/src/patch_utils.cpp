#include <mcpelauncher/patch_utils.h>

#include <log.h>
#include <cstring>
#include <climits>
#include <stdexcept>
#include <mcpelauncher/linker.h>

#ifdef _WIN32
#include <windows.h>
#endif

const char* PatchUtils::TAG = "Patch";

void *PatchUtils::patternSearch(void *handle, const char *pattern) {
    std::vector<unsigned char> patternRaw;
    std::vector<unsigned char> patternMask;
    while (pattern[0] && pattern[1]) {
        if (*pattern == ' ') {
            ++pattern;
            continue;
        }
        if (pattern[0] == '?' && pattern[1] == '?') {
            patternRaw.push_back(0);
            patternMask.push_back(0);
        } else {
            patternRaw.push_back((char) std::strtoul(pattern, nullptr, 16));
            patternMask.push_back(0xFF);
        }
        pattern += 2;
    }

    size_t base, size;
    linker::get_library_code_region(handle, base, size);
    for (size_t i = size - patternRaw.size(); i > 0; --i) {
        for (size_t j = 0; j < patternRaw.size(); j++) {
            if (patternRaw[j] != (((unsigned char *) base)[i + j] & patternMask[j]))
                goto skip;
        }
        return &((char*) base)[i];
        skip: ;
    }
    return nullptr;
}

void PatchUtils::patchCallInstruction(void* patchOff, void* func, bool jump) {
    unsigned char* data = (unsigned char*) patchOff;
#ifdef __arm__
    if (!jump)
      throw std::runtime_error("Non-jump patches not supported in ARM mode");
    bool thumb = ((size_t) patchOff) & 1;
    if (thumb)
      data--;
    Log::trace(TAG, "Patching - original: %i %i %i %i %i", data[0], data[1], data[2], data[3], data[4]);
    // issue #40 (W^X): guest code pages are write-protected after linking;
    // flip the page writable for the duration of the patch.
    PatchUtils::withWritableCode(data, 8, [&] {
        if (thumb) {
            if (((size_t) data) % 4 != 0) {
                unsigned char patch[4] = {0xdf, 0xf8, 0x02, 0xf0};
                memcpy(data, patch, 4);
            } else {
                unsigned char patch[4] = {0xdf, 0xf8, 0x00, 0xf0};
                memcpy(data, patch, 4);
            }
        } else {
            unsigned char patch[4] = {0x04, 0xf0, 0x1f, 0xe5};
            memcpy(data, patch, 4);
        }
        memcpy(&data[4], &func, sizeof(int));
    });
    Log::trace(TAG, "Patching - result: %i %i %i %i %i", data[0], data[1], data[2], data[3], data[4]);
#else
    Log::trace(TAG, "Patching - original: %i %i %i %i %i", data[0], data[1], data[2], data[3], data[4]);
    // issue #40 (W^X): guest code pages are write-protected after linking;
    // flip the page writable for the duration of the patch.
    PatchUtils::withWritableCode(data, 5, [&] {
        data[0] = (unsigned char) (jump ? 0xe9 : 0xe8);
        intptr_t ptr = (((intptr_t) func) - (intptr_t) patchOff - 5);
        if (ptr > INT_MAX || ptr < INT_MIN)
            throw std::runtime_error("patchCallInstruction: out of range");
        int iptr = ptr;
        memcpy(&data[1], &iptr, sizeof(int));
    });
    Log::trace(TAG, "Patching - result: %i %i %i %i %i", data[0], data[1], data[2], data[3], data[4]);
#endif
}

void PatchUtils::patchReturnZero(void* funcEntry) {
    unsigned char* data = (unsigned char*) funcEntry;
#if defined(__x86_64__)
    // xor eax, eax ; ret
    const unsigned char patch[3] = {0x31, 0xC0, 0xC3};
    PatchUtils::withWritableCode(data, sizeof(patch), [&] {
        memcpy(data, patch, sizeof(patch));
    });
#elif defined(__aarch64__)
    // mov w0, #0 ; ret
    const unsigned char patch[8] = {0x00, 0x00, 0x80, 0x52, 0xC0, 0x03, 0x5F, 0xD6};
    PatchUtils::withWritableCode(data, sizeof(patch), [&] {
        memcpy(data, patch, sizeof(patch));
    });
#elif defined(__arm__)
    // movs r0, #0 ; bx lr (thumb)
    const unsigned char patch[4] = {0x00, 0x20, 0x70, 0x47};
    PatchUtils::withWritableCode(data, sizeof(patch), [&] {
        memcpy(data, patch, sizeof(patch));
    });
#else
    throw std::runtime_error("patchReturnZero: unsupported architecture");
#endif
}

void PatchUtils::withWritableCode(void* addr, size_t len, const std::function<void()>& body) {
    if (!body) return;
#ifdef _WIN32
    // Round [addr, addr+len) out to whole pages: VirtualProtect works
    // page-wise, and the restore must cover exactly the pages we changed.
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t first = reinterpret_cast<uintptr_t>(addr);
    uintptr_t last = first + (len ? len : 1);
    uintptr_t pageSize = si.dwPageSize ? si.dwPageSize : 4096;
    first &= ~(pageSize - 1);
    last = (last + pageSize - 1) & ~(pageSize - 1);
    void* pageStart = reinterpret_cast<void*>(first);
    SIZE_T pageLen = static_cast<SIZE_T>(last - first);
    struct Restore {
        void* p;
        SIZE_T l;
        DWORD old;
        bool active;
        ~Restore() {
            if (active) {
                DWORD ignored = 0;
                VirtualProtect(p, l, old, &ignored);
            }
        }
    } guard{pageStart, pageLen, 0, false};
    if (VirtualProtect(pageStart, pageLen, PAGE_EXECUTE_READWRITE, &guard.old)) {
        guard.active = true;
        body();
    } else {
        // Could not make the page writable; run anyway (pre-W^X behavior —
        // the write then either works or faults like it always did).
        body();
    }
#else
    body();
#endif
}

void PatchUtils::VtableReplaceHelper::replace(const char* name, void* replacement) {
    replace(linker::dlsym(lib, name), replacement);
}

void PatchUtils::VtableReplaceHelper::replace(void* sym, void* replacement) {
    for (int i = 0; ; i++) {
        if (referenceVtable[i] == nullptr)
            break;
        if (referenceVtable[i] == sym) {
            // issue #40 (W^X): vtables live in .data.rel.ro, which relro makes
            // read-only; flip the page writable for the duration of the write.
            withWritableCode(&vtable[i], sizeof(void*), [&] {
                vtable[i] = replacement;
            });
            return;
        }
    }
}

size_t PatchUtils::getVtableSize(void** vtable) {
    for (size_t size = 2; ; size++) {
        if (vtable[size] == nullptr)
            return size;
    }
}
