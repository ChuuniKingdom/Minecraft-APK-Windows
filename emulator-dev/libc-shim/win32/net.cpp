// GAMMA (Stage 4): guest socket API over Winsock2.
// Sockets become CRT fds via _open_osfhandle so guest fd arithmetic (poll,
// select, read/close) stays uniform with file fds. AF_INET/AF_INET6,
// SOCK_STREAM/SOCK_DGRAM constants and sockaddr_in/in6/hostent/addrinfo
// layouts match between Linux and Windows x64, so netdb results pass through
// directly; only recvmsg (control-data packing) is unimplemented.
#include "abi.h"
#include "errno_shim.h"
#include "guest_tcb.h"
#include "wait_trace.h"

#include <cerrno>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <io.h>
#include <fcntl.h>

namespace shim::win32 {
namespace {

// ARGENT (2026-12-01): opt-in socket trace.
//
// The 39% loading stall leaves three guest threads spinning in AFD ioctls
// (NtDeviceIoControlFile) while the process itself has no TCP/UDP endpoint
// at all.  These counters show whether the guest ever asks the port for a
// socket, and which branch of api_poll() it takes.  Off unless
// MCPELAUNCHER_NET_TRACE is set to something other than "0", so the default
// behaviour of the shim is unchanged.
struct NetTrace {
    unsigned long long sockets = 0;
    unsigned long long socket_fail = 0;
    unsigned long long connects = 0;
    unsigned long long connect_fail = 0;
    unsigned long long recvs = 0;
    unsigned long long sends = 0;
    unsigned long long selects = 0;
    unsigned long long binds = 0;
    unsigned long long listens = 0;
    unsigned long long accepts = 0;
    unsigned long long ops = 0;
    unsigned long long polls = 0;
    unsigned long long poll_fds = 0;
    unsigned long long poll_socket_fds = 0;
    unsigned long long poll_nosocket_branch = 0;  // "nothing to wait for"
    unsigned long long poll_ready = 0;

    NetTrace() {
        const char* value = getenv("MCPELAUNCHER_NET_TRACE");
        enabled = value && *value && strcmp(value, "0") != 0;
    }

    ~NetTrace() {
        if (!enabled)
            return;
        fprintf(stderr,
                "[net-trace] socket=%llu (fail=%llu) connect=%llu (fail=%llu) "
                "recv=%llu send=%llu poll=%llu poll_fds=%llu "
                "poll_socket_fds=%llu poll_nosocket_branch=%llu ready=%llu\n",
                sockets, socket_fail, connects, connect_fail, recvs, sends,
                polls, poll_fds, poll_socket_fds, poll_nosocket_branch,
                poll_ready);
        fflush(stderr);
    }

    bool enabled = false;
    unsigned int announced = 0;

    void report() const {
        fprintf(stderr,
                "[net-trace] socket=%llu (fail=%llu) connect=%llu (fail=%llu) "
                "recv=%llu send=%llu poll=%llu poll_fds=%llu "
                "poll_socket_fds=%llu poll_nosocket_branch=%llu ready=%llu\n",
                sockets, socket_fail, connects, connect_fail, recvs, sends,
                polls, poll_fds, poll_socket_fds, poll_nosocket_branch,
                poll_ready);
        fflush(stderr);
    }

    // The client is killed (not shut down) when a run ends, so every entry
    // point announces itself the first time it is used.
    void announce(unsigned int bit, const char* what) {
        if (!enabled || (announced & bit))
            return;
        announced |= bit;
        fprintf(stderr, "[net-trace] first call: %s\n", what);
        fflush(stderr);
    }
};

NetTrace g_net_trace;

std::once_flag g_wsa_once;

void ensure_wsa() {
    std::call_once(g_wsa_once, [] {
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
    });
}

void set_errno_from_wsa(int error) {
    // errno is the guest's errno (see api_errno), so it has to carry the
    // guest's (Linux) numbering. The host's symbolic names are translated
    // instead of being used directly.
    switch (error) {
        case 0: errno = 0; break;
        case WSAEWOULDBLOCK: errno = guest_errno::from_host(EAGAIN); break;
        case WSAECONNREFUSED: errno = guest_errno::from_host(ECONNREFUSED); break;
        case WSAECONNRESET: errno = guest_errno::from_host(ECONNRESET); break;
        case WSAENETUNREACH: errno = guest_errno::from_host(ENETUNREACH); break;
        case WSAETIMEDOUT: errno = guest_errno::from_host(ETIMEDOUT); break;
        case WSAEADDRINUSE: errno = guest_errno::from_host(EADDRINUSE); break;
        case WSAEACCES: errno = guest_errno::from_host(EACCES); break;
        case WSAEMSGSIZE: errno = guest_errno::from_host(EMSGSIZE); break;
        default: errno = guest_errno::from_host(EIO); break;
    }
}

SOCKET socket_of(int fd) {
    intptr_t handle = _get_osfhandle(fd);
    if (handle == -1) return INVALID_SOCKET;
    return static_cast<SOCKET>(handle);
}

int fd_of_socket(SOCKET socket) {
    int fd = _open_osfhandle(static_cast<intptr_t>(socket), _O_RDWR | _O_BINARY | _O_NOINHERIT);
    // ALPHA (Stage 5): a socket behaves like an O_RDWR descriptor to the
    // guest, so record that for fcntl(F_GETFL).
    if (fd >= 0)
        note_guest_fd_flags(fd, 2 /* O_RDWR */);
    return fd;
}

SHIM_SYSV int api_socket(int domain, int type, int protocol) {
    ensure_wsa();
    SOCKET socket = ::socket(domain, type, protocol);
    if (socket == INVALID_SOCKET) {
        if (g_net_trace.enabled) ++g_net_trace.socket_fail;
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    int fd = fd_of_socket(socket);
    if (fd < 0) { closesocket(socket); errno = ENOMEM; return -1; }
    if (g_net_trace.enabled) { ++g_net_trace.sockets; ++g_net_trace.ops; g_net_trace.announce(2u, "socket"); }
    return fd;
}

SHIM_SYSV int api_bind(int fd, const void* address, uint32_t length) {
    ensure_wsa();
    if (g_net_trace.enabled) { ++g_net_trace.binds; ++g_net_trace.ops; g_net_trace.announce(8u, "bind"); }
    if (::bind(socket_of(fd), static_cast<const sockaddr*>(address), length)) {
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    return 0;
}

SHIM_SYSV int api_connect(int fd, const void* address, uint32_t length) {
    ensure_wsa();
    if (g_net_trace.enabled) { ++g_net_trace.connects; ++g_net_trace.ops; g_net_trace.announce(4u, "connect"); }
    if (::connect(socket_of(fd), static_cast<const sockaddr*>(address), length)) {
        if (g_net_trace.enabled) ++g_net_trace.connect_fail;
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    return 0;
}

SHIM_SYSV int api_listen(int fd, int backlog) {
    ensure_wsa();
    if (g_net_trace.enabled) { ++g_net_trace.listens; ++g_net_trace.ops; g_net_trace.announce(16u, "listen"); }
    if (::listen(socket_of(fd), backlog)) {
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    return 0;
}

SHIM_SYSV int api_accept(int fd, void* address, uint32_t* length) {
    ensure_wsa();
    if (g_net_trace.enabled) { ++g_net_trace.accepts; ++g_net_trace.ops; g_net_trace.announce(32u, "accept"); }
    int length_int = length ? static_cast<int>(*length) : 0;
    SOCKET client = ::accept(socket_of(fd), static_cast<sockaddr*>(address),
                             length ? &length_int : nullptr);
    if (client == INVALID_SOCKET) { set_errno_from_wsa(WSAGetLastError()); return -1; }
    if (length) *length = static_cast<uint32_t>(length_int);
    int new_fd = fd_of_socket(client);
    if (new_fd < 0) { closesocket(client); errno = ENOMEM; return -1; }
    return new_fd;
}

SHIM_SYSV int api_shutdown(int fd, int how) {
    ensure_wsa();
    if (::shutdown(socket_of(fd), how)) { set_errno_from_wsa(WSAGetLastError()); return -1; }
    return 0;
}

SHIM_SYSV ssize_t api_recv(int fd, void* buffer, uint64_t length, int flags) {
    ensure_wsa();
    if (g_net_trace.enabled) { ++g_net_trace.recvs; ++g_net_trace.ops; g_net_trace.announce(64u, "recv"); }
    int result = ::recv(socket_of(fd), static_cast<char*>(buffer),
                        static_cast<int>(length), flags);
    if (result < 0) { set_errno_from_wsa(WSAGetLastError()); return -1; }
    return result;
}

SHIM_SYSV ssize_t api_send(int fd, const void* buffer, uint64_t length, int flags) {
    ensure_wsa();
    if (g_net_trace.enabled) { ++g_net_trace.sends; ++g_net_trace.ops; g_net_trace.announce(128u, "send"); }
    int result = ::send(socket_of(fd), static_cast<const char*>(buffer),
                        static_cast<int>(length), flags);
    if (result < 0) { set_errno_from_wsa(WSAGetLastError()); return -1; }
    return result;
}

SHIM_SYSV ssize_t api_recvfrom(int fd, void* buffer, uint64_t length, int flags,
                               void* address, uint32_t* address_length) {
    ensure_wsa();
    int length_int = address_length ? static_cast<int>(*address_length) : 0;
    int result = ::recvfrom(socket_of(fd), static_cast<char*>(buffer),
                            static_cast<int>(length), flags,
                            static_cast<sockaddr*>(address),
                            address_length ? &length_int : nullptr);
    if (result < 0) { set_errno_from_wsa(WSAGetLastError()); return -1; }
    if (address_length) *address_length = static_cast<uint32_t>(length_int);
    return result;
}

SHIM_SYSV ssize_t api_sendto(int fd, const void* buffer, uint64_t length, int flags,
                             const void* address, uint32_t address_length) {
    ensure_wsa();
    int result = ::sendto(socket_of(fd), static_cast<const char*>(buffer),
                          static_cast<int>(length), flags,
                          static_cast<const sockaddr*>(address), address_length);
    if (result < 0) { set_errno_from_wsa(WSAGetLastError()); return -1; }
    return result;
}

SHIM_SYSV ssize_t api_recvmsg(int, void*, int) {
    errno = guest_errno::from_host(ENOSYS); // guest msg_control packing is not needed by the game
    return -1;
}

SHIM_SYSV int api_getsockname(int fd, void* address, uint32_t* length) {
    ensure_wsa();
    int length_int = length ? static_cast<int>(*length) : 0;
    if (::getsockname(socket_of(fd), static_cast<sockaddr*>(address), length ? &length_int : nullptr)) {
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    if (length) *length = static_cast<uint32_t>(length_int);
    return 0;
}

SHIM_SYSV int api_getpeername(int fd, void* address, uint32_t* length) {
    ensure_wsa();
    int length_int = length ? static_cast<int>(*length) : 0;
    if (::getpeername(socket_of(fd), static_cast<sockaddr*>(address), length ? &length_int : nullptr)) {
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    if (length) *length = static_cast<uint32_t>(length_int);
    return 0;
}

SHIM_SYSV int api_getsockopt(int fd, int level, int option, void* value, uint32_t* length) {
    ensure_wsa();
    int length_int = length ? static_cast<int>(*length) : 0;
    if (::getsockopt(socket_of(fd), level, option, static_cast<char*>(value),
                     length ? &length_int : nullptr)) {
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    if (length) *length = static_cast<uint32_t>(length_int);
    return 0;
}

SHIM_SYSV int api_setsockopt(int fd, int level, int option, const void* value, uint32_t length) {
    ensure_wsa();
    if (::setsockopt(socket_of(fd), level, option, static_cast<const char*>(value), length)) {
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    return 0;
}

SHIM_SYSV int api_getaddrinfo(const char* node, const char* service,
                              const void* hints, void** result) {
    ensure_wsa();
    // Windows ADDRINFOA is field-identical to bionic addrinfo on x64.
    int status = ::getaddrinfo(node, service, static_cast<const addrinfo*>(hints),
                               reinterpret_cast<addrinfo**>(result));
    if (status) { set_errno_from_wsa(WSAGetLastError()); return status; }
    return 0;
}

SHIM_SYSV void api_freeaddrinfo(void* info) {
    ::freeaddrinfo(static_cast<addrinfo*>(info));
}

SHIM_SYSV int api_getnameinfo(const void* address, uint32_t length, char* host,
                              uint64_t host_length, char* service, uint64_t service_length,
                              int flags) {
    ensure_wsa();
    int status = ::getnameinfo(static_cast<const sockaddr*>(address), length, host,
                               static_cast<DWORD>(host_length), service,
                               static_cast<DWORD>(service_length), flags);
    if (status) { set_errno_from_wsa(WSAGetLastError()); return status; }
    return 0;
}

// hostent layout matches; returned pointer comes from Winsock's TLS buffer.
SHIM_SYSV void* api_gethostbyname(const char* name) {
    ensure_wsa();
    hostent* entry = ::gethostbyname(name);
    if (!entry) set_errno_from_wsa(WSAGetLastError());
    return entry;
}

SHIM_SYSV const char* api_inet_ntoa(void* address) {
    ensure_wsa();
    return ::inet_ntoa(*static_cast<const in_addr*>(address));
}

SHIM_SYSV int api_inet_pton(int family, const char* text, void* destination) {
    ensure_wsa();
    return ::InetPtonA(family, text, destination); // 1 ok, 0 invalid, -1 error
}

SHIM_SYSV const char* api_inet_ntop(int family, const void* source, char* destination,
                                    uint64_t size) {
    ensure_wsa();
    return ::InetNtopA(family, const_cast<void*>(source), destination,
                       static_cast<size_t>(size));
}

SHIM_SYSV const char* api_if_indextoname(uint32_t index, char* name) {
    // Rare in the game; without the IP Helper API bound, report unknown.
    (void)index;
    if (name) name[0] = '\0';
    errno = ENXIO;
    return nullptr;
}

// ---------------------------------------------------------------------------
// ALPHA (Stage 5): poll / select / fcntl.
//
// The guest fd number is a real CRT descriptor (sockets included - see
// fd_of_socket), so readiness can be queried with WSAPoll on the socket
// behind the descriptor. Regular files never block: they are reported ready
// straight away.
// ---------------------------------------------------------------------------

// POSIX pollfd / poll flags as bionic defines them (the Winsock POLL* values
// are different numbers, so the guest's bits are translated explicitly).
struct GuestPollFd {
    int fd;
    short events;
    short revents;
};

constexpr short kPollIn = 0x0001;
constexpr short kPollPri = 0x0002;
constexpr short kPollOut = 0x0004;
constexpr short kPollErr = 0x0008;
constexpr short kPollHup = 0x0010;
constexpr short kPollNval = 0x0020;

// bionic's fd_set: 1024 bits.
constexpr int kGuestFdSetSize = 1024;
constexpr int kGuestFdSetWords = kGuestFdSetSize / (8 * static_cast<int>(sizeof(unsigned long)));

bool fd_is_socket(int fd) {
    intptr_t handle = _get_osfhandle(fd);
    if (handle == -1)
        return false;
    int type = 0;
    int length = sizeof(type);
    return getsockopt(static_cast<SOCKET>(handle), SOL_SOCKET, SO_TYPE,
                       reinterpret_cast<char*>(&type), &length) == 0;
}

SHIM_SYSV int api_poll(void* fds, unsigned long count, int timeout) {
    wait_trace wt("poll");
    if (!fds || count == 0)
        return 0;
    ensure_wsa();
    auto* entries = static_cast<GuestPollFd*>(fds);
    std::vector<WSAPOLLFD> sockets;
    std::vector<size_t> socket_index;
    if (g_net_trace.enabled) {
        ++g_net_trace.polls;
        ++g_net_trace.ops;
        g_net_trace.poll_fds += count;
        g_net_trace.announce(1u, "poll");
        // The client is killed rather than shut down when the acceptance run
        // ends, so the summary is also printed periodically.
        if ((g_net_trace.ops % 100) == 0)
            g_net_trace.report();
    }
    for (size_t i = 0; i < count; ++i) {
        entries[i].revents = 0;
        if (entries[i].fd < 0)
            continue;
        if (!fd_is_socket(entries[i].fd)) {
            // A regular file is always ready for reading and writing.
            entries[i].revents = static_cast<short>(entries[i].events);
            continue;
        }
        if (g_net_trace.enabled) ++g_net_trace.poll_socket_fds;
        WSAPOLLFD item = {};
        item.fd = static_cast<SOCKET>(_get_osfhandle(entries[i].fd));
        if (entries[i].events & kPollIn) item.events |= POLLRDNORM;
        if (entries[i].events & kPollPri) item.events |= POLLPRI;
        if (entries[i].events & kPollOut) item.events |= POLLWRNORM;
        sockets.push_back(item);
        socket_index.push_back(i);
    }
    if (!sockets.empty()) {
        int result = WSAPoll(sockets.data(), static_cast<ULONG>(sockets.size()), timeout);
        guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
        if (result < 0) {
            set_errno_from_wsa(WSAGetLastError());
            return -1;
        }
        for (size_t i = 0; i < sockets.size(); ++i) {
            short revents = 0;
            if (sockets[i].revents & (POLLRDNORM | POLLRDBAND)) revents |= kPollIn;
            if (sockets[i].revents & POLLPRI) revents |= kPollPri;
            if (sockets[i].revents & POLLWRNORM) revents |= kPollOut;
            if (sockets[i].revents & POLLERR) revents |= kPollErr;
            if (sockets[i].revents & POLLHUP) revents |= kPollHup;
            if (sockets[i].revents & POLLNVAL) revents |= kPollNval;
            entries[socket_index[i]].revents = revents;
        }
    } else if (timeout > 0) {
        // Nothing to wait for: honour the timeout instead of returning at once.
        if (g_net_trace.enabled) ++g_net_trace.poll_nosocket_branch;
        Sleep(static_cast<DWORD>(timeout > 100 ? 100 : timeout));
        guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
    }
    int ready = 0;
    for (size_t i = 0; i < count; ++i) {
        if (entries[i].revents)
            ++ready;
    }
    if (g_net_trace.enabled) g_net_trace.poll_ready += (unsigned long long)ready;
    return ready;
}

// Collects the descriptors marked in a guest fd_set bitmask.
void collect_fds(const void* set, int nfds, std::vector<int>& out) {
    if (!set)
        return;
    const unsigned long* bits = static_cast<const unsigned long*>(set);
    int limit = nfds;
    if (limit <= 0 || limit > kGuestFdSetSize)
        limit = kGuestFdSetSize;
    for (int fd = 0; fd < limit; ++fd) {
        if (bits[fd / (8 * static_cast<int>(sizeof(unsigned long)))] &
            (1UL << (fd % (8 * static_cast<int>(sizeof(unsigned long))))))
            out.push_back(fd);
    }
}

void clear_fds(void* set, int nfds) {
    if (!set)
        return;
    unsigned long* bits = static_cast<unsigned long*>(set);
    int limit = nfds;
    if (limit <= 0 || limit > kGuestFdSetSize)
        limit = kGuestFdSetSize;
    for (int fd = 0; fd < limit; ++fd)
        bits[fd / (8 * static_cast<int>(sizeof(unsigned long)))] &=
            ~(1UL << (fd % (8 * static_cast<int>(sizeof(unsigned long)))));
}

void mark_fd(void* set, int fd) {
    if (!set || fd < 0 || fd >= kGuestFdSetSize)
        return;
    unsigned long* bits = static_cast<unsigned long*>(set);
    bits[fd / (8 * static_cast<int>(sizeof(unsigned long)))] |=
        1UL << (fd % (8 * static_cast<int>(sizeof(unsigned long))));
}

SHIM_SYSV int api_select(int nfds, void* readfds, void* writefds, void* exceptfds, void* timeout) {
    wait_trace wt("select");
    ensure_wsa();
    if (g_net_trace.enabled) { ++g_net_trace.selects; ++g_net_trace.ops; g_net_trace.announce(256u, "select"); }
    // The guest's fd_set is a POSIX bitmask, Winsock's is a socket array and
    // WSAPoll has no FD_SETSIZE limit, so the bitmask is translated in both
    // directions and the waiting is done with WSAPoll.
    std::vector<int> read_list, write_list, except_list;
    collect_fds(readfds, nfds, read_list);
    collect_fds(writefds, nfds, write_list);
    collect_fds(exceptfds, nfds, except_list);

    int timeout_ms = -1;
    if (timeout) {
        auto* tv = static_cast<long long*>(timeout); // { long tv_sec; long tv_usec; }
        long long seconds = tv[0];
        long long micros = tv[1];
        if (seconds < 0 || micros < 0) {
            timeout_ms = 0;
        } else {
            long long total = seconds * 1000 + micros / 1000;
            timeout_ms = total > 2147483647LL ? 2147483647 : static_cast<int>(total);
        }
    }

    std::vector<int> all;
    all.insert(all.end(), read_list.begin(), read_list.end());
    all.insert(all.end(), write_list.begin(), write_list.end());
    all.insert(all.end(), except_list.begin(), except_list.end());

    std::vector<WSAPOLLFD> sockets;
    std::vector<int> socket_fd;
    for (int fd : all) {
        if (fd < 0)
            continue;
        if (!fd_is_socket(fd))
            continue;
        WSAPOLLFD item = {};
        item.fd = static_cast<SOCKET>(_get_osfhandle(fd));
        bool wanted_read = std::find(read_list.begin(), read_list.end(), fd) != read_list.end();
        bool wanted_write = std::find(write_list.begin(), write_list.end(), fd) != write_list.end();
        bool wanted_except = std::find(except_list.begin(), except_list.end(), fd) != except_list.end();
        if (wanted_read) item.events |= POLLRDNORM;
        if (wanted_write) item.events |= POLLWRNORM;
        if (wanted_except) item.events |= POLLPRI;
        sockets.push_back(item);
        socket_fd.push_back(fd);
    }

    std::vector<bool> ready(all.size(), false);
    if (!sockets.empty()) {
        int result = WSAPoll(sockets.data(), static_cast<ULONG>(sockets.size()), timeout_ms);
        guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
        if (result < 0) {
            set_errno_from_wsa(WSAGetLastError());
            return -1;
        }
        for (size_t i = 0; i < sockets.size(); ++i) {
            if (!sockets[i].revents)
                continue;
            for (size_t j = 0; j < all.size(); ++j) {
                if (all[j] == socket_fd[i])
                    ready[j] = true;
            }
        }
    } else if (timeout_ms > 0) {
        Sleep(static_cast<DWORD>(timeout_ms > 100 ? 100 : timeout_ms));
        guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
    }
    // Regular files are always ready for reading and writing.
    for (size_t j = 0; j < all.size(); ++j) {
        if (fd_is_socket(all[j]))
            continue;
        if (std::find(read_list.begin(), read_list.end(), all[j]) != read_list.end() ||
            std::find(write_list.begin(), write_list.end(), all[j]) != write_list.end())
            ready[j] = true;
    }

    clear_fds(readfds, nfds);
    clear_fds(writefds, nfds);
    clear_fds(exceptfds, nfds);
    int total = 0;
    for (size_t j = 0; j < all.size(); ++j) {
        if (!ready[j])
            continue;
        int fd = all[j];
        bool wanted_read = std::find(read_list.begin(), read_list.end(), fd) != read_list.end();
        bool wanted_write = std::find(write_list.begin(), write_list.end(), fd) != write_list.end();
        bool wanted_except = std::find(except_list.begin(), except_list.end(), fd) != except_list.end();
        if (wanted_read) mark_fd(readfds, fd);
        if (wanted_write) mark_fd(writefds, fd);
        if (wanted_except) mark_fd(exceptfds, fd);
        ++total;
    }
    return total;
}

// fcntl is variadic in bionic, but only ever with one trailing argument, so
// a fixed three-argument callee is ABI-compatible: SysV hands the argument
// over in the same register the guest used.
//
// The guest sees Linux O_* values, and they differ from the Windows CRT's:
// O_APPEND is 0x400 in bionic and 0x8 in the CRT, O_NONBLOCK is 0x800 and has
// no CRT equivalent at all. The guest's view is therefore tracked here
// instead of being read back out of the CRT's own flag word.
constexpr int kGuestOAccmode = 3;     // O_RDONLY/O_WRONLY/O_RDWR
constexpr int kGuestOAppend = 0x400;
constexpr int kGuestONonblock = 0x800;

// The flags fcntl(F_GETFL) is allowed to report back.
constexpr int kGuestStatusMask = kGuestOAccmode | kGuestOAppend | kGuestONonblock;

std::mutex g_fd_flags_mutex;
std::map<int, int> g_fd_flags;

// The guest's struct flock, as bionic defines it for x86_64:
//
//   struct flock { short l_type; short l_whence; off_t l_start; off_t l_len;
//                  int l_pid; };
//
// The two shorts are followed by two 8-byte off_t, so the natural alignment
// puts l_start at offset 8. The layout has to be reproduced exactly here,
// because the guest passes a pointer to its own struct and the shim reads
// the fields in place.
//
// This mirrors bionic::flock in libc-shim/src/file_misc.h, which is the
// canonical definition for the POSIX build of the shim.
struct GuestFlock {
    short l_type;
    short l_whence;
    int64_t l_start;
    int64_t l_len;
    int32_t l_pid;
};

// The lock types of POSIX fcntl.
constexpr short kFRdLck = 0;
constexpr short kFWrLck = 1;
constexpr short kFUnLck = 2;

// The whence values of POSIX fcntl.
constexpr short kSeekSet = 0;
constexpr short kSeekCur = 1;
constexpr short kSeekEnd = 2;

// fcntl is variadic in bionic, but only ever with one trailing argument, so
// a fixed three-argument callee is ABI-compatible: SysV hands the argument
// over in the same register the guest used.
//
// The trailing argument is typed as a 64-bit value, not as an int, because
// the lock commands take a pointer to the guest's struct flock. Under the
// SysV ABI the third argument arrives in RDX, so a pointer survives
// intact; an int parameter would have truncated it to 32 bits and the
// shim would have read the lock request from an unrelated address.
SHIM_SYSV int api_fcntl(int fd, int command, uint64_t argument) {
    // The guest ABI uses bionic's command values.
    constexpr int kFDupFD = 0;
    constexpr int kFGetFD = 1;
    constexpr int kFSetFD = 2;
    constexpr int kFGetFL = 3;
    constexpr int kFSetFL = 4;
    constexpr int kFGetLK = 5;
    constexpr int kFSetLK = 6;
    constexpr int kFSetLKW = 7;
    constexpr int kFDupFDCloExec = 1030;
    // The commands that take an int in the third slot rather than a pointer.
    const int intArgument = static_cast<int>(static_cast<int32_t>(argument));
    switch (command) {
    case kFDupFD:
    case kFDupFDCloExec: {
        // The argument is the lowest descriptor the guest is willing to take.
        // _dup always hands out the lowest free one, so duplicate until the
        // result is high enough and throw the intermediate ones away.
        int result = _dup(fd);
        while (result >= 0 && result < intArgument) {
            _close(result);
            result = _dup(fd);
        }
        if (result < 0) {
            errno = EBADF;
            return -1;
        }
        // The duplicate inherits the status flags of the original.
        note_guest_fd_flags(result, guest_fd_flags(fd));
        return result;
    }
    case kFGetFD:
        // No descriptor is ever inherited by a child process here, so
        // FD_CLOEXEC is never set.
        return 0;
    case kFSetFD:
        return 0;
    case kFGetFL:
        return guest_fd_flags(fd);
    case kFSetFL: {
        intptr_t handle = _get_osfhandle(fd);
        if (handle == -1 || handle == -2) {
            errno = EBADF;
            return -1;
        }
        int flags = guest_fd_flags(fd);
        flags &= ~(kGuestOAppend | kGuestONonblock);
        flags |= intArgument & (kGuestOAppend | kGuestONonblock);
        note_guest_fd_flags(fd, flags);
        if (fd_is_socket(fd)) {
            u_long enabled = (intArgument & kGuestONonblock) ? 1 : 0;
            if (ioctlsocket(static_cast<SOCKET>(handle), FIONBIO, &enabled) != 0) {
                errno = EINVAL;
                return -1;
            }
        }
        // Linux accepts O_NONBLOCK on regular files (it is a no-op there),
        // so nothing else has to happen for non-socket descriptors.
        return 0;
    }
    case kFGetLK: {
        // POSIX record locks are held per process, so a lock request from
        // this process never conflicts with a lock this process already
        // holds, and F_GETLK only ever reports a lock held by *another*
        // process. This port runs a single guest process, so there is no
        // other process and the answer is always "unlocked".
        //
        // F_GETLK writes the answer back into the guest's struct flock, so
        // the request has to be validated before it is touched.
        if (!argument) {
            errno = EINVAL;
            return -1;
        }
        auto *lock = reinterpret_cast<GuestFlock *>(argument);
        if (lock->l_type != kFRdLck && lock->l_type != kFWrLck) {
            errno = EINVAL;
            return -1;
        }
        lock->l_type = kFUnLck;
        lock->l_pid = 0;
        return 0;
    }
    case kFSetLK:
    case kFSetLKW: {
        // SQLite takes a POSIX advisory lock (fcntl F_SETLK) on the database
        // file and on the "-shm" file that backs its write-ahead log. The
        // lock is what lets several processes share a WAL safely; it is
        // taken even when there is only one process, and the request used
        // to fail here with EINVAL, which surfaced in the guest as
        // "SQLITE_IOERR_LOCK (3850)".
        //
        // The request is answered the way POSIX answers it for a
        // single-process world: a lock taken by this process never
        // conflicts with itself, so the lock always succeeds and F_UNLCK
        // always succeeds too. No byte-range lock is taken on the host.
        //
        // The alternative -- mapping the range onto LockFileEx -- is not
        // just more code, it is also wrong for this port: Windows byte-range
        // locks conflict between two handles of the same process, while
        // POSIX record locks do not, so two connections of the same guest to
        // the same database would deadlock against each other. Within one
        // process SQLite already serialises its own connections, so the
        // host lock buys nothing and can only hurt.
        //
        // The request is still validated, so that a malformed request is
        // reported the way the guest expects instead of being silently
        // accepted.
        if (!argument) {
            errno = EINVAL;
            return -1;
        }
        intptr_t handle = _get_osfhandle(fd);
        if (handle == -1 || handle == -2) {
            errno = EBADF;
            return -1;
        }
        auto *lock = reinterpret_cast<GuestFlock *>(argument);
        if (lock->l_type != kFRdLck && lock->l_type != kFWrLck &&
            lock->l_type != kFUnLck) {
            errno = EINVAL;
            return -1;
        }
        if (lock->l_whence != kSeekSet && lock->l_whence != kSeekCur &&
            lock->l_whence != kSeekEnd) {
            errno = EINVAL;
            return -1;
        }
        return 0;
    }
    default:
        errno = EINVAL;
        return -1;
    }
}

} // namespace

// ALPHA (Stage 5): the guest's view of a descriptor's status flags.
//
// The Windows CRT keeps its own flag word and its values differ from Linux's
// (O_APPEND is 0x8 in the CRT and 0x400 in bionic; O_NONBLOCK has no CRT
// equivalent). fcntl(F_GETFL) therefore cannot read the guest's flags back
// out of the CRT, so the guest's values are tracked here: files.cpp records
// what open() was asked for and fcntl keeps the entry up to date.
void note_guest_fd_flags(int fd, int linux_flags) {
    if (fd < 0)
        return;
    std::lock_guard<std::mutex> lock(g_fd_flags_mutex);
    g_fd_flags[fd] = linux_flags & kGuestStatusMask;
}

int guest_fd_flags(int fd) {
    std::lock_guard<std::mutex> lock(g_fd_flags_mutex);
    auto it = g_fd_flags.find(fd);
    return it == g_fd_flags.end() ? 0 : it->second;
}

void forget_guest_fd_flags(int fd) {
    std::lock_guard<std::mutex> lock(g_fd_flags_mutex);
    g_fd_flags.erase(fd);
}

void add_net_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"socket", (void*)api_socket},
        {"bind", (void*)api_bind},
        {"connect", (void*)api_connect},
        {"listen", (void*)api_listen},
        {"accept", (void*)api_accept},
        {"shutdown", (void*)api_shutdown},
        {"recv", (void*)api_recv},
        {"send", (void*)api_send},
        {"recvfrom", (void*)api_recvfrom},
        {"sendto", (void*)api_sendto},
        {"recvmsg", (void*)api_recvmsg},
        {"getsockname", (void*)api_getsockname},
        {"getpeername", (void*)api_getpeername},
        {"getsockopt", (void*)api_getsockopt},
        {"setsockopt", (void*)api_setsockopt},
        {"getaddrinfo", (void*)api_getaddrinfo},
        {"freeaddrinfo", (void*)api_freeaddrinfo},
        {"getnameinfo", (void*)api_getnameinfo},
        {"gethostbyname", (void*)api_gethostbyname},
        {"inet_ntoa", (void*)api_inet_ntoa},
        {"inet_pton", (void*)api_inet_pton},
        {"inet_ntop", (void*)api_inet_ntop},
        {"if_indextoname", (void*)api_if_indextoname},
        // ALPHA (Stage 5): closure gap, see the block comment above.
        {"poll", (void*)api_poll},
        {"select", (void*)api_select},
        {"fcntl", (void*)api_fcntl},
    });
}

} // namespace shim::win32
