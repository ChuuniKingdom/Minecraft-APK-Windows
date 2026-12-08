cmake_minimum_required (VERSION 2.6...4.0.0)

project(libc-shim LANGUAGES C CXX)

# The Windows runtime is being brought up incrementally. These sources form the
# SysV-to-Win64 ABI boundary; exporting unannotated MinGW functions would corrupt
# guest calls. Non-Windows builds retain the complete upstream implementation.
if(WIN32)
    # win32/errno_shim.cpp carries the host<->guest errno numbering tables.
    # It has to be in this list: net.cpp / pthreadx.cpp / sync.cpp / threads.cpp
    # call guest_errno::from_host(), and without this translation unit the
    # static library does not resolve the symbol (link error).
    add_library(libc-shim STATIC win32/runtime.cpp win32/threads.cpp win32/sync.cpp win32/errno_shim.cpp win32/time.cpp win32/files.cpp win32/math.cpp win32/misc.cpp win32/fortify.cpp win32/stdio.cpp win32/stdio_process.cpp win32/pthreadx.cpp win32/mman.cpp win32/dirent.cpp win32/net.cpp win32/extras.cpp win32/libz_shim.cpp win32/locale.cpp win32/wide.cpp win32/syscalls.cpp win32/tail.cpp win32/guest_tcb.cpp win32/emutls.cpp win32/sysprop_win32.cpp win32/dev_random.cpp)
    # strtold_l/wcstold must return a guest SysV 80-bit long double through x87 ST(0).
    set_source_files_properties(win32/locale.cpp win32/wide.cpp PROPERTIES COMPILE_OPTIONS "-mlong-double-80")
    target_include_directories(libc-shim PUBLIC include/)
    # The shim's errno is the guest's errno: a per-thread cell that carries
    # Linux's numbering, which the host CRT's errno cell does not. The
    # redirect needs a header that is processed before every translation
    # unit, so it is force-included (see win32/guest_errno_cell.h).
    target_include_directories(libc-shim PRIVATE win32)
    target_compile_options(libc-shim PRIVATE "-include" "guest_errno_cell.h")
    target_compile_definitions(libc-shim PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(libc-shim PUBLIC pthread)
    target_link_libraries(libc-shim PRIVATE bcrypt ws2_32 z)
else()
    add_library(libc-shim src/common.cpp src/pthreads.cpp src/pthreads.h src/meta.h src/common.h src/semaphore.cpp src/semaphore.h src/network.cpp src/network.h src/dirent.cpp src/dirent.h src/cstdio.cpp src/cstdio.h src/errno.cpp src/errno.h src/ctype_data.h src/ctype_data.cpp src/bionic/strlcpy.cpp src/stat.cpp src/stat.h src/file_misc.cpp src/file_misc.h src/sysconf.cpp src/sysconf.h src/system_properties.cpp src/system_properties.h src/iorewrite.cpp src/iorewrite.h src/statvfs.h src/statvfs.cpp src/sched.h src/sched.cpp)
    target_include_directories(libc-shim PUBLIC include/)
    target_link_libraries(libc-shim PRIVATE logger)
endif()

if(APPLE OR FREEBSD)
    target_link_libraries(libc-shim PRIVATE epoll-shim)
endif()

if(APPLE AND NOT IS_64BIT)
    target_sources(libc-shim PUBLIC src/bionic/arch-x86/setjmp.S src/bionic/setjmp_cookie.c)
    target_compile_definitions(libc-shim PRIVATE USE_BIONIC_SETJMP)
endif()

if(APPLE)
    target_sources(libc-shim PUBLIC src/osx10_10_compat.c)
endif()

include(CheckCXXSourceCompiles)

check_cxx_source_compiles("
    #include <atomic>
    struct A {
        long long a;
        void* wrapper;
        long long b;
    };
    int main() {
        std::atomic<A> a;
        auto a2 = a.load();
        auto a3 = a2;
        a3.wrapper = &a;
        return a.compare_exchange_strong(a2, a3, std::memory_order_relaxed, std::memory_order_relaxed) ? 0 : 1;
    }
" HAVE_ATOMICS_WITHOUT_LIB)

# Link atomic library if needed
if(NOT HAVE_ATOMICS_WITHOUT_LIB)
    target_link_libraries(libc-shim PRIVATE atomic)
endif()
