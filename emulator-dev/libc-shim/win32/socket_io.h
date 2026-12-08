// ARGENT (2026-12-04): the socket-aware read/write path.
//
// bionic lets the guest read a socket with read()/write() - a socket is
// just a file descriptor there, and libminecraftpe.so imports read() and
// ioctl() next to recvfrom()/recvmsg().  The Windows CRT only understands
// file handles: ReadFile() on a Winsock socket fails with
// ERROR_INVALID_HANDLE, so a guest that reads its UDP socket with read()
// never sees a byte.
//
// That is exactly what the multiplayer transport does.  The guest sends its
// 10 byte service probes with sendto() and then asks
// ioctl(fd, FIONREAD, &pending) how much is waiting before it reads the
// datagram.  With FIONREAD answered by ENOTTY and read() answered by the
// CRT, the guest never learns that the peers answered and the connection
// ends in "Multiplayer Connection Failed".
//
// So the file layer has to hand socket descriptors to the socket layer.
// These helpers live in net.cpp, which owns the Winsock side.
#pragma once

#include <cstddef>
#include <cstdint>

namespace shim::win32 {

// True when `fd` is a guest descriptor backed by a Winsock socket.
bool guest_fd_is_socket(int fd);

// read()/write() on a socket, in the guest's error convention.
intptr_t guest_socket_read(int fd, void* data, size_t size);
intptr_t guest_socket_write(int fd, const void* data, size_t size);

// ioctl(FIONREAD) on a socket: how many bytes are waiting to be read.
int guest_socket_pending(int fd, unsigned long* pending);

} // namespace shim::win32
