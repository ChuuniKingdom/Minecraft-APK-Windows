#include "errno_shim.h"

#include <cerrno>

namespace shim::win32::guest_errno {

namespace {

// The guest's errno, one cell per thread. Linux numbers only - the guest
// writes into it directly and the host CRT must never be allowed to
// overwrite it, which is what the host's own errno cell allowed.
thread_local int g_guest_errno = 0;

}  // namespace

int* cell() { return &g_guest_errno; }

void set(int guest_value) { g_guest_errno = guest_value; }

int get() { return g_guest_errno; }

// The host CRT's own errno.
//
// The shim's `errno` is redirected onto the guest's cell (see
// win32/guest_errno_cell.h), so the host's slot is no longer reachable
// through that name. MinGW's <errno.h> defines `errno` as `(*_errno())`,
// so `_errno()` is the host's own per-thread slot.
int host_errno() { return *_errno(); }

// The guest's numbering is Linux's, so the guest's numbers are written out
// here as plain integers. The host's numbering is never written out: the
// host side of every rule uses the toolchain's symbolic name, which keeps
// the table correct on any Windows SDK.
//
// The rules are written as an if-chain rather than a switch, because a
// switch on host symbols would need one case per alias (EAGAIN/EWOULDBLOCK,
// EDEADLK/EDEADLOCK, ENOTSUP/EOPNOTSUPP) and the compiler rejects duplicate
// case values. In an if-chain the first match wins, which is the wanted
// behaviour for the aliases.

int from_host(int host_value) {
    // Zero means "no error" and has to survive the translation unchanged.
    if (host_value == 0) return 0;
    if (host_value == EPERM) return 1;
    if (host_value == ENOENT) return 2;
    if (host_value == ESRCH) return 3;
    if (host_value == EINTR) return 4;
    if (host_value == EIO) return 5;
    if (host_value == ENXIO) return 6;
    if (host_value == E2BIG) return 7;
    if (host_value == ENOEXEC) return 8;
    if (host_value == EBADF) return 9;
    if (host_value == ECHILD) return 10;
    if (host_value == EAGAIN) return 11;    // EWOULDBLOCK is the same code
    if (host_value == ENOMEM) return 12;
    if (host_value == EACCES) return 13;
    if (host_value == EFAULT) return 14;
    if (host_value == EBUSY) return 16;
    if (host_value == EEXIST) return 17;
    if (host_value == EXDEV) return 18;
    if (host_value == ENODEV) return 19;
    if (host_value == ENOTDIR) return 20;
    if (host_value == EISDIR) return 21;
    if (host_value == EINVAL) return 22;
    if (host_value == ENFILE) return 23;
    if (host_value == EMFILE) return 24;
    if (host_value == ENOTTY) return 25;
    if (host_value == ETXTBSY) return 26;
    if (host_value == EFBIG) return 27;
    if (host_value == ENOSPC) return 28;
    if (host_value == ESPIPE) return 29;
    if (host_value == EROFS) return 30;
    if (host_value == EMLINK) return 31;
    if (host_value == EPIPE) return 32;
    if (host_value == EDOM) return 33;
    if (host_value == ERANGE) return 34;
    if (host_value == EDEADLK) return 35;   // EDEADLOCK is the same code
    if (host_value == ENAMETOOLONG) return 36;
    if (host_value == ENOLCK) return 37;
    if (host_value == ENOSYS) return 38;
    if (host_value == ENOTEMPTY) return 39;
    if (host_value == ELOOP) return 40;
    if (host_value == ENOMSG) return 42;
    if (host_value == EIDRM) return 43;
    if (host_value == ENOSTR) return 60;
    if (host_value == ENODATA) return 61;
    if (host_value == ETIME) return 62;
    if (host_value == ENOSR) return 63;
    if (host_value == ENOLINK) return 67;
    if (host_value == EPROTO) return 71;
    if (host_value == EBADMSG) return 74;
    if (host_value == EOVERFLOW) return 75;
    if (host_value == EILSEQ) return 84;
    if (host_value == ENOTSOCK) return 88;
    if (host_value == EDESTADDRREQ) return 89;
    if (host_value == EMSGSIZE) return 90;
    if (host_value == EPROTOTYPE) return 91;
    if (host_value == ENOPROTOOPT) return 92;
    if (host_value == EPROTONOSUPPORT) return 93;
    if (host_value == EOPNOTSUPP) return 95;  // ENOTSUP is the same code
    if (host_value == ENOTSUP) return 95;
    if (host_value == EAFNOSUPPORT) return 97;
    if (host_value == EADDRINUSE) return 98;
    if (host_value == EADDRNOTAVAIL) return 99;
    if (host_value == ENETDOWN) return 100;
    if (host_value == ENETUNREACH) return 101;
    if (host_value == ENETRESET) return 102;
    if (host_value == ECONNABORTED) return 103;
    if (host_value == ECONNRESET) return 104;
    if (host_value == ENOBUFS) return 105;
    if (host_value == EISCONN) return 106;
    if (host_value == ENOTCONN) return 107;
    // ETOOMANYREFS does not exist on Windows, so the host can never report it.
    if (host_value == 109) return 109;
    if (host_value == ETIMEDOUT) return 110;
    if (host_value == ECONNREFUSED) return 111;
    if (host_value == EHOSTUNREACH) return 113;
    if (host_value == EALREADY) return 114;
    if (host_value == EINPROGRESS) return 115;
    // ESTALE does not exist on Windows either.
    if (host_value == 116) return 116;
    if (host_value == ECANCELED) return 125;
    if (host_value == ENOTRECOVERABLE) return 131;
    if (host_value == EOWNERDEAD) return 130;
    // Windows' EWOULDBLOCK is a separate number from EAGAIN, but both mean
    // "try again" for the guest.
    if (host_value == EWOULDBLOCK) return 11;
    // Not a number the guest knows: report it as a generic I/O error
    // instead of leaking a Windows-specific value.
    return 5;  // EIO
}

int to_host(int guest_value) {
    switch (guest_value) {
        // Zero means "no error" and has to survive the translation unchanged,
        // the same way from_host() keeps it. Otherwise strerror(0) would
        // report "Invalid argument" instead of "Success".
        case 0: return 0;
        case 1: return EPERM;
        case 2: return ENOENT;
        case 3: return ESRCH;
        case 4: return EINTR;
        case 5: return EIO;
        case 6: return ENXIO;
        case 7: return E2BIG;
        case 8: return ENOEXEC;
        case 9: return EBADF;
        case 10: return ECHILD;
        case 11: return EAGAIN;
        case 12: return ENOMEM;
        case 13: return EACCES;
        case 14: return EFAULT;
        case 15: return ENODEV;     // ENOTBLK has no Windows counterpart
        case 16: return EBUSY;
        case 17: return EEXIST;
        case 18: return EXDEV;
        case 19: return ENODEV;
        case 20: return ENOTDIR;
        case 21: return EISDIR;
        case 22: return EINVAL;
        case 23: return ENFILE;
        case 24: return EMFILE;
        case 25: return ENOTTY;
        case 26: return ETXTBSY;
        case 27: return EFBIG;
        case 28: return ENOSPC;
        case 29: return ESPIPE;
        case 30: return EROFS;
        case 31: return EMLINK;
        case 32: return EPIPE;
        case 33: return EDOM;
        case 34: return ERANGE;
        case 35: return EDEADLK;
        case 36: return ENAMETOOLONG;
        case 37: return ENOLCK;
        case 38: return ENOSYS;
        case 39: return ENOTEMPTY;
        case 40: return ELOOP;
        case 42: return ENOMSG;
        case 43: return EIDRM;
        // 44..59 (ECHRNG..EBFONT) have no Windows counterpart.
        case 60: return ENOSTR;
        case 61: return ENODATA;
        case 62: return ETIME;
        case 63: return ENOSR;
        case 64: return ENOSYS;     // ENONET
        case 65: return ENOSYS;     // ENOPKG
        case 67: return ENOLINK;
        case 68: return EIO;        // EADV
        case 69: return EIO;        // ESRMNT
        case 70: return EIO;        // ECOMM
        case 71: return EPROTO;
        case 72: return EINVAL;     // EMULTIHOP
        case 73: return EINVAL;     // EDOTDOT
        case 74: return EBADMSG;
        case 75: return EOVERFLOW;
        // 76..83 (ENOTUNIQ..ELIBEXEC) have no Windows counterpart.
        case 84: return EILSEQ;
        case 85: return EINTR;      // ERESTART
        case 86: return EPIPE;      // ESTRPIPE
        case 87: return EAGAIN;     // EUSERS
        case 88: return ENOTSOCK;
        case 89: return EDESTADDRREQ;
        case 90: return EMSGSIZE;
        case 91: return EPROTOTYPE;
        case 92: return ENOPROTOOPT;
        case 93: return EPROTONOSUPPORT;
        case 94: return EOPNOTSUPP; // ESOCKTNOSUPPORT
        case 95: return EOPNOTSUPP;
        case 96: return EAFNOSUPPORT;  // EPFNOSUPPORT
        case 97: return EAFNOSUPPORT;
        case 98: return EADDRINUSE;
        case 99: return EADDRNOTAVAIL;
        case 100: return ENETDOWN;
        case 101: return ENETUNREACH;
        case 102: return ENETRESET;
        case 103: return ECONNABORTED;
        case 104: return ECONNRESET;
        case 105: return ENOBUFS;
        case 106: return EISCONN;
        case 107: return ENOTCONN;
        case 108: return ENOTCONN;  // ESHUTDOWN
        case 109: return ENOBUFS;      // ETOOMANYREFS is not a Windows errno
        case 110: return ETIMEDOUT;
        case 111: return ECONNREFUSED;
        case 112: return EHOSTUNREACH;  // EHOSTDOWN
        case 113: return EHOSTUNREACH;
        case 114: return EALREADY;
        case 115: return EINPROGRESS;
        case 116: return EIO;           // ESTALE is not a Windows errno
        // 117..121 (EUCLEAN..EREMOTEIO) have no Windows counterpart.
        case 122: return ENOSPC;    // EDQUOT
        case 123: return ENODEV;    // ENOMEDIUM
        case 124: return EINVAL;    // EMEDIUMTYPE
        case 125: return ECANCELED;
        // 126..129 (ENOKEY..EKEYREJECTED) have no Windows counterpart.
        case 130: return EOWNERDEAD;
        case 131: return ENOTRECOVERABLE;
        default: return EINVAL;
    }
}

}  // namespace shim::win32::guest_errno
