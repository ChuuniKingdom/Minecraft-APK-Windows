// libc-shim: Windows <poll.h> shim (T81bd 2026-11-29)
//
// clang64 (mingw-w64) ships no <poll.h> / <sys/poll.h>, but the Android guest
// sources use poll() with Linux flag numbering (ALooper event flags are
// numerically identical to Linux poll flags: INPUT=1, OUTPUT=4, ERROR=8).
// This shim maps to/from WSAPoll constants per call.
//
// Notes:
// - WSAPoll only works on real sockets. CRT fds report WSAENOTSOCK; we treat
//   them as not-ready so callers never hang (FakeLooper::pollAll uses timeout 0).
// - The caller's .events field is left untouched (scratch copy).
#ifndef LIBC_SHIM_WIN_POLL_H
#define LIBC_SHIM_WIN_POLL_H

#ifdef _WIN32

#include <winsock2.h>
#include <vector>

typedef unsigned long nfds_t;

static int poll(struct pollfd *fds, nfds_t nfds, int timeout) {
    if(nfds == 0)
        return 0;
    std::vector<WSAPOLLFD> scratch(nfds);
    // Linux flags -> WSAPoll flags
    for(nfds_t i = 0; i < nfds; i++) {
        scratch[i].fd = fds[i].fd;
        short e = 0;
        if(fds[i].events & 0x1) e |= POLLIN | POLLRDNORM;
        if(fds[i].events & 0x4) e |= POLLOUT | POLLWRNORM;
        if(fds[i].events & 0x8) e |= POLLERR;
        scratch[i].events = e;
        scratch[i].revents = 0;
    }
    int ret = WSAPoll(scratch.data(), (ULONG) nfds, timeout);
    if(ret == SOCKET_ERROR) {
        // Non-socket fds: poll cannot observe them; report no events.
        for(nfds_t i = 0; i < nfds; i++)
            fds[i].revents = 0;
        return 0;
    }
    // WSAPoll flags -> Linux flags
    for(nfds_t i = 0; i < nfds; i++) {
        short r = scratch[i].revents, m = 0;
        if(r & (POLLIN | POLLRDNORM | POLLRDBAND | POLLPRI)) m |= 0x1;
        if(r & (POLLOUT | POLLWRNORM | POLLWRBAND)) m |= 0x4;
        if(r & (POLLERR | POLLHUP)) m |= 0x8;
        if(r & POLLNVAL) m |= 0x10;
        fds[i].revents = m;
    }
    return ret;
}

#endif // _WIN32

#endif // LIBC_SHIM_WIN_POLL_H
