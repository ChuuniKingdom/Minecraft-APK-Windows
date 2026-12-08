// errno_cell_selftest.cpp
//
// Focus: the guest's errno cell - GitHub issue #11.
//
// The guest's errno is a per-thread cell that carries Linux's numbering
// (libc-shim/win32/errno_shim.{h,cpp}).  The shim's own `errno` is redirected
// onto that cell (win32/guest_errno_cell.h, force-included into every shim
// translation unit) and the guest reaches the very same cell through the
// `__errno` symbol (api_errno in win32/runtime.cpp).
//
// This test drives the production objects:
//   * runtime.cpp.obj    -> shim::get_shimmed_symbols(), i.e. the table the
//                           guest's dynamic linker resolves `__errno` from;
//   * errno_shim.cpp.obj -> the cell and the host<->guest numbering tables.
//
// The other symbol groups of the shim are stubbed out: this test is about the
// errno path only, and linking the whole shim would drag in the file, socket
// and locale code.
//
// Build (from emulator-dev):
//   /c/msys64/clang64/bin/clang++ -std=c++17 \
//       -I libc-shim/include -I libc-shim/win32 \
//       tools/errno_cell_selftest.cpp \
//       build-stage5/libc-shim/liblibc-shim.a \
//       -o build-stage5/errno_cell_selftest.exe
// Run:
//   PATH=/c/msys64/clang64/bin:$PATH ./build-stage5/errno_cell_selftest.exe
// Expected output: ERRNO_CELL_SELFTEST_OK
//
// The test file includes guest_errno_cell.h first, exactly like every shim
// translation unit does through the force-include, so `errno` below is the
// guest's cell and not the host CRT's slot.

// The redirect has to come first: it includes <cerrno> itself and then turns
// `errno` into the guest cell.
#include "guest_errno_cell.h"

#include "abi.h"

#include <cstdio>
#include <cstring>
#include <thread>

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const char* what) {
    ++g_checks;
    if (condition) {
        printf("ok   - %s\n", what);
    } else {
        ++g_failures;
        printf("FAIL - %s\n", what);
    }
    // The output is flushed after every check: a regression that writes past
    // a buffer can take the process down before a buffered stdout is flushed.
    fflush(stdout);
}

// The `__errno` entry point.  The guest jumps to it through the SysV ABI, so
// the pointer is taken with the same attribute the shim declares it with.
using ErrnoFn = int* (SHIM_SYSV *)();

// The table the guest's dynamic linker resolves `__errno` from.
ErrnoFn resolveGuestErrno() {
    for (const shim::shimmed_symbol& symbol : shim::get_shimmed_symbols()) {
        if (symbol.name != nullptr && std::strcmp(symbol.name, "__errno") == 0)
            return reinterpret_cast<ErrnoFn>(symbol.value);
    }
    return nullptr;
}

// MinGW's strerror hands out a pointer into a static buffer, so the text has
// to be copied before the next call overwrites it.
void copyMessage(char* out, size_t size, int code) {
    const char* text = strerror(code);
    std::strncpy(out, text, size - 1);
    out[size - 1] = '\0';
}

}  // namespace

// The other symbol groups of the shim are not part of this test.  They are
// stubbed so that the production runtime.cpp.obj links without the rest of
// the shim.
namespace shim::win32 {
void add_thread_symbols(std::vector<shimmed_symbol>&) {}
void add_guest_tls_symbols(std::vector<shimmed_symbol>&) {}
void add_sync_symbols(std::vector<shimmed_symbol>&) {}
void add_time_symbols(std::vector<shimmed_symbol>&) {}
void add_file_symbols(std::vector<shimmed_symbol>&) {}
void add_math_symbols(std::vector<shimmed_symbol>&) {}
void add_misc_symbols(std::vector<shimmed_symbol>&) {}
void add_sysprop_symbols(std::vector<shimmed_symbol>&) {}
void add_fortify_symbols(std::vector<shimmed_symbol>&) {}
void add_stdio_symbols(std::vector<shimmed_symbol>&) {}
void add_process_stdio_symbols(std::vector<shimmed_symbol>&) {}
void add_pthread_extra_symbols(std::vector<shimmed_symbol>&) {}
void add_mman_symbols(std::vector<shimmed_symbol>&) {}
void add_dirent_symbols(std::vector<shimmed_symbol>&) {}
void add_net_symbols(std::vector<shimmed_symbol>&) {}
void add_extras_symbols(std::vector<shimmed_symbol>&) {}
void add_locale_symbols(std::vector<shimmed_symbol>&) {}
void add_wide_symbols(std::vector<shimmed_symbol>&) {}
void add_zlib_symbols(std::vector<shimmed_symbol>&) {}
void add_syscalls_symbols(std::vector<shimmed_symbol>&) {}
void add_tail_symbols(std::vector<shimmed_symbol>&) {}
bool free_routed(void*) { return false; }
bool realloc_routed(void**, size_t) { return false; }
}  // namespace shim::win32

int main() {
    namespace ge = shim::win32::guest_errno;

    // --- A. the registration the guest resolves -----------------------------

    const ErrnoFn guestErrno = resolveGuestErrno();
    check(guestErrno != nullptr, "the shim registers the guest's __errno");
    if (guestErrno == nullptr) {
        printf("%d/%d checks passed\n", g_checks - g_failures, g_checks);
        return 1;
    }

    int* cell = guestErrno();
    check(cell != nullptr, "__errno returns a cell");
    check(cell == ge::cell(), "__errno returns the guest's cell");
    check(cell != _errno(), "the guest's cell is not the host CRT's errno slot");
    check(ge::get() == *cell, "the cell and the guest's read agree");

    // --- B. what the guest reads --------------------------------------------
    //
    // The shim writes a Linux errno number through its redirected `errno`; the
    // guest reads it through the pointer __errno handed out.  This is the
    // whole point of the cell: the value the guest sees is the value the shim
    // stored, and it carries Linux's numbering.

    errno = 110;  // ETIMEDOUT on Linux
    check(*cell == 110, "the guest reads the Linux errno the shim stored");
    errno = 38;  // ENOSYS on Linux
    check(*cell == 38, "the guest reads ENOSYS as 38");
    errno = 84;  // EILSEQ on Linux
    check(*cell == 84, "the guest reads EILSEQ as 84");
    errno = 0;
    check(*cell == 0, "errno 0 survives as 0");

    // The cell is per thread: bionic's errno is a thread local, and the guest
    // runs on many threads.
    errno = 110;
    int workerValue = -1;
    std::thread worker([&] {
        errno = 22;  // EINVAL on Linux
        workerValue = *guestErrno();
    });
    worker.join();
    check(workerValue == 22, "another thread has its own errno cell");
    check(*cell == 110, "the other thread's errno did not leak into this one");

    // --- C. the numbering is Linux's, not the host's -------------------------

    check(ETIMEDOUT != 110, "the host and the guest number ETIMEDOUT differently");
    check(ge::from_host(ETIMEDOUT) == 110,
          "the host's ETIMEDOUT becomes Linux's 110");
    check(ge::to_host(110) == ETIMEDOUT,
          "Linux's 110 maps back to the host's ETIMEDOUT");
    check(ge::to_host(0) == 0, "no error stays no error");
    check(ge::from_host(0) == 0, "no error stays no error");

    // --- D. strerror has to be given a host number (issue #11, gap 1) -------
    //
    // MinGW's strerror returns a pointer into a static buffer, so every
    // message is copied out before the next call overwrites it.

    errno = 110;
    char direct[128];
    char converted[128];
    char hostEtimedout[128];
    copyMessage(direct, sizeof(direct), errno);
    copyMessage(converted, sizeof(converted), ge::to_host(errno));
    copyMessage(hostEtimedout, sizeof(hostEtimedout), ETIMEDOUT);
    printf("     strerror(110) = \"%s\"\n", direct);
    printf("     strerror(to_host(110)) = \"%s\"\n", converted);
    check(std::strcmp(direct, converted) != 0,
          "a Linux errno number makes the host's strerror report the wrong error");
    check(std::strcmp(converted, hostEtimedout) == 0,
          "the converted errno gives the host's own ETIMEDOUT message");

    errno = 38;  // ENOSYS on Linux
    copyMessage(direct, sizeof(direct), errno);
    copyMessage(converted, sizeof(converted), ge::to_host(errno));
    printf("     strerror(38) = \"%s\"\n", direct);
    printf("     strerror(to_host(38)) = \"%s\"\n", converted);
    check(std::strcmp(direct, converted) != 0,
          "ENOSYS also gets the wrong message without the conversion");

    errno = 84;  // EILSEQ on Linux
    copyMessage(direct, sizeof(direct), errno);
    copyMessage(converted, sizeof(converted), ge::to_host(errno));
    printf("     strerror(84) = \"%s\"\n", direct);
    printf("     strerror(to_host(84)) = \"%s\"\n", converted);
    check(std::strcmp(direct, converted) != 0,
          "EILSEQ also gets the wrong message without the conversion");

    // How many of the numbers the guest uses actually change their message
    // when the number is translated first.  The host's table is indexed by the
    // host's numbering, so a Linux number lands on a different entry.
    const int guestCodes[] = {0, 1, 2, 4, 5, 9, 11, 12, 13, 14, 16, 22, 24, 32, 33,
                               34, 35, 36, 37, 38, 39, 40, 42, 75, 84, 88, 95, 98,
                               104, 110, 111, 113, 115, 125, 130, 131};
    const int guestCodeCount = (int)(sizeof(guestCodes) / sizeof(guestCodes[0]));
    int changed = 0;
    for (int i = 0; i < guestCodeCount; ++i) {
        char raw[128];
        char mapped[128];
        copyMessage(raw, sizeof(raw), guestCodes[i]);
        copyMessage(mapped, sizeof(mapped), ge::to_host(guestCodes[i]));
        if (std::strcmp(raw, mapped) != 0)
            ++changed;
    }
    printf("     %d of %d Linux numbers change their message without the conversion\n",
           changed, guestCodeCount);
    check(changed * 2 > guestCodeCount,
          "more than half of the guest's errno numbers need the conversion");

    errno = 0;
    copyMessage(direct, sizeof(direct), errno);
    copyMessage(converted, sizeof(converted), ge::to_host(errno));
    check(std::strcmp(direct, converted) == 0,
          "no error still reads as the host's 'no error'");
    check(std::strcmp(converted, "Invalid argument") != 0,
          "no error is not turned into an error message");

    // --- E. divergence risk 1: the force-include vs the host CRT ------------
    //
    // Inside a shim translation unit `errno` is the guest's cell, so a failing
    // host call does not update it.  The shim has to read
    // ge::host_errno() to see what the host reported.

    *_errno() = 0;
    errno = 110;
    FILE* missing = std::fopen("no/such/file/errno-cell-selftest", "rb");
    check(missing == nullptr, "the failing host call failed as expected");
    check(ge::host_errno() != 0, "the host CRT recorded its own errno");
    check(*cell == 110, "the failing host call did not touch the guest's cell");

    // --- F. divergence risk 2: the cell and the return value ----------------
    //
    // Nothing clears the cell when a later call succeeds, so the guest can
    // read an errno that belongs to an earlier failure.

    errno = 110;
    FILE* good = std::fopen(__FILE__, "rb");
    check(good != nullptr, "a succeeding host call still works");
    if (good != nullptr)
        std::fclose(good);
    check(*cell == 110, "the guest's cell keeps the old value after a success");

    printf("%d/%d checks passed\n", g_checks - g_failures, g_checks);
    if (g_failures == 0)
        printf("ERRNO_CELL_SELFTEST_OK\n");
    return g_failures == 0 ? 0 : 1;
}
