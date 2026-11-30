// libc-shim: Windows <poll.h> shim (T81bd 2026-11-29)
//
// clang64 (mingw-w64) ships no <poll.h> / <sys/poll.h>, but the Android guest
// sources use poll() with Linux flag numbering (ALooper event flags are
// numerically identical to Linux poll flags: INPUT=1, OUTPUT=4, ERROR=8).
// This shim maps to/from WSAPoll constants per call.
//
// Notes:
// - WSAPoll only works on real sockets.  A CRT fd -- e.g. the guest's
//   native_app_glue command pipe -- makes the whole WSAPoll() call fail with
//   WSAENOTSOCK, so sockets and pipes have to be polled separately.
// - The caller's .events field is left untouched (scratch copy).
//
// CINDER 2026-12-01: non-socket fds are no longer reported as "never ready".
// Before this change a CRT pipe was silently invisible to poll(), so the
// guest's native_app_glue command pipe never became readable and every
// android_app_set_activity_state() call timed out after 2 s.
//
//   guest native_app_glue -> pipe() -> api_pipe() -> _pipe() -> CRT fd
//   FakeLooper::pollAll  -> this poll() -> WSAPoll() -> WSAENOTSOCK -> ret 0
//   => the ALooper callback never runs => cmd 11 is never dispatched
//      => "android_app_set_activity_state timed out waiting for cmd 11"
//
// Root cause, disassembly and the regression test are in
// AGENT-COMMS/messages/20261201-CINDER-CMD11-ROOTCAUSE.md
// (emulator-dev/cinder-workspace/polltest/polltest2.cpp).
#ifndef LIBC_SHIM_WIN_POLL_H
#define LIBC_SHIM_WIN_POLL_H

#ifdef _WIN32

#include <winsock2.h>
#include <windows.h>
#include <io.h>
#include <vector>

typedef unsigned long nfds_t;

// True when the descriptor refers to a socket.
//
// Two flavours of descriptor reach this shim:
//   * a raw SOCKET handle (struct pollfd::fd is a SOCKET in winsock2.h) --
//     used by mcpelauncher-client/src/jni/lib_http_client_websocket.cpp
//   * a CRT fd number -- used by the guest, e.g. the native_app_glue command
//     pipe created through api_pipe()/_pipe()
// A raw SOCKET is not a CRT fd (_get_osfhandle() returns -1 for it) and a CRT
// fd number is not a kernel handle (getsockopt() fails with WSAENOTSOCK), so
// both are probed.
static inline bool pollshim_is_socket(SOCKET fd) {
    int type = 0;
    int length = sizeof(type);
    if(getsockopt(fd, SOL_SOCKET, SO_TYPE, reinterpret_cast<char *>(&type), &length) == 0)
        return true; // raw SOCKET
    intptr_t handle = _get_osfhandle(static_cast<int>(fd));
    if(handle == -1)
        return false;
    type = 0;
    length = sizeof(type);
    return getsockopt(static_cast<SOCKET>(handle), SOL_SOCKET, SO_TYPE,
                      reinterpret_cast<char *>(&type), &length) == 0;
}

// Readiness probe for a non-socket descriptor.
//    1 -> POLLIN (data available)
//    0 -> the pipe is empty
//   -1 -> POLLHUP (write end closed / broken pipe)
//    2 -> not a pipe at all (the handle is not a named/anonymous pipe)
//
// NOTE: WaitForSingleObject() on an anonymous pipe's read handle returns
// WAIT_OBJECT_0 even when the pipe is empty, so it can detect neither
// readiness nor HUP.  PeekNamedPipe() is the reliable probe; see
// emulator-dev/cinder-workspace/polltest/probeclass.cpp.
static inline int pollshim_probe_pipe(SOCKET fd, short events) {
    intptr_t handle = _get_osfhandle(static_cast<int>(fd));
    if(handle == -1)
        return 2;
    HANDLE h = reinterpret_cast<HANDLE>(handle);
    DWORD avail = 0;
    if(PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr)) {
        if(avail > 0)
            return (events & 0x1) ? 1 : 0;
        return 0;
    }
    if(GetLastError() == ERROR_BROKEN_PIPE)
        return -1;
    return 2;
}

static int poll(struct pollfd *fds, nfds_t nfds, int timeout) {
    if(nfds == 0)
        return 0;

    std::vector<nfds_t> socketIdx;
    std::vector<nfds_t> pipeIdx;
    std::vector<WSAPOLLFD> scratch;
    for(nfds_t i = 0; i < nfds; i++) {
        if(pollshim_is_socket(fds[i].fd)) {
            socketIdx.push_back(i);
            WSAPOLLFD s {};
            s.fd = fds[i].fd;
            short e = 0;
            if(fds[i].events & 0x1) e |= POLLIN | POLLRDNORM;
            if(fds[i].events & 0x4) e |= POLLOUT | POLLWRNORM;
            if(fds[i].events & 0x8) e |= POLLERR;
            s.events = e;
            s.revents = 0;
            scratch.push_back(s);
        } else {
            pipeIdx.push_back(i);
        }
    }

    for(nfds_t i = 0; i < nfds; i++)
        fds[i].revents = 0;

    int ready = 0;

    // --- sockets -------------------------------------------------------------
    if(!scratch.empty()) {
        int ret = WSAPoll(scratch.data(), (ULONG) scratch.size(), timeout);
        if(ret != SOCKET_ERROR) {
            for(size_t k = 0; k < scratch.size(); k++) {
                nfds_t i = socketIdx[k];
                short r = scratch[k].revents, m = 0;
                if(r & (POLLIN | POLLRDNORM | POLLRDBAND | POLLPRI)) m |= 0x1;
                if(r & (POLLOUT | POLLWRNORM | POLLWRBAND)) m |= 0x4;
                if(r & (POLLERR | POLLHUP)) m |= 0x8;
                if(r & POLLNVAL) m |= 0x10;
                fds[i].revents = m;
                if(m)
                    ready++;
            }
        }
    }

    // --- pipes and other non-socket descriptors ------------------------------
    // FakeLooper::pollAll() always uses timeout 0, so an immediate probe is
    // exactly what the caller needs.  With a positive timeout and no socket in
    // the set the call honours the delay before probing, so a caller that
    // polls a pipe does not spin.
    if(!pipeIdx.empty()) {
        if(timeout > 0 && scratch.empty())
            Sleep(static_cast<DWORD>(timeout));
        for(nfds_t i : pipeIdx) {
            int probe = pollshim_probe_pipe(fds[i].fd, fds[i].events);
            if(probe == 1) {
                fds[i].revents = 0x1; // POLLIN
                ready++;
            } else if(probe == -1) {
                fds[i].revents = 0x10; // POLLHUP
                ready++;
            }
            // probe == 2 (not a pipe) keeps the behaviour of the original shim:
            // report no events.  The guest-side api_poll() in
            // libc-shim/win32/net.cpp instead treats non-socket fds as always
            // readable; that heuristic is deliberately not copied here so the
            // host-side shim cannot introduce a permanently "ready" fd.
        }
    }

    return ready;
}

#endif // _WIN32

#endif // LIBC_SHIM_WIN_POLL_H
