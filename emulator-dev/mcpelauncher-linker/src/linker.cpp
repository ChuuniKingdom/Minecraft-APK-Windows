#include <mcpelauncher/linker.h>

#include "../bionic/linker/linker_soinfo.h"
#include "../bionic/linker/linker_debug.h"
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#endif

void solist_init();
soinfo* soinfo_from_handle(void* handle);
soinfo* solist_get_head();

namespace linker::libdl {
    std::unordered_map<std::string, void *> get_dl_symbols();
}

void linker::init() {
    const char * verbosity = getenv("MCPELAUNCHER_LINKER_VERBOSITY");
    if(verbosity) {
        g_ld_debug_verbosity = std::stoi(std::string(verbosity));
    }
    solist_init();
    linker::load_library("libdl.so", linker::libdl::get_dl_symbols());
}

namespace {
    linker::ImagePrepareCallback g_image_prepare_callback = nullptr;
}

void linker::set_image_prepare_callback(ImagePrepareCallback callback) {
    g_image_prepare_callback = callback;
}

namespace linker {

    // Runs the registered callback over the executable segments of a freshly
    // mapped image.  Called from soinfo::call_constructors() so that the
    // callback always runs before the image's own code does.
    void prepare_image(soinfo* si) {
        if (g_image_prepare_callback == nullptr || si == nullptr) return;
        // The port's virtual libraries (libc.so, libm.so, ...) are stubs
        // without a mapping: base is 0 and they have no program headers.
        if (si->base == 0 || si->phdr == nullptr || si->phnum == 0) return;
        for (size_t i = 0; i < si->phnum; i++) {
            const auto& ph = si->phdr[i];
            if (ph.p_type != PT_LOAD || !(ph.p_flags & PF_X) || ph.p_memsz == 0) continue;
            void* segment = reinterpret_cast<void*>(si->base + ph.p_vaddr);
            g_image_prepare_callback(segment, static_cast<size_t>(ph.p_memsz));
        }
    }

}

void *linker::load_library(const char *name, const std::unordered_map<std::string, void *> &symbols) {
    auto lib = soinfo::load_library(name, symbols);
    lib->increment_ref_count();
    return lib->to_handle();
}

int linker::unload_library(void* handle) {
    auto lib = soinfo_from_handle(handle);
    if(!lib || lib->get_ref_count() != 1) {
        return 1;
    }
    
    return dlclose(handle);
}

size_t linker::get_library_base(void *handle) {
    return soinfo_from_handle(handle)->base;
}

void linker::get_library_code_region(void *handle, size_t &base, size_t &size) {
    auto s = soinfo_from_handle(handle);
    for (auto i = 0; i < s->phnum; i++) {
        if (s->phdr[i].p_type == PT_LOAD && s->phdr[i].p_flags & PF_X) {
            base = s->base + s->phdr[i].p_vaddr;
            size = s->phdr[i].p_memsz;
        }
    }
}

// issue #40 diagnostics: resolve an arbitrary address to a guest library
// mapped by the custom linker. Host module enumeration cannot see these
// mappings (VirtualAlloc, no PE module), so a crash-time rip/ret inside
// guest code otherwise reports as "<no module>" and cannot be told apart
// from heap data.
//
// VEH-safe by contract (called from crash_trace's exception handler):
//   - no locks: the crash handler must never block on a mutex the faulting
//     thread may hold (e.g. __loader_dladdr takes g_dl_mutex and is NOT
//     usable here),
//   - no allocation,
//   - bounded traversal with VirtualQuery readability guards, so a torn or
//     half-corrupt node degrades to "not found" instead of faulting inside
//     the handler.
extern "C" int linker_find_guest_module_at(size_t addr, size_t* outBase, size_t* outSize, const char** outName) {
#ifdef _WIN32
    MEMORY_BASIC_INFORMATION mbi;
    auto readable = [&mbi](const void* p) {
        if (p == nullptr) return false;
        if (VirtualQuery(p, &mbi, sizeof(mbi)) == 0) return false;
        if (mbi.State != MEM_COMMIT) return false;
        if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
        return true;
    };
#else
    auto readable = [](const void* p) { return p != nullptr; };
#endif
    if (outBase) *outBase = 0;
    if (outSize) *outSize = 0;
    if (outName) *outName = nullptr;
    soinfo* si = solist_get_head();
    // Bound the walk: the solist is short (a handful of guest libraries), and
    // the bound keeps a corrupt `next` pointer from spinning forever inside
    // an exception handler.
    for (int i = 0; i < 64 && si != nullptr; ++i) {
        if (!readable(&si->base) || !readable(&si->size) || !readable(&si->next)) break;
        if (si->base != 0 && si->size != 0 && addr >= si->base && addr - si->base < si->size) {
            const char* name = si->get_soname();
            if (name != nullptr && !readable(name)) name = nullptr;
            if (outBase) *outBase = si->base;
            if (outSize) *outSize = si->size;
            if (outName) *outName = name;
            return 1;
        }
        si = si->next;
    }
    return 0;
}

void linker::relocate(void *handle, const std::unordered_map<std::string, void *> &symbols) {
    auto soinfo = soinfo_from_handle(handle);
    soinfo->add_symbols(symbols);
}

extern "C" void __loader_assert(const char* file, int line, const char* msg) {
    fprintf(stderr, "linker assert failed at %s:%i: %s\n", file, line, msg);
    abort();
}

extern int do_dlclose(void* handle);

int linker::dlclose_unlocked(void* handle) {
    return do_dlclose(handle);
}