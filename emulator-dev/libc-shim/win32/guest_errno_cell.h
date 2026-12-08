#pragma once

// Force-included into every translation unit of the Windows libc shim
// (see emulator-dev/libc-shim/CMakeLists.txt).
//
// The shim implements the guest's libc on top of the Windows CRT, so its
// `errno` has to be the guest's errno: a per-thread cell that carries
// Linux's numbering. MinGW's errno is neither. It is the host CRT's cell,
// so a failing host call - or any host code that touches errno - overwrites
// the value the guest stored, and it carries Windows' numbering, which the
// guest does not recognise.
//
// The redirect below turns `errno` into an ordinary int lvalue that refers
// to the guest's cell, so every use in the shim (assignment, read, the
// address of it, ++/--) keeps working unchanged. The guest reaches the very
// same cell through the `__errno` symbol (api_errno in win32/runtime.cpp).
//
// The order matters: <cerrno> has to come first, because it is what defines
// the host's errno constants and the original `errno` macro. Both <cerrno>
// and <errno.h> are guarded, so the shim's own includes of them further down
// are no-ops and cannot redefine the macro behind our back.

#include <cerrno>

#include "errno_shim.h"

#undef errno
#define errno (*::shim::win32::guest_errno::cell())

// The shim assigns the guest's errno with the host's symbolic names for the
// codes that Windows and Linux number the same way. Linux's numbers are
// spelled out here so that a toolchain where one of them differs breaks the
// build instead of silently handing the guest the wrong code.
//
// The codes the two platforms number differently (EILSEQ 42/84, ETIMEDOUT
// 138/110, ENOSYS 40/38, ENAMETOOLONG 38/36, ENOLCK 39/37, ENOTEMPTY 41/39,
// EDEADLK 36/35, ELOOP 114/40, ENOTSOCK 128/88, ECONNREFUSED 107/111,
// EOWNERDEAD 133/130, ENOTRECOVERABLE 127/131, ETXTBSY 139/26) must never be
// assigned directly: they have to go through guest_errno::from_host().

static_assert(EPERM == 1, "EPERM must carry Linux's number");
static_assert(ENOENT == 2, "ENOENT must carry Linux's number");
static_assert(ESRCH == 3, "ESRCH must carry Linux's number");
static_assert(EINTR == 4, "EINTR must carry Linux's number");
static_assert(EIO == 5, "EIO must carry Linux's number");
static_assert(ENXIO == 6, "ENXIO must carry Linux's number");
static_assert(E2BIG == 7, "E2BIG must carry Linux's number");
static_assert(ENOEXEC == 8, "ENOEXEC must carry Linux's number");
static_assert(EBADF == 9, "EBADF must carry Linux's number");
static_assert(ECHILD == 10, "ECHILD must carry Linux's number");
static_assert(EAGAIN == 11, "EAGAIN must carry Linux's number");
static_assert(ENOMEM == 12, "ENOMEM must carry Linux's number");
static_assert(EACCES == 13, "EACCES must carry Linux's number");
static_assert(EFAULT == 14, "EFAULT must carry Linux's number");
static_assert(EBUSY == 16, "EBUSY must carry Linux's number");
static_assert(EEXIST == 17, "EEXIST must carry Linux's number");
static_assert(EXDEV == 18, "EXDEV must carry Linux's number");
static_assert(ENODEV == 19, "ENODEV must carry Linux's number");
static_assert(ENOTDIR == 20, "ENOTDIR must carry Linux's number");
static_assert(EISDIR == 21, "EISDIR must carry Linux's number");
static_assert(EINVAL == 22, "EINVAL must carry Linux's number");
static_assert(ENFILE == 23, "ENFILE must carry Linux's number");
static_assert(EMFILE == 24, "EMFILE must carry Linux's number");
static_assert(ENOTTY == 25, "ENOTTY must carry Linux's number");
static_assert(EFBIG == 27, "EFBIG must carry Linux's number");
static_assert(ENOSPC == 28, "ENOSPC must carry Linux's number");
static_assert(ESPIPE == 29, "ESPIPE must carry Linux's number");
static_assert(EROFS == 30, "EROFS must carry Linux's number");
static_assert(EMLINK == 31, "EMLINK must carry Linux's number");
static_assert(EPIPE == 32, "EPIPE must carry Linux's number");
static_assert(EDOM == 33, "EDOM must carry Linux's number");
static_assert(ERANGE == 34, "ERANGE must carry Linux's number");
