#include <mcpelauncher/linker.h>

#include "../bionic/linker/linker_soinfo.h"
#include "../bionic/linker/linker_debug.h"
#include <cstdlib>

void solist_init();
soinfo* soinfo_from_handle(void* handle);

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