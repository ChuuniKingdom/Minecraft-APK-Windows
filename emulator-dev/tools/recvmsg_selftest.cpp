// ARGENT (2026-12-04) — proof that the shim's recvmsg() delivers what the
// guest asks it for.
//
// recvmsg() used to be a hard stub (ENOSYS), and the webrtc / NetherNet
// signalling path of the guest is one of the places that calls it.  The new
// implementation serves it out of recvfrom() with a bounce buffer for
// scattered iovecs and drops the ancillary data (the guest's control readers
// are told the buffer is empty instead of parsing stale bytes).
//
// This probe drives the very same shim entry points the guest's PLT binds to
// (socket / bind / sendto / recvmsg / getsockname), over a loopback UDP pair
// the probe creates through the shim itself, and checks:
//
//   1. a single-iovec recvmsg returns the payload and the sender address
//      (written back into msg_name, with msg_namelen updated),
//   2. control data is reported as empty (msg_controllen = 0) and
//      msg_flags = 0, so the guest's cmsg walker sees a clean buffer,
//   3. a scattered read (2 iovecs, short first buffer) reassembles the
//      datagram across both buffers,
//   4. MSG_PEEK peeks without consuming; the following recvmsg still
//      returns the datagram,
//   5. an empty iovec list is a zero-length read (returns 0),
//   6. more than 16 iovecs is rejected (returns -1),
//   7. a datagram larger than the buffer is truncated to the buffer size
//      (recvfrom() semantics; the rest of the datagram is gone).
//
// IMPORTANT (ABI): every shim entry point is compiled with
// __attribute__((sysv_abi)) (libc-shim/win32/abi.h) because the guest is an
// Android x86_64 ELF.  Such a function takes its arguments in the System V
// registers (rdi, rsi, rdx, rcx), NOT in the Windows registers (rcx, rdx, r8,
// r9), so the function-pointer types below carry the sysv_abi attribute.
//
// Build (from the repository root, after a cmake configure of
// emulator-dev/stage5):
//
//   clang++ -std=c++17 -I emulator-dev/libc-shim/include \
//           -I emulator-dev/libc-shim/win32 \
//           emulator-dev/tools/recvmsg_selftest.cpp \
//           build-stage5/libc-shim/liblibc-shim.a \
//           -lbcrypt -lws2_32 -lz -lpthread \
//           -o build-stage5/recvmsg_selftest.exe
//
// (-lpthread is required: the archive's sync.cpp pulls pthread_cond_broadcast
// from winpthreads. Without it ld.lld stops with undefined symbols.)
//
// Run with msys64\clang64\bin on PATH; prints "RECVMSG_SELFTEST_OK" and
// exits 0 when every check passed.

#include <libc_shim.h>

#include "abi.h"
#include "guest_msg_abi.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

using socket_fn = int (SHIM_SYSV*)(int domain, int type, int protocol);
using bind_fn = int (SHIM_SYSV*)(int fd, const sockaddr* address, uint32_t length);
using sendto_fn = int (SHIM_SYSV*)(int fd, const void* buffer, uint64_t buffer_length, int flags,
                                   const sockaddr* address, uint32_t address_length);
using getsockname_fn = int (SHIM_SYSV*)(int fd, sockaddr* address, uint32_t* length);
using recvmsg_fn = ssize_t (SHIM_SYSV*)(int fd, void* message, int flags);
using close_fn = int (SHIM_SYSV*)(int fd);

int failures = 0;

void check(bool condition, const char* what) {
    fprintf(stderr, "[%s] %s\n", condition ? "PASS" : "FAIL", what);
    if (!condition) failures++;
}

// The same bionic layout the shim's own net.cpp uses (guest_msg_abi.h).
using shim::win32::GuestMsghdr;
using shim::win32::GuestIovec;

}  // namespace

int main() {
    socket_fn shim_socket = nullptr;
    bind_fn shim_bind = nullptr;
    sendto_fn shim_sendto = nullptr;
    getsockname_fn shim_getsockname = nullptr;
    recvmsg_fn shim_recvmsg = nullptr;
    close_fn shim_close = nullptr;
    for (const auto& symbol : shim::get_shimmed_symbols()) {
        if (std::strcmp(symbol.name, "socket") == 0) shim_socket = reinterpret_cast<socket_fn>(symbol.value);
        if (std::strcmp(symbol.name, "bind") == 0) shim_bind = reinterpret_cast<bind_fn>(symbol.value);
        if (std::strcmp(symbol.name, "sendto") == 0) shim_sendto = reinterpret_cast<sendto_fn>(symbol.value);
        if (std::strcmp(symbol.name, "getsockname") == 0) shim_getsockname = reinterpret_cast<getsockname_fn>(symbol.value);
        if (std::strcmp(symbol.name, "recvmsg") == 0) shim_recvmsg = reinterpret_cast<recvmsg_fn>(symbol.value);
        if (std::strcmp(symbol.name, "close") == 0) shim_close = reinterpret_cast<close_fn>(symbol.value);
    }
    check(shim_socket != nullptr, "the shim publishes socket");
    check(shim_bind != nullptr, "the shim publishes bind");
    check(shim_sendto != nullptr, "the shim publishes sendto");
    check(shim_getsockname != nullptr, "the shim publishes getsockname");
    check(shim_recvmsg != nullptr, "the shim publishes recvmsg");
    if (!shim_socket || !shim_bind || !shim_sendto || !shim_getsockname || !shim_recvmsg) {
        fprintf(stderr, "RECVMSG_SELFTEST_FAIL\n");
        return 1;
    }

    // ---- receiver: loopback UDP, port picked by the OS -------------------
    const int rx = shim_socket(AF_INET, SOCK_DGRAM, 0);
    check(rx >= 0, "shim socket() opens a guest fd");
    sockaddr_in rx_address = {};
    rx_address.sin_family = AF_INET;
    rx_address.sin_port = 0;
    rx_address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    check(shim_bind(rx, reinterpret_cast<const sockaddr*>(&rx_address), sizeof(rx_address)) == 0,
          "shim bind() binds the receiver on 127.0.0.1:0");

    uint32_t address_length = sizeof(rx_address);
    check(shim_getsockname(rx, reinterpret_cast<sockaddr*>(&rx_address), &address_length) == 0 &&
              address_length == sizeof(rx_address),
          "shim getsockname() reports the bound address");
    const uint16_t rx_port = ntohs(rx_address.sin_port);
    check(rx_port != 0, "the receiver has a real port");
    fprintf(stderr, "  receiver port = %u\n", rx_port);

    // ---- sender: a second shim socket, to a port the OS picked -----------
    const int tx = shim_socket(AF_INET, SOCK_DGRAM, 0);
    check(tx >= 0, "shim socket() opens the sender fd");
    // An unbound UDP socket has no name yet; getsockname() is only promised
    // after the first send (or an explicit bind), so it is checked there.

    const sockaddr_in rx_target = rx_address;  // network byte order as-is

    // ---- 1. the single-iovec read ---------------------------------------
    static const char kPayload1[] = "ARGENT recvmsg single iovec";
    check(shim_sendto(tx, kPayload1, sizeof(kPayload1) - 1, 0,
                      reinterpret_cast<const sockaddr*>(&rx_target), sizeof(rx_target)) ==
              (int) (sizeof(kPayload1) - 1),
          "shim sendto() queues datagram 1");

    sockaddr_in sender1 = {};
    sender1.sin_family = AF_INET;
    sender1.sin_port = 0x1234;  // garbage the call has to overwrite
    sender1.sin_addr.s_addr = 0;
    char buffer1[256] = {0};
    GuestIovec iov1{buffer1, sizeof(buffer1)};
    GuestMsghdr message1{};
    message1.name = &sender1;
    message1.name_length = sizeof(sender1);
    message1.iov = &iov1;
    message1.iov_length = 1;
    message1.control = nullptr;
    message1.control_length = 0;
    const ssize_t got1 = shim_recvmsg(rx, &message1, 0);
    check(got1 == (ssize_t) (sizeof(kPayload1) - 1), "recvmsg returns the datagram size");
    check(std::memcmp(buffer1, kPayload1, sizeof(kPayload1) - 1) == 0,
          "recvmsg delivers the payload");
    check(message1.name_length == sizeof(sender1), "recvmsg writes the address length back");
    check(sender1.sin_family == AF_INET && sender1.sin_addr.s_addr == htonl(INADDR_LOOPBACK),
          "recvmsg reports the sender as 127.0.0.1");
    sockaddr_in tx_actual = {};
    address_length = sizeof(tx_actual);
    shim_getsockname(tx, reinterpret_cast<sockaddr*>(&tx_actual), &address_length);
    check(sender1.sin_port == tx_actual.sin_port,
          "recvmsg reports the sender's real source port");
    check(message1.control_length == 0, "recvmsg reports an empty control buffer");
    check(message1.flags == 0, "recvmsg reports no message flags");

    // ---- 2. the scattered read ------------------------------------------
    static const char kPayload2[] = "SCATTER";
    check(shim_sendto(tx, kPayload2, sizeof(kPayload2) - 1, 0,
                      reinterpret_cast<const sockaddr*>(&rx_target), sizeof(rx_target)) ==
              (int) (sizeof(kPayload2) - 1),
          "shim sendto() queues datagram 2");
    char head[4] = {0};
    char tail[16] = {0};
    GuestIovec iovs2[2]{{head, sizeof(head)}, {tail, sizeof(tail)}};
    GuestMsghdr message2{};
    message2.iov = iovs2;
    message2.iov_length = 2;
    const ssize_t got2 = shim_recvmsg(rx, &message2, 0);
    check(got2 == (ssize_t) (sizeof(kPayload2) - 1),
          "the scattered read returns the whole datagram");
    check(std::memcmp(head, "SCAT", 4) == 0 && std::memcmp(tail, "TER", 4) == 0,
          "the scattered read reassembles the datagram across the iovecs");

    // ---- 3. MSG_PEEK does not consume -----------------------------------
    static const char kPayload3[] = "PEEK!";
    check(shim_sendto(tx, kPayload3, sizeof(kPayload3) - 1, 0,
                      reinterpret_cast<const sockaddr*>(&rx_target), sizeof(rx_target)) ==
              (int) (sizeof(kPayload3) - 1),
          "shim sendto() queues datagram 3");
    char peek[16] = {0};
    GuestIovec iov3{peek, sizeof(peek)};
    GuestMsghdr message3{};
    message3.iov = &iov3;
    message3.iov_length = 1;
    const ssize_t got_peek = shim_recvmsg(rx, &message3, 0x0002 /* MSG_PEEK */);
    check(got_peek == (ssize_t) (sizeof(kPayload3) - 1) && std::memcmp(peek, kPayload3, got_peek) == 0,
          "MSG_PEEK returns the datagram");
    char consume[16] = {0};
    GuestIovec iov4{consume, sizeof(consume)};
    GuestMsghdr message4{};
    message4.iov = &iov4;
    message4.iov_length = 1;
    const ssize_t got_consume = shim_recvmsg(rx, &message4, 0);
    check(got_consume == got_peek && std::memcmp(consume, kPayload3, got_consume) == 0,
          "the datagram survives the peek and is consumed by the next read");

    // ---- 4. an empty iovec list is a zero-length read --------------------
    GuestMsghdr message5{};
    message5.iov = nullptr;
    message5.iov_length = 0;
    check(shim_recvmsg(rx, &message5, 0) == 0, "an empty iovec list returns 0");

    // ---- 5. more than 16 iovecs is rejected ------------------------------
    GuestIovec many[17]{};
    GuestMsghdr message6{};
    message6.iov = many;
    message6.iov_length = 17;
    check(shim_recvmsg(rx, &message6, 0) == -1, "17 iovecs are rejected");

    // ---- 6. a too-large datagram is truncated ----------------------------
    static const char kPayload4[] = "0123456789ABCDEF";
    check(shim_sendto(tx, kPayload4, sizeof(kPayload4) - 1, 0,
                      reinterpret_cast<const sockaddr*>(&rx_target), sizeof(rx_target)) ==
              (int) (sizeof(kPayload4) - 1),
          "shim sendto() queues datagram 4 (16 bytes)");
    char short_buffer[8] = {0};
    GuestIovec iov7{short_buffer, sizeof(short_buffer)};
    GuestMsghdr message7{};
    message7.iov = &iov7;
    message7.iov_length = 1;
    const ssize_t got7 = shim_recvmsg(rx, &message7, 0);
    fprintf(stderr, "  truncation: got7 = %zd, buffer = \"%.8s\"\n", got7, short_buffer);
    check(got7 == (ssize_t) sizeof(short_buffer) && std::memcmp(short_buffer, kPayload4, 8) == 0,
          "a datagram longer than the buffer is truncated to the buffer size");

    shim_close(rx);
    shim_close(tx);

    fprintf(stderr, failures == 0 ? "RECVMSG_SELFTEST_OK\n" : "RECVMSG_SELFTEST_FAIL (%d)\n",
            failures);
    return failures == 0 ? 0 : 1;
}
