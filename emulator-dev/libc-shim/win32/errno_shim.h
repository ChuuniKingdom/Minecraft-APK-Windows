#pragma once

// T5d9a (2026-11-30): errno numbering translation.
//
// The guest is a Linux (bionic) program and the host is Windows. The two
// errno numberings only agree up to EAGAIN (11); from EDEADLK on they
// differ. Measured on the build toolchain (MSYS2 clang64 / MinGW-w64):
//
//     Linux (guest)   Windows (host)
//     ETIMEDOUT 110   ETIMEDOUT  138
//     ENOSYS     38   ENOSYS      40
//     EILSEQ     84   EILSEQ      42
//     EDEADLK    35   EDEADLK     36
//     ELOOP      40   ELOOP      114
//     ENOTSOCK   88   ENOTSOCK   128
//     ECONNREFUSED 111 ECONNREFUSED 107
//     ...
//
// A host error code that is handed to the guest untranslated is therefore
// not recognised as what it is. The guest's libc++ compares the result of
// pthread_cond_timedwait() against ETIMEDOUT (110 on Linux) and throws when
// it does not match, so a completely normal timeout used to abort the game
// with
//
//     std::__ndk1::system_error: condition_variable timed_wait failed: timed out
//
// The tables below mirror libc-shim/src/errno.cpp (the Linux side of the
// shim). The host side uses the toolchain's symbolic names, so the code stays
// correct whatever numbering the Windows headers happen to use.

namespace shim::win32::guest_errno {

// The guest's own errno cell.
//
// The guest is a Linux program, so its errno has to carry Linux's numbering
// and its value has to survive the host's own libc calls. MinGW's errno
// satisfies neither: it is the host CRT's cell, so a failing host call
// (or any host code that touches errno) overwrites the value the guest
// stored, and it carries Windows' numbering.
//
// The cell below is per thread and holds Linux numbers only. Two sides
// reach it:
//   * the guest, through the `__errno` symbol (api_errno in
//     win32/runtime.cpp) - the guest writes Linux numbers into it directly;
//   * the shim itself, because its `errno` is redirected onto it (see
//     win32/guest_errno_cell.h, which is force-included into every
//     translation unit of the shim).
//
// Because the shim's `errno` and the guest's `__errno` are the same cell,
// the shim has to write Linux numbers only. The codes Windows and Linux
// number differently therefore have to go through from_host() below; the
// codes both platforms agree on can be assigned directly.
int* cell();

// Store/read a Linux errno number in the cell.
void set(int guest_value);
int get();

// The host CRT's own errno.
//
// The shim's `errno` is redirected onto the guest's cell (see
// win32/guest_errno_cell.h), so the host's slot is no longer reachable
// through that name. MinGW's <errno.h> defines `errno` as `(*_errno())`,
// so `_errno()` is the host's own per-thread slot.
//
// It has to be read right after the failing host call: any other host call
// (a fprintf, a string operation) may overwrite it.
int host_errno();

// Windows (host) errno -> Linux (guest) errno.
int from_host(int host_value);

// Linux (guest) errno -> Windows (host) errno.
int to_host(int guest_value);

}  // namespace shim::win32::guest_errno
