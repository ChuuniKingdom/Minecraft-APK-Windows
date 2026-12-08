// sys/socket.h for the Windows build of the mcpelauncher ELF linker.
// The only consumer in this build is async_safe_log's logd path, which is
// meaningless on Windows (there is no /dev/socket/logdw): socket() and
// connect() fail with EAFNOSUPPORT and async_safe logging falls back to
// writev on stderr, exactly like when the socket is absent on Android.
#pragma once

#ifndef _WIN32
#error "this stub is Windows-only"
#endif

// struct sockaddr / socklen_t come from the winport shim (force-included).
#include "../../winport_shim.h"

#ifdef __cplusplus
extern "C" {
#endif

int wp_socket(int domain, int type, int protocol);
int wp_connect(int fd, const struct sockaddr* addr, socklen_t len);

#ifdef __cplusplus
}
#endif

// Values mirror Linux x86_64; since the calls always fail here, only
// SOCK_DGRAM/SOCK_CLOEXEC/SOCK_NONBLOCK bit presence matters to callers.
#define AF_UNIX        1
#define PF_UNIX        AF_UNIX
#define SOCK_STREAM    1
#define SOCK_DGRAM     2
#define SOCK_CLOEXEC   0x80000
#define SOCK_NONBLOCK  0x800

#define socket  wp_socket
#define connect wp_connect
