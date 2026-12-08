#pragma once

#include <libc_shim.h>

// Android x86_64 code uses the System V AMD64 ABI. Every fixed-argument
// function whose address is published to the linker must use this attribute;
// merely casting a normal Win64 function pointer is not a valid bridge.
#if defined(_WIN32) && defined(__x86_64__)
#define SHIM_SYSV __attribute__((sysv_abi))
#else
#define SHIM_SYSV
#endif

namespace shim::win32 {
void add_thread_symbols(std::vector<shimmed_symbol>& list);
// T5d9a: the guest's emulated-TLS entry point.
void add_emutls_symbols(std::vector<shimmed_symbol>& list);
// T5d9a: the guest's thread-pointer surface (__get_tls / arch_prctl) plus
// the emulated-TLS entry point, registered together with the FS base repair.
void add_guest_tls_symbols(std::vector<shimmed_symbol>& list);
void add_sync_symbols(std::vector<shimmed_symbol>& list);
void add_time_symbols(std::vector<shimmed_symbol>& list);
void add_file_symbols(std::vector<shimmed_symbol>& list);
// Stage 4 (GAMMA) additions:
void add_math_symbols(std::vector<shimmed_symbol>& list);
void add_misc_symbols(std::vector<shimmed_symbol>& list);
void add_fortify_symbols(std::vector<shimmed_symbol>& list);
void add_stdio_symbols(std::vector<shimmed_symbol>& list);
// CODEX-7C3A: process-backed stdio streams (popen/pclose).
void add_process_stdio_symbols(std::vector<shimmed_symbol>& list);
// Stage 4.5 (T81bd): libz.so SysV shims (guest z_stream translation). Registered
// per-name by HybrisUtils::loadLibraryOS rather than into the libc.so table.
void add_zlib_symbols(std::vector<shimmed_symbol>& list);
void* lookup_zlib_symbol(const char* name);
void add_pthread_extra_symbols(std::vector<shimmed_symbol>& list);
void add_mman_symbols(std::vector<shimmed_symbol>& list);
void add_dirent_symbols(std::vector<shimmed_symbol>& list);
void add_net_symbols(std::vector<shimmed_symbol>& list);
// Stage 4 tail (GAMMA): setjmp/longjmp, epoll_wait, mbsrtowcs.
void add_extras_symbols(std::vector<shimmed_symbol>& list);
// SIGMA: C/C.UTF-8 locale and *_l imports used by libc++_shared.so.
void add_locale_symbols(std::vector<shimmed_symbol>& list);
// SIGMA: non-stdio 32-bit wchar/UTF-8/wide numeric imports.
void add_wide_symbols(std::vector<shimmed_symbol>& list);
// ALPHA (Stage 5): the guest's epoll family (Windows has no epoll, so the
// registry lives in win32/syscalls.cpp).
void add_syscalls_symbols(std::vector<shimmed_symbol>& list);
// ALPHA (Stage 5): the guest's view of a descriptor's status flags. The
// Windows CRT's flag word uses different values than Linux's, so fcntl()
// cannot read it back; the guest's values are tracked here instead.
void note_guest_fd_flags(int fd, int linux_flags);
int guest_fd_flags(int fd);
void forget_guest_fd_flags(int fd);
// SIGMA: remaining fixed file/process symbols.
void add_tail_symbols(std::vector<shimmed_symbol>& list);
// HELIX: the guest's Android system-property surface
// (__system_property_read / __system_property_foreach), which libpairipcore.so
// imports and the win32 shim did not provide.
void add_sysprop_symbols(std::vector<shimmed_symbol>& list);
// Where __android_log_* text goes (default: stderr + OutputDebugString).
void set_android_log_sink(void (*sink)(int priority, const char* tag, const char* text));
// free()/realloc() must route pointers produced by memalign/posix_memalign
// to the aligned allocator. Returns true when the pointer was handled here.
bool free_routed(void* pointer);
bool realloc_routed(void** pointer, size_t size);
// Host-side hook installation: route libdl through the ported linker.
void set_libc_dl_hooks(void* dlopen, void* dlsym, void* dlclose, void* dlerror,
                       void* dl_iterate_phdr);
}
