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

// Windows (host) errno -> Linux (guest) errno.
int from_host(int host_value);

// Linux (guest) errno -> Windows (host) errno.
int to_host(int guest_value);

}  // namespace shim::win32::guest_errno
