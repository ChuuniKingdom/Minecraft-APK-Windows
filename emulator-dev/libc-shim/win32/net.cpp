// GAMMA (Stage 4): guest socket API over Winsock2.
// Sockets become CRT fds via _open_osfhandle so guest fd arithmetic (poll,
// select, read/close) stays uniform with file fds. SOCK_STREAM/SOCK_DGRAM
// constants and sockaddr_in/in6/hostent/addrinfo layouts match between
// Linux and Windows x64, so netdb results pass through directly.  One
// constant does NOT match: AF_INET6 is 10 in bionic and 23 in Winsock
// (AF_INET=2 is the same), so every family/domain value crossing the
// boundary is translated here (ARGENT 2026-12-04, §92 defect); the sockopt
// level/option constants differ too (SOL_SOCKET 1 vs 0xffff, §110), and
// recvmsg() is served by recvfrom() and drops the (unused) ancillary data.
#include "abi.h"
#include "errno_shim.h"
#include "guest_msg_abi.h"
#include "guest_tcb.h"
#include "pipe_trace.h"
#include "spin_trace.h"
#include "wait_trace.h"

#include <cerrno>
#include <algorithm>
#include <atomic>
#include <chrono>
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

// ARGENT (2026-12-04, §113): optional per-line timestamps.  With
// MCPELAUNCHER_NET_TRACE_TS=1 every [net-trace] line is prefixed with
// "t=<seconds.millis> " (monotonic ms since the first traced call) so
// per-call rates - e.g. the pack-download throughput - can be measured.
// Without the env var the trace output is byte-identical to before.
bool g_trace_ts_enabled = [] {
    const char* v = getenv("MCPELAUNCHER_NET_TRACE_TS");
    return v && *v && strcmp(v, "0") != 0;
}();
ULONGLONG g_trace_ts_epoch = 0;

void net_trace_ts() {
    if (!g_trace_ts_enabled)
        return;
    ULONGLONG now = GetTickCount64();
    if (!g_trace_ts_epoch)
        g_trace_ts_epoch = now;
    unsigned long long d = now - g_trace_ts_epoch;
    fprintf(stderr, "t=%llu.%03llu ", d / 1000, d % 1000);
}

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
    unsigned long long recvmsgs = 0;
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
    // ARGENT (2026-12-04): the guest's multiplayer socket is never read from.
    // These counters tell the two failure modes apart: select() does not put
    // the socket into its set at all (select_sock stays 0), or the socket is
    // in the set but the wait never reports it as readable (select_ready
    // stays 0 while the peers answer - the host can read their replies).
    unsigned long long select_socket_fds = 0;
    unsigned long long select_ready = 0;
    // ARGENT (2026-12-04, §110): sockopt calls were invisible to the trace,
    // and their bionic constants were passed to Winsock untranslated (every
    // SOL_SOCKET option failed with err=10022 (WSAEINVAL; §103 erratum d05197e).
    // Both counters are
    // appended at the end of the summary line so existing parsers keep working.
    unsigned long long setsockopts = 0;
    unsigned long long getsockopts = 0;
    unsigned long long sockopt_fail = 0;

    NetTrace() {
        const char* value = getenv("MCPELAUNCHER_NET_TRACE");
        enabled = value && *value && strcmp(value, "0") != 0;
    }

    ~NetTrace() {
        if (!enabled)
            return;
        fprintf(stderr,
                "[net-trace] socket=%llu (fail=%llu) connect=%llu (fail=%llu) "
                "recv=%llu recvmsg=%llu send=%llu poll=%llu poll_fds=%llu "
                "poll_socket_fds=%llu poll_nosocket_branch=%llu ready=%llu "
                "select=%llu select_sock=%llu select_ready=%llu "
                "setsockopt=%llu getsockopt=%llu (fail=%llu)\n",
                sockets, socket_fail, connects, connect_fail, recvs, recvmsgs,
                sends, polls, poll_fds, poll_socket_fds, poll_nosocket_branch,
                poll_ready, selects, select_socket_fds, select_ready,
                setsockopts, getsockopts, sockopt_fail);
        fflush(stderr);
    }

    bool enabled = false;
    unsigned int announced = 0;

    // ARGENT (2026-12-04): the counters are dumped on a timer as well. The
    // acceptance run kills the client instead of shutting it down, so the
    // destructor's summary never appears - and api_poll() is not the path
    // the guest uses (it waits in select()), so the summary has to come
    // from the hot path to be of any use.
    ULONGLONG last_report_ms = 0;

    void maybe_report() {
        if (!enabled)
            return;
        ULONGLONG now = GetTickCount64();
        if (last_report_ms && now - last_report_ms < 2000)
            return;
        last_report_ms = now;
        report();
    }

    void report() const {
        fprintf(stderr,
                "[net-trace] socket=%llu (fail=%llu) connect=%llu (fail=%llu) "
                "recv=%llu recvmsg=%llu send=%llu poll=%llu poll_fds=%llu "
                "poll_socket_fds=%llu poll_nosocket_branch=%llu ready=%llu "
                "select=%llu select_sock=%llu select_ready=%llu "
                "setsockopt=%llu getsockopt=%llu (fail=%llu)\n",
                sockets, socket_fail, connects, connect_fail, recvs, recvmsgs,
                sends, polls, poll_fds, poll_socket_fds, poll_nosocket_branch,
                poll_ready, selects, select_socket_fds, select_ready,
                setsockopts, getsockopts, sockopt_fail);
        fflush(stderr);
    }

    // The client is killed (not shut down) when a run ends, so every entry
    // point announces itself the first time it is used.
    void announce(unsigned int bit, const char* what) {
        if (!enabled || (announced & bit))
            return;
        announced |= bit;
        net_trace_ts(); fprintf(stderr, "[net-trace] first call: %s\n", what);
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

// ARGENT (2026-12-04, §110): the same WSA -> guest (Linux) errno mapping as
// the one set_errno_from_wsa applies, but as a plain return value.  Needed
// for getsockopt(SO_ERROR), whose result value (not the errno slot) carries
// the error to the guest.
int guest_errno_from_wsa(int error) {
    // errno is the guest's errno (see api_errno), so it has to carry the
    // guest's (Linux) numbering. The host's symbolic names are translated
    // instead of being used directly.
    switch (error) {
        case 0: return 0;
        case WSAEWOULDBLOCK: return guest_errno::from_host(EAGAIN);
        case WSAECONNREFUSED: return guest_errno::from_host(ECONNREFUSED);
        case WSAECONNRESET: return guest_errno::from_host(ECONNRESET);
        case WSAENETUNREACH: return guest_errno::from_host(ENETUNREACH);
        case WSAETIMEDOUT: return guest_errno::from_host(ETIMEDOUT);
        case WSAEADDRINUSE: return guest_errno::from_host(EADDRINUSE);
        case WSAEACCES: return guest_errno::from_host(EACCES);
        case WSAEMSGSIZE: return guest_errno::from_host(EMSGSIZE);
        // §110 additions observed in the join5sockopt A/B run: getsockopt on a
        // non-socket fd (guest pipes) and IPv6 multicast options surfaced
        // errnos the table above mapped to EIO, hiding the guest's real cause.
        case WSAENOTSOCK: return guest_errno::from_host(ENOTSOCK);
        case WSAENOPROTOOPT: return guest_errno::from_host(ENOPROTOOPT);
        case WSAEINVAL: return guest_errno::from_host(EINVAL);
        case WSAEAFNOSUPPORT: return guest_errno::from_host(EAFNOSUPPORT);
        case WSAEADDRNOTAVAIL: return guest_errno::from_host(EADDRNOTAVAIL);
        case WSAENETDOWN: return guest_errno::from_host(ENETDOWN);
        case WSAEPROTONOSUPPORT: return guest_errno::from_host(EPROTONOSUPPORT);
        case WSAEISCONN: return guest_errno::from_host(EISCONN);
        case WSAENOTCONN: return guest_errno::from_host(ENOTCONN);
        default: return guest_errno::from_host(EIO);
    }
}

void set_errno_from_wsa(int error) {
    errno = guest_errno_from_wsa(error);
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

// ARGENT (2026-12-04, §92): bionic's AF_INET6 is 10; Winsock's is 23.  The
// sockaddr_in6 layout itself is identical (28 bytes on both sides), so the
// only fix-up a boundary crossing needs is the family field.  AF_INET (2)
// matches and passes through untouched.
constexpr int kGuestAfInet6 = 10;       // bionic/Linux
constexpr int kHostAfInet6 = AF_INET6;  // Winsock (23)

// The host's value for a guest address family (socket domain, inet_pton's
// family, getaddrinfo hints).
int host_family(int family) {
    return family == kGuestAfInet6 ? kHostAfInet6 : family;
}

bool guest_af_inet6(const void* address, uint32_t length) {
    return address && length >= sizeof(sockaddr_in6) &&
           static_cast<const sockaddr*>(address)->sa_family == kGuestAfInet6;
}

// Inbound (guest -> host) sockaddr: returns a translated copy for AF_INET6
// (the guest's buffer must not be written - it may outlive the call and be
// reused), or the original pointer when no translation applies.
const sockaddr* host_address(const void* address, uint32_t length,
                             sockaddr_storage* scratch) {
    if (!guest_af_inet6(address, length))
        return static_cast<const sockaddr*>(address);
    memcpy(scratch, address,
           length < sizeof(*scratch) ? length : sizeof(*scratch));
    scratch->ss_family = kHostAfInet6;
    return reinterpret_cast<const sockaddr*>(scratch);
}

// Outbound (host -> guest): rewrites the family Winsock placed in the
// guest's address buffer back to the guest's constant.  Lengths are
// untouched (both sides store 28 for a v6 address).
void guest_address(void* address, uint32_t length) {
    if (!address || length < sizeof(sockaddr_in6))
        return;
    auto* sa = static_cast<sockaddr*>(address);
    if (sa->sa_family == kHostAfInet6)
        sa->sa_family = kGuestAfInet6;
}

// ARGENT (2026-12-04, §110, defect reported in §103): bionic and Winsock
// number the sockopt levels and options differently.  SOL_SOCKET is 1 in
// bionic and 0xffff in Winsock, so an untranslated level=1 made EVERY
// SOL_SOCKET option fail with WSAEINVAL (10022) - including SO_ERROR,
// which the webrtc stack uses to check a connect() result on the ICE/DTLS
// path of an external-server join.  The IPPROTO_* level values (0/6/17/41)
// are the same on both sides; only SOL_SOCKET and the option numbers differ.
constexpr int kGuestSolSocket = 1;  // bionic; Winsock's SOL_SOCKET is 0xffff

// The host's value for a guest sockopt level.
int host_sock_level(int level) {
    return level == kGuestSolSocket ? SOL_SOCKET : level;
}

// The host's value for a guest sockopt option number, given the guest level.
// Unknown options pass through unchanged and fail exactly as before.
int host_sock_option(int level, int option) {
    if (level == kGuestSolSocket) {
        switch (option) {
            case 1: return SO_DEBUG;        // 1 == 1
            case 2: return SO_REUSEADDR;    // 2 -> 4
            case 3: return SO_TYPE;         // 3 -> 0x1008
            case 4: return SO_ERROR;        // 4 -> 0x1007
            case 5: return SO_DONTROUTE;    // 5 -> 0x0010
            case 6: return SO_BROADCAST;    // 6 -> 0x0020
            case 7: return SO_SNDBUF;       // 7 -> 0x1001
            case 8: return SO_RCVBUF;       // 8 -> 0x1002
            case 9: return SO_KEEPALIVE;    // 9 -> 8
            case 10: return SO_OOBINLINE;   // 10 -> 0x0100
            case 13: return SO_LINGER;      // 13 -> 0x0080
            case 18: return SO_RCVLOWAT;    // 18 -> 0x1004
            case 19: return SO_SNDLOWAT;    // 19 -> 0x1003
            case 20: return SO_RCVTIMEO;    // 20 -> 0x1006
            case 21: return SO_SNDTIMEO;    // 21 -> 0x1005
            default: return option;
        }
    }
    if (level == 0 /* IPPROTO_IP */) {
        switch (option) {
            case 1: return IP_TOS;             // 1 -> 3
            case 2: return IP_TTL;             // 2 -> 4
            case 3: return IP_HDRINCL;         // 3 -> 2
            case 4: return IP_OPTIONS;         // 4 -> 1
            case 32: return IP_MULTICAST_IF;   // 32 -> 9
            case 33: return IP_MULTICAST_TTL;  // 33 -> 10
            case 34: return IP_MULTICAST_LOOP; // 34 -> 11
            case 35: return IP_ADD_MEMBERSHIP; // 35 -> 12
            case 36: return IP_DROP_MEMBERSHIP;// 36 -> 13
            default: return option;
        }
    }
    if (level == 41 /* IPPROTO_IPV6 */) {
        if (option == 26) return IPV6_V6ONLY;       // 26 -> 27
        // join5sockopt A/B: the guest joins a multicast group (level 41,
        // option 20 = bionic IPV6_JOIN_GROUP); Windows numbers it
        // IPV6_ADD_MEMBERSHIP=12 (leave: 21 -> 13).
        if (option == 20) return IPV6_ADD_MEMBERSHIP;   // 20 -> 12
        if (option == 21) return IPV6_DROP_MEMBERSHIP;  // 21 -> 13
        return option;
    }
    return option;
}

// Guest (bionic x86_64) sockopt option numbers that carry a timeval value.
// bionic's struct timeval is { int64 tv_sec; int64 tv_usec } (16 bytes),
// while Winsock takes/returns a DWORD of milliseconds for the same options.
constexpr int kGuestSoRcvtimeo = 20;
constexpr int kGuestSoSndtimeo = 21;

bool guest_sockopt_is_timeo(int level, int option) {
    return level == kGuestSolSocket &&
           (option == kGuestSoRcvtimeo || option == kGuestSoSndtimeo);
}

// bionic timeval (16 bytes) -> Winsock DWORD milliseconds.
DWORD guest_timeval_to_ms(const void* value) {
    int64_t parts[2] = {0, 0};
    memcpy(parts, value, sizeof(parts));
    long long ms = parts[0] * 1000LL + parts[1] / 1000;
    if (ms < 0) ms = 0;
    if (ms > 0x7FFFFFFFLL) ms = 0x7FFFFFFFLL;  // DWORD, and INFINITE is reserved
    return static_cast<DWORD>(ms);
}

// Winsock DWORD milliseconds -> bionic timeval (16 bytes).
void ms_to_guest_timeval(DWORD ms, void* out) {
    auto* parts = static_cast<int64_t*>(out);
    parts[0] = ms / 1000;
    parts[1] = static_cast<int64_t>(ms % 1000) * 1000;
}

// ARGENT (2026-12-04): the peer of a socket call, in a readable form.
// The counters alone cannot tell a failed AF_INET6 open from a failed
// AF_NETLINK open, and the guest call site says which subsystem it was.
// Both AF_INET6 encodings (guest 10, host 23) are recognised because the
// traced sockaddr may sit on either side of the translation.
void trace_peer(const void* address, uint32_t length) {
    if (!address) {
        fprintf(stderr, "peer=<none>");
        return;
    }
    const auto* sa = static_cast<const sockaddr*>(address);
    if (sa->sa_family == AF_INET && length >= sizeof(sockaddr_in)) {
        const auto* in = reinterpret_cast<const sockaddr_in*>(address);
        char ip[INET_ADDRSTRLEN] = {0};
        inet_ntop(AF_INET, &in->sin_addr, ip, sizeof(ip));
        fprintf(stderr, "peer=%s:%d", ip, ntohs(in->sin_port));
    } else if ((sa->sa_family == AF_INET6 || sa->sa_family == kGuestAfInet6) &&
               length >= sizeof(sockaddr_in6)) {
        const auto* in6 = reinterpret_cast<const sockaddr_in6*>(address);
        char ip[INET6_ADDRSTRLEN] = {0};
        inet_ntop(AF_INET6, &in6->sin6_addr, ip, sizeof(ip));
        fprintf(stderr, "peer=[%s]:%d", ip, ntohs(in6->sin6_port));
    } else {
        fprintf(stderr, "peer=family:%d", sa->sa_family);
    }
}

SHIM_SYSV int api_socket(int domain, int type, int protocol) {
    ensure_wsa();
    const void* caller = SHIM_CALLER_ADDRESS();
    // §92: the guest asks for AF_INET6 with bionic's 10, which Winsock
    // rejects (WSAEAFNOSUPPORT).  The trace keeps the guest's value so the
    // lines stay comparable with the shipped-exe evidence.
    int host_domain = host_family(domain);
    SOCKET socket = ::socket(host_domain, type, protocol);
    if (socket == INVALID_SOCKET) {
        int error = WSAGetLastError();
        if (g_net_trace.enabled) {
            ++g_net_trace.socket_fail;
            fprintf(stderr,
                    "[net-trace] socket(domain=%d type=%d proto=%d) FAILED err=%d caller=%p\n",
                    domain, type, protocol, error, caller);
            fflush(stderr);
        }
        set_errno_from_wsa(error);
        return -1;
    }
    int fd = fd_of_socket(socket);
    if (fd < 0) { closesocket(socket); errno = ENOMEM; return -1; }
    if (g_net_trace.enabled) {
        ++g_net_trace.sockets;
        ++g_net_trace.ops;
        g_net_trace.announce(2u, "socket");
        fprintf(stderr,
                "[net-trace] socket(domain=%d type=%d proto=%d) ok fd=%d caller=%p\n",
                domain, type, protocol, fd, caller);
        fflush(stderr);
    }
    return fd;
}

SHIM_SYSV int api_bind(int fd, const void* address, uint32_t length) {
    ensure_wsa();
    if (g_net_trace.enabled) { ++g_net_trace.binds; ++g_net_trace.ops; g_net_trace.announce(8u, "bind"); }
    sockaddr_storage scratch;
    if (::bind(socket_of(fd), host_address(address, length, &scratch), length)) {
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    return 0;
}

SHIM_SYSV int api_connect(int fd, const void* address, uint32_t length) {
    ensure_wsa();
    const void* caller = SHIM_CALLER_ADDRESS();
    if (g_net_trace.enabled) { ++g_net_trace.connects; ++g_net_trace.ops; g_net_trace.announce(4u, "connect"); }
    sockaddr_storage scratch;
    const sockaddr* host = host_address(address, length, &scratch);
    if (::connect(socket_of(fd), host, length)) {
        int error = WSAGetLastError();
        if (g_net_trace.enabled) {
            ++g_net_trace.connect_fail;
            net_trace_ts(); fprintf(stderr, "[net-trace] connect(fd=%d) FAILED err=%d ", fd, error);
            trace_peer(host, length);
            fprintf(stderr, " caller=%p\n", caller);
            fflush(stderr);
        }
        set_errno_from_wsa(error);
        return -1;
    }
    if (g_net_trace.enabled) {
        net_trace_ts(); fprintf(stderr, "[net-trace] connect(fd=%d) ok ", fd);
        trace_peer(host, length);
        fprintf(stderr, " caller=%p\n", caller);
        fflush(stderr);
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
    guest_address(address, length_int);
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
    const void* caller = SHIM_CALLER_ADDRESS();
    int length_int = address_length ? static_cast<int>(*address_length) : 0;
    int result = ::recvfrom(socket_of(fd), static_cast<char*>(buffer),
                            static_cast<int>(length), flags,
                            static_cast<sockaddr*>(address),
                            address_length ? &length_int : nullptr);
    if (g_net_trace.enabled) {
        net_trace_ts(); fprintf(stderr, "[net-trace] recvfrom(fd=%d) -> %d caller=%p\n", fd, result, caller);
        fflush(stderr);
    }
    if (result < 0) { set_errno_from_wsa(WSAGetLastError()); return -1; }
    if (address_length) *address_length = static_cast<uint32_t>(length_int);
    guest_address(address, length_int);
    return result;
}

SHIM_SYSV ssize_t api_sendto(int fd, const void* buffer, uint64_t length, int flags,
                             const void* address, uint32_t address_length) {
    ensure_wsa();
    const void* caller = SHIM_CALLER_ADDRESS();
    sockaddr_storage scratch;
    const sockaddr* host = host_address(address, address_length, &scratch);
    int result = ::sendto(socket_of(fd), static_cast<const char*>(buffer),
                          static_cast<int>(length), flags,
                          host, address_length);
    if (g_net_trace.enabled) {
        net_trace_ts(); fprintf(stderr, "[net-trace] sendto(fd=%d) -> %d ", fd, result);
        trace_peer(host, address_length);
        // The local port is where the answer comes back to, so it is part of
        // the trace: without it the guest's read path cannot be tested from
        // the outside.
        sockaddr_in local_address = {};
        int local_length = sizeof(local_address);
        if (::getsockname(socket_of(fd), reinterpret_cast<sockaddr*>(&local_address),
                          &local_length) == 0)
            fprintf(stderr, " local=%u", ntohs(local_address.sin_port));
        // The first bytes of the payload: the guest's RakNet handshake is the
        // only way to tell what the guest actually put on the wire.
        const unsigned char* bytes = static_cast<const unsigned char*>(buffer);
        size_t shown = length < 16 ? static_cast<size_t>(length) : 16;
        fprintf(stderr, " head=");
        for (size_t i = 0; i < shown; ++i)
            fprintf(stderr, "%02x", bytes[i]);
        fprintf(stderr, " caller=%p\n", caller);
        fflush(stderr);
    }
    if (result < 0) { set_errno_from_wsa(WSAGetLastError()); return -1; }
    return result;
}

SHIM_SYSV ssize_t api_recvmsg(int fd, void* message, int flags) {
    ensure_wsa();
    const void* caller = SHIM_CALLER_ADDRESS();
    if (g_net_trace.enabled) {
        ++g_net_trace.recvmsgs;
        ++g_net_trace.ops;
        g_net_trace.announce(512u, "recvmsg");
    }
    auto* header = static_cast<GuestMsghdr*>(message);
    if (!header) { errno = EFAULT; return -1; }

    const size_t max_iovs = 16;
    size_t iov_count = header->iov_length;
    if (iov_count > max_iovs) { errno = EINVAL; return -1; }
    if (iov_count == 0) return 0;  // a read with no buffer is a zero-length read
    auto* iov = static_cast<GuestIovec*>(header->iov);
    if (!iov) { errno = EFAULT; return -1; }

    // recvfrom() takes a single buffer, so a scattered read goes through a
    // bounce buffer.  The guest only ever hands over one iovec.
    std::vector<char> bounce;
    char* target = static_cast<char*>(iov[0].base);
    size_t target_length = iov[0].length;
    bool scattered = iov_count > 1;
    if (scattered) {
        size_t total = 0;
        for (size_t i = 0; i < iov_count; ++i) total += iov[i].length;
        bounce.resize(total);
        target = bounce.data();
        target_length = total;
    }

    // MSG_PEEK is the only receive flag Winsock shares with bionic; the
    // guest never passes any flag at all.
    int host_flags = 0;
    if (flags & 0x0002) host_flags |= MSG_PEEK;

    int address_length = header->name ? static_cast<int>(header->name_length) : 0;
    bool truncated = false;
    int received = ::recvfrom(socket_of(fd), target, static_cast<int>(target_length),
                              host_flags, static_cast<sockaddr*>(header->name),
                              header->name ? &address_length : nullptr);
    if (received < 0 && WSAGetLastError() == WSAEMSGSIZE) {
        // Winsock fills the buffer with the first part of the datagram and
        // then reports WSAEMSGSIZE instead of a length.  Linux returns the
        // copied length and raises MSG_TRUNC in msg_flags, so the failure is
        // translated instead of passed through to the guest (peer's
        // recvmsg selftest, 28/28).
        received = static_cast<int>(target_length);
        truncated = true;
    }
    if (received < 0) {
        int error = WSAGetLastError();
        if (g_net_trace.enabled) {
            net_trace_ts(); fprintf(stderr, "[net-trace] recvmsg(fd=%d) FAILED err=%d caller=%p\n", fd, error, caller);
            fflush(stderr);
        }
        set_errno_from_wsa(error);
        return -1;
    }
    if (g_net_trace.enabled) {
        net_trace_ts(); fprintf(stderr, "[net-trace] recvmsg(fd=%d) -> %d caller=%p\n", fd, received, caller);
        fflush(stderr);
    }
    if (header->name) header->name_length = static_cast<uint32_t>(address_length);
    guest_address(header->name, address_length);
    if (scattered) {
        size_t left = static_cast<size_t>(received);
        size_t offset = 0;
        for (size_t i = 0; i < iov_count && left; ++i) {
            size_t chunk = left < iov[i].length ? left : iov[i].length;
            memcpy(iov[i].base, bounce.data() + offset, chunk);
            offset += chunk;
            left -= chunk;
        }
    }
    // No ancillary data is produced, so the guest has to be told that the
    // control buffer is empty: its reader parses whatever is in there
    // otherwise (webrtc looks for a timestamp and the ECN marking).
    header->control_length = 0;
    header->flags = truncated ? 0x0020 /* bionic MSG_TRUNC */ : 0;
    return received;
}

// --- ARGENT (2026-12-09, issue #47): recvmmsg()/sendmmsg() ------------------
//
// game 1.26.70.3 imports both as strong undefined symbols, so dlopen of
// libminecraftpe.so fails until they resolve. Linux semantics for the batch:
// return the number of messages served; a failure before the first success
// returns -1 with errno, a failure after k successes returns k. The
// per-entry receive is exactly api_recvmsg; the per-entry send mirrors it
// with sendto (gather iovecs through the bounce buffer when scattered).
//
// The timespec* timeout of recvmmsg() applies to the whole batch on Linux;
// this port's guest sockets are non-blocking (select/poll driven), so a
// receive either lands immediately or reports EAGAIN and the batch ends -
// the timeout never becomes observable and is ignored here.
SHIM_SYSV ssize_t api_sendmsg(int fd, void* message, int flags) {
    (void)flags;
    ensure_wsa();
    const void* caller = SHIM_CALLER_ADDRESS();
    if (g_net_trace.enabled) {
        ++g_net_trace.sends;
        ++g_net_trace.ops;
        g_net_trace.announce(512u, "sendmsg");
    }
    auto* header = static_cast<GuestMsghdr*>(message);
    if (!header) { errno = EFAULT; return -1; }

    const size_t max_iovs = 16;
    size_t iov_count = header->iov_length;
    if (iov_count > max_iovs) { errno = EINVAL; return -1; }
    if (iov_count == 0) { errno = EMSGSIZE; return -1; }
    auto* iov = static_cast<GuestIovec*>(header->iov);
    if (!iov) { errno = EFAULT; return -1; }

    const char* source;
    size_t total = 0;
    std::vector<char> bounce;
    if (iov_count == 1) {
        source = static_cast<const char*>(iov[0].base);
        total = iov[0].length;
    } else {
        for (size_t i = 0; i < iov_count; ++i) total += iov[i].length;
        bounce.resize(total);
        size_t offset = 0;
        for (size_t i = 0; i < iov_count; ++i) {
            memcpy(bounce.data() + offset, iov[i].base, iov[i].length);
            offset += iov[i].length;
        }
        source = bounce.data();
    }
    if (total > 0x7ffff000) { errno = EMSGSIZE; return -1; }

    int sent = ::sendto(socket_of(fd), source, static_cast<int>(total), 0,
                        static_cast<const sockaddr*>(header->name),
                        header->name ? static_cast<int>(header->name_length) : 0);
    if (sent < 0) {
        int error = WSAGetLastError();
        if (g_net_trace.enabled) {
            net_trace_ts(); fprintf(stderr, "[net-trace] sendmsg(fd=%d) FAILED err=%d caller=%p\n", fd, error, caller);
            fflush(stderr);
        }
        set_errno_from_wsa(error);
        return -1;
    }
    if (g_net_trace.enabled) {
        net_trace_ts(); fprintf(stderr, "[net-trace] sendmsg(fd=%d) -> %d caller=%p\n", fd, sent, caller);
        fflush(stderr);
    }
    return sent;
}

SHIM_SYSV ssize_t api_recvmmsg(int fd, void* messages, unsigned int vlen, int flags, void* timeout) {
    (void)timeout; // see the block comment: unobservable for this guest
    ensure_wsa();
    const void* caller = SHIM_CALLER_ADDRESS();
    if (g_net_trace.enabled) {
        ++g_net_trace.recvmsgs;
        ++g_net_trace.ops;
        g_net_trace.announce(512u, "recvmmsg");
    }
    constexpr unsigned int kMaxVlen = 1024; // Linux UIO_MAXIOV
    if (vlen > kMaxVlen) { errno = EINVAL; return -1; }
    auto* vec = static_cast<GuestMmsghdr*>(messages);
    if (!vec) { errno = EFAULT; return -1; }
    unsigned int served = 0;
    while (served < vlen) {
        vec[served].msg_len = 0;
        ssize_t received = api_recvmsg(fd, &vec[served].hdr, flags);
        if (received < 0) {
            if (served == 0) return -1; // nothing served: report the error
            break; // Linux: return the messages served before the failure
        }
        vec[served].msg_len = static_cast<uint32_t>(received);
        ++served;
    }
    if (g_net_trace.enabled) {
        net_trace_ts(); fprintf(stderr, "[net-trace] recvmmsg(fd=%d) -> %u/%u caller=%p\n", fd, served, vlen, caller);
        fflush(stderr);
    }
    return static_cast<ssize_t>(served);
}

SHIM_SYSV ssize_t api_sendmmsg(int fd, void* messages, unsigned int vlen, int flags) {
    ensure_wsa();
    const void* caller = SHIM_CALLER_ADDRESS();
    if (g_net_trace.enabled) {
        ++g_net_trace.sends;
        ++g_net_trace.ops;
        g_net_trace.announce(512u, "sendmmsg");
    }
    constexpr unsigned int kMaxVlen = 1024; // Linux UIO_MAXIOV
    if (vlen > kMaxVlen) { errno = EINVAL; return -1; }
    auto* vec = static_cast<GuestMmsghdr*>(messages);
    if (!vec) { errno = EFAULT; return -1; }
    unsigned int served = 0;
    while (served < vlen) {
        vec[served].msg_len = 0;
        ssize_t sent = api_sendmsg(fd, &vec[served].hdr, flags);
        if (sent < 0) {
            if (served == 0) return -1;
            break;
        }
        vec[served].msg_len = static_cast<uint32_t>(sent);
        ++served;
    }
    if (g_net_trace.enabled) {
        net_trace_ts(); fprintf(stderr, "[net-trace] sendmmsg(fd=%d) -> %u/%u caller=%p\n", fd, served, vlen, caller);
        fflush(stderr);
    }
    return static_cast<ssize_t>(served);
}

SHIM_SYSV int api_getsockname(int fd, void* address, uint32_t* length) {
    ensure_wsa();
    int length_int = length ? static_cast<int>(*length) : 0;
    if (::getsockname(socket_of(fd), static_cast<sockaddr*>(address), length ? &length_int : nullptr)) {
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    if (length) *length = static_cast<uint32_t>(length_int);
    guest_address(address, length_int);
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
    guest_address(address, length_int);
    return 0;
}

SHIM_SYSV int api_getsockopt(int fd, int level, int option, void* value, uint32_t* length) {
    ensure_wsa();
    const void* caller = SHIM_CALLER_ADDRESS();
    // §110: translate the guest's level/option numbers (§103 defect: an
    // untranslated SOL_SOCKET=1 made every option fail with err=10022).
    const int host_level = host_sock_level(level);
    const int host_option = host_sock_option(level, option);
    const bool timeo = guest_sockopt_is_timeo(level, option);
    const bool want_error = level == kGuestSolSocket && option == 4 /* SO_ERROR */;
    // SO_RCVTIMEO/SO_SNDTIMEO: Winsock returns a DWORD of milliseconds, the
    // guest expects a 16-byte bionic timeval, so read into a scratch DWORD.
    DWORD timeout_ms = 0;
    void* host_value = value;
    int length_int = length ? static_cast<int>(*length) : 0;
    int host_length = length_int;
    if (timeo && value) {
        host_value = &timeout_ms;
        host_length = sizeof(timeout_ms);
    } else if (value && length && *length >= 1) {
        // §106: some Winsock options are returned as a 1-byte BOOL (e.g.
        // IPV6_V6ONLY) while the guest reads a 4-byte int, so the tail bytes
        // of the caller's buffer would stay stale.  Zero the scalar prefix;
        // options with a real struct (linger, ip_mreq) are overwritten by
        // the host call anyway.
        memset(value, 0, *length < 4 ? *length : 4);
    }
    const int result = ::getsockopt(socket_of(fd), host_level, host_option,
                                    static_cast<char*>(host_value),
                                    length ? &host_length : nullptr);
    const int wsa = result ? WSAGetLastError() : 0;
    if (g_net_trace.enabled) {
        ++g_net_trace.getsockopts;
        if (result) ++g_net_trace.sockopt_fail;
        ++g_net_trace.ops;
        net_trace_ts(); fprintf(stderr, "[net-trace] getsockopt(fd=%d level=%d opt=%d) -> %d err=%d caller=%p\n",
                fd, level, option, result, wsa, caller);
        fflush(stderr);
    }
    if (result) {
        set_errno_from_wsa(wsa);
        return -1;
    }
    if (timeo && value && length) {
        // Write the bionic timeval back, honouring the caller's buffer size.
        const uint32_t room = *length;
        const uint32_t written = room < 16 ? room : 16;
        char converted[16] = {0};
        ms_to_guest_timeval(timeout_ms, converted);
        memcpy(value, converted, written);
        *length = written;
    } else if (want_error && value && host_length >= 4) {
        // SO_ERROR carries a WSA code; the guest reads a Linux errno.
        int wsa_error = 0;
        memcpy(&wsa_error, value, sizeof(wsa_error));
        const int guest_error = guest_errno_from_wsa(wsa_error);
        memcpy(value, &guest_error, sizeof(guest_error));
        if (length) *length = static_cast<uint32_t>(host_length);
    } else if (length) {
        // §110: some Windows boolean options write only 1 byte and report
        // optlen=1 (measured on IPV6_V6ONLY: getsockopt writes a single 0x01
        // and len=1), while Linux writes the full 4-byte integer.  Zero-extend
        // the short write so an int read-back is valid (the guest's bytes
        // above the written prefix are stale otherwise: a -1 sentinel reads
        // back as 0xFFFFFF01 = -255).
        if (value && host_length > 0 && host_length < 4 && length_int >= 4) {
            memset(static_cast<char*>(value) + host_length, 0,
                   static_cast<size_t>(4 - host_length));
            host_length = 4;
        }
        *length = static_cast<uint32_t>(host_length);
    }
    return 0;
}

SHIM_SYSV int api_setsockopt(int fd, int level, int option, const void* value, uint32_t length) {
    ensure_wsa();
    const void* caller = SHIM_CALLER_ADDRESS();
    // §110: translate the guest's level/option numbers (§103 defect).
    const int host_level = host_sock_level(level);
    const int host_option = host_sock_option(level, option);
    // SO_RCVTIMEO/SO_SNDTIMEO: the guest passes a 16-byte bionic timeval,
    // Winsock takes a DWORD of milliseconds.
    DWORD timeout_ms = 0;
    const char* host_value = static_cast<const char*>(value);
    int host_length = static_cast<int>(length);
    if (guest_sockopt_is_timeo(level, option) && value && length >= 16) {
        timeout_ms = guest_timeval_to_ms(value);
        host_value = reinterpret_cast<const char*>(&timeout_ms);
        host_length = sizeof(timeout_ms);
    }
    const int result = ::setsockopt(socket_of(fd), host_level, host_option,
                                    host_value, host_length);
    const int wsa = result ? WSAGetLastError() : 0;
    if (g_net_trace.enabled) {
        ++g_net_trace.setsockopts;
        if (result) ++g_net_trace.sockopt_fail;
        ++g_net_trace.ops;
        g_net_trace.announce(1024u, "setsockopt");
        net_trace_ts(); fprintf(stderr, "[net-trace] setsockopt(fd=%d level=%d opt=%d) -> %d err=%d caller=%p\n",
                fd, level, option, result, wsa, caller);
        fflush(stderr);
    }
    if (result) {
        set_errno_from_wsa(wsa);
        return -1;
    }
    return 0;
}

SHIM_SYSV int api_getaddrinfo(const char* node, const char* service,
                              const void* hints, void** result) {
    ensure_wsa();
    // Windows ADDRINFOA is field-identical to bionic addrinfo on x64, but a
    // v6 family value still differs (guest 10 vs host 23, §92): the hints
    // are copied when they request AF_INET6, and every returned entry's
    // family fields are rewritten to the guest's constant.  The list stays
    // host-allocated; api_freeaddrinfo walks ai_next, whose layout matches.
    addrinfo host_hints;
    const addrinfo* hints_in = static_cast<const addrinfo*>(hints);
    if (hints_in && hints_in->ai_family == kGuestAfInet6) {
        host_hints = *hints_in;
        host_hints.ai_family = kHostAfInet6;
        hints_in = &host_hints;
    }
    int status = ::getaddrinfo(node, service, hints_in,
                               reinterpret_cast<addrinfo**>(result));
    if (status) { set_errno_from_wsa(WSAGetLastError()); return status; }
    for (addrinfo* it = *reinterpret_cast<addrinfo**>(result); it; it = it->ai_next) {
        if (it->ai_family == kHostAfInet6) it->ai_family = kGuestAfInet6;
        if (it->ai_addr && it->ai_addrlen >= sizeof(sockaddr_in6) &&
            it->ai_addr->sa_family == kHostAfInet6)
            it->ai_addr->sa_family = kGuestAfInet6;
    }
    return 0;
}

SHIM_SYSV void api_freeaddrinfo(void* info) {
    ::freeaddrinfo(static_cast<addrinfo*>(info));
}

SHIM_SYSV int api_getnameinfo(const void* address, uint32_t length, char* host,
                              uint64_t host_length, char* service, uint64_t service_length,
                              int flags) {
    ensure_wsa();
    sockaddr_storage scratch;
    int status = ::getnameinfo(host_address(address, length, &scratch), length, host,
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
    return ::InetPtonA(host_family(family), text, destination); // 1 ok, 0 invalid, -1 error
}

SHIM_SYSV const char* api_inet_ntop(int family, const void* source, char* destination,
                                    uint64_t size) {
    ensure_wsa();
    return ::InetNtopA(host_family(family), const_cast<void*>(source), destination,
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

// ARGENT 2026-12-02: readiness classification for the guest's poll()/select().
//
// The 39% loading stall leaves two host threads at 100% CPU inside Winsock's
// AFD ioctl (NtDeviceIoControlFile).  Two things in this file feed that
// loop:
//
//   1. fd_is_socket() calls getsockopt() on *every* descriptor, and
//      getsockopt() on a Winsock socket is one AFD ioctl, so a poll() over n
//      descriptors costs n ioctls - and api_select() asks twice per
//      descriptor.
//   2. A non-socket descriptor is reported as "ready" whether or not it holds
//      data, and when the set contains no socket at all the call returns
//      immediately.  A guest thread that polls a pipe which has no data yet
//      therefore spins: poll() says "ready", the non-blocking read() says
//      EAGAIN, and the loop starts over.
//
// Two opt-in arms, both off by default:
//
//   MCPELAUNCHER_POLL_WAIT=1  keeps the legacy answer but makes every call
//                            dwell at least MCPELAUNCHER_POLL_WAIT_MS, so
//                            the guest stops burning a core.
//   MCPELAUNCHER_POLL_REAL=1  reports the real readiness of pipes
//                            (PeekNamedPipe) and waits for them.  A pipe
//                            that stays empty past the wait budget falls
//                            back to the legacy answer, so the guest never
//                            sees an empty set (an empty epoll_wait(..., -1)
//                            made the guest shut down cleanly).
enum class FdKind { Invalid, Socket, Pipe, Other };

// Classifies a descriptor without spending an AFD ioctl on it when it is a
// pipe: PeekNamedPipe() answers for pipes and fails fast for everything
// else, so getsockopt() is only spent on descriptors that may be sockets.
FdKind classify_fd(int fd, bool& pipe_has_data, bool& pipe_broken,
                   unsigned long* pipe_avail = nullptr) {
    pipe_has_data = false;
    pipe_broken = false;
    if (pipe_avail)
        *pipe_avail = 0;
    intptr_t handle = _get_osfhandle(fd);
    if (handle == -1)
        return FdKind::Invalid;
    HANDLE h = reinterpret_cast<HANDLE>(handle);
    DWORD avail = 0;
    if (PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr)) {
        pipe_has_data = avail > 0;
        if (pipe_avail)
            *pipe_avail = avail;
        return FdKind::Pipe;
    }
    if (GetLastError() == ERROR_BROKEN_PIPE) {
        // The write end is gone: a read returns EOF, which linux reports as
        // "readable".
        pipe_broken = true;
        if (pipe_avail)
            *pipe_avail = 0;
        return FdKind::Pipe;
    }
    return fd_is_socket(fd) ? FdKind::Socket : FdKind::Other;
}

// The minimum time a poll()/select() call spends inside the shim when the
// throttle arm is on.
unsigned long poll_wait_slice_ms() {
    static const unsigned long ms = []() {
        const char* value = getenv("MCPELAUNCHER_POLL_WAIT_MS");
        if (!value || !*value)
            return 5ul;
        long parsed = strtol(value, nullptr, 10);
        if (parsed < 0)
            parsed = 0;
        if (parsed > 1000)
            parsed = 1000;
        return static_cast<unsigned long>(parsed);
    }();
    return ms;
}

// How long the real-readiness arm waits for an empty pipe before it falls
// back to the legacy answer.
unsigned long poll_real_cap_ms() {
    static const unsigned long ms = []() {
        const char* value = getenv("MCPELAUNCHER_POLL_REAL_MS");
        if (!value || !*value)
            return 50ul;
        long parsed = strtol(value, nullptr, 10);
        if (parsed < 0)
            parsed = 0;
        if (parsed > 1000)
            parsed = 1000;
        return static_cast<unsigned long>(parsed);
    }();
    return ms;
}

bool poll_wait_arm() {
    static const bool enabled = []() {
        const char* value = getenv("MCPELAUNCHER_POLL_WAIT");
        return value && *value && strcmp(value, "0") != 0;
    }();
    static bool announced = false;
    if (enabled && !announced) {
        announced = true;
        std::fprintf(stderr, "[shim-arm] poll_wait=on slice_ms=%lu\n", poll_wait_slice_ms());
        std::fflush(stderr);
    }
    return enabled;
}

bool poll_real_arm() {
    static const bool enabled = []() {
        const char* value = getenv("MCPELAUNCHER_POLL_REAL");
        return value && *value && strcmp(value, "0") != 0;
    }();
    static bool announced = false;
    if (enabled && !announced) {
        announced = true;
        std::fprintf(stderr, "[shim-arm] poll_real=on cap_ms=%lu\n", poll_real_cap_ms());
        std::fflush(stderr);
    }
    return enabled;
}

// 0 = off, 1 = real readiness with the legacy fallback for a pipe that stays
// empty, 2 = honest (an empty pipe is never reported as ready), 3 = linux
// semantics for a set that holds no socket: the call really blocks until a
// pipe becomes readable or the timeout expires, and the legacy fallback is
// not applied.
//
// Mode 1 is the safe one: the guest never sees an empty set, because an
// empty epoll_wait(..., -1) made the guest shut down cleanly.  Mode 2 is
// the linux behaviour and is the one that tells us whether the guest can
// make progress on a pipe that really is empty.  Mode 3 is mode 2 plus the
// wait that mode 2 leaves out: the guest's thread parks inside the call
// instead of being told "nothing is ready" right away.  A set that also
// holds a socket is capped in every mode, because a Winsock poll cannot
// watch a pipe at the same time.
int poll_real_mode() {
    static const int mode = []() {
        const char* value = getenv("MCPELAUNCHER_POLL_REAL");
        if (!value || !*value || strcmp(value, "0") == 0)
            return 0;
        if (strcmp(value, "2") == 0)
            return 2;
        if (strcmp(value, "3") == 0)
            return 3;
        return 1;
    }();
    static bool announced = false;
    if (mode && !announced) {
        announced = true;
        std::fprintf(stderr, "[shim-arm] poll_real=on mode=%d cap_ms=%lu\n",
                     mode, poll_real_cap_ms());
        std::fflush(stderr);
    }
    return mode;
}

// ARGENT 2026-12-02: an opt-in select() tracer that reports the *rate* of
// the guest's calls, not only a total.
//
// The 39% investigation needs three answers at once: how often the guest
// calls select(), what it waits on, and whether the wait really blocks.  A
// total alone cannot tell a guest that calls select once and parks inside
// the call from a guest that spins on it - that is exactly the difference
// the arms above produce, so the tracer has to show the rate.
//
//   MCPELAUNCHER_SELECT_TRACE=1  print the first six calls in detail and a
//                                summary (calls, rate, descriptor kinds)
//                                every 4096 calls.
bool select_trace_enabled() {
    static int v = [] {
        const char* e = getenv("MCPELAUNCHER_SELECT_TRACE");
        // ARGENT 2026-12-02: the tracer is opt-in.  The old test (off only
        // for the value "0") also turned it on when the variable was not set
        // at all, which put classify_fd() - a PeekNamedPipe or a getsockopt,
        // that is an AFD ioctl - on every descriptor of every select() of
        // every run, on the default path.  Only an explicit value turns the
        // tracer on now.
        return (e && e[0] && e[0] != '0') ? 1 : 0;
    }();
    return v == 1;
}

std::atomic<unsigned long long> g_select_trace_calls{0};
std::atomic<unsigned long long> g_select_trace_blocked{0};
std::atomic<unsigned long long> g_select_trace_timeouts{0};
std::atomic<unsigned long long> g_select_trace_pipe_data{0};
std::atomic<unsigned long long> g_select_trace_pipe_empty{0};
std::atomic<unsigned long long> g_select_trace_file{0};
std::atomic<unsigned long long> g_select_trace_socket{0};
std::atomic<unsigned long long> g_select_trace_unknown{0};

// The first call stamps the clock, so the summary can report the call rate
// (calls per second) instead of only a total.
std::chrono::steady_clock::time_point select_trace_t0() {
    static std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    return t0;
}

const char* select_trace_kind_name(FdKind kind, bool has_data, bool broken) {
    switch (kind) {
        case FdKind::Socket: return "socket";
        case FdKind::Pipe: return has_data ? "pipe-data" : (broken ? "pipe-broken" : "pipe-empty");
        case FdKind::Other: return "file";
        default: return "unknown";
    }
}

void select_trace_note_kind(FdKind kind, bool has_data) {
    switch (kind) {
        case FdKind::Socket: ++g_select_trace_socket; break;
        case FdKind::Pipe:
            if (has_data) ++g_select_trace_pipe_data; else ++g_select_trace_pipe_empty;
            break;
        case FdKind::Other: ++g_select_trace_file; break;
        default: ++g_select_trace_unknown; break;
    }
}

void select_trace_report(const char* what, unsigned long long fds) {
    const unsigned long long calls = (unsigned long long)g_select_trace_calls.load();
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                                         select_trace_t0()).count();
    std::fprintf(stderr,
                 "[select-trace] %s calls=%llu fds=%llu blocked=%llu timeouts=%llu "
                 "socket=%llu pipe-data=%llu pipe-empty=%llu file=%llu unknown=%llu "
                 "elapsed=%.1fs rate=%.1f/s\n",
                 what, calls, fds,
                 (unsigned long long)g_select_trace_blocked.load(),
                 (unsigned long long)g_select_trace_timeouts.load(),
                 (unsigned long long)g_select_trace_socket.load(),
                 (unsigned long long)g_select_trace_pipe_data.load(),
                 (unsigned long long)g_select_trace_pipe_empty.load(),
                 (unsigned long long)g_select_trace_file.load(),
                 (unsigned long long)g_select_trace_unknown.load(),
                 elapsed, elapsed > 0.0 ? (double)calls / elapsed : 0.0);
    std::fflush(stderr);
}

// Keeps a call inside the shim for at least the throttle slice, so a guest
// that polls in a loop cannot spin the core.
void poll_throttle(ULONGLONG started, unsigned long slice_ms) {
    if (!slice_ms)
        return;
    ULONGLONG now = GetTickCount64();
    if (now < started)
        return;
    ULONGLONG elapsed = now - started;
    if (elapsed >= slice_ms)
        return;
    Sleep(static_cast<DWORD>(slice_ms - elapsed));
    guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
}

SHIM_SYSV int api_poll(void* fds, unsigned long count, int timeout) {
    wait_trace wt("poll");
    // ARGENT 2026-12-02: the guest call site has to be captured here, inside
    // the shim function: a helper's return address would point into the shim.
    const void* caller = SHIM_CALLER_ADDRESS();
    if (!fds || count == 0)
        return 0;
    ensure_wsa();
    auto* entries = static_cast<GuestPollFd*>(fds);
    std::vector<WSAPOLLFD> sockets;
    std::vector<size_t> socket_index;
    std::vector<size_t> pipe_index; // descriptors that wait for pipe data
    if (g_net_trace.enabled) {
        ++g_net_trace.polls;
        ++g_net_trace.ops;
        g_net_trace.poll_fds += count;
        g_net_trace.announce(1u, "poll");
        // The client is killed rather than shut down when the acceptance run
        // ends, so the summary is also printed periodically.
        g_net_trace.maybe_report();
    }
    const int real_mode = poll_real_mode();
    const bool throttle_arm = poll_wait_arm();
    const unsigned long slice_ms = throttle_arm ? poll_wait_slice_ms() : 0;
    const ULONGLONG started = GetTickCount64();
    int trace_fd = -1;
    int trace_kind = -1;
    long trace_avail = -1;
    for (size_t i = 0; i < count; ++i) {
        entries[i].revents = 0;
        if (entries[i].fd < 0)
            continue;
        if (trace_fd < 0 && (spin_trace_enabled() || pipe_trace_enabled())) {
            // ARGENT 2026-12-02: the first descriptor of the set, for the
            // opt-in trace - it says *what* the guest waits on (a pipe with
            // no data, a socket, a regular file).
            bool has_data = false;
            bool broken = false;
            unsigned long avail = 0;
            FdKind kind = classify_fd(entries[i].fd, has_data, broken, &avail);
            trace_fd = entries[i].fd;
            trace_kind = kind == FdKind::Pipe ? 2
                       : kind == FdKind::Socket ? 1
                       : kind == FdKind::Other ? 0 : 3;
            trace_avail = kind == FdKind::Pipe ? static_cast<long>(avail) : -1;
            if (kind == FdKind::Pipe)
                pipe_trace_note_pipe(trace_fd);
        }
        if (real_mode) {
            bool has_data = false;
            bool broken = false;
            unsigned long avail = 0;
            FdKind kind = classify_fd(entries[i].fd, has_data, broken, &avail);
            if (kind == FdKind::Pipe) {
                // A pipe is only readable when it really holds data; a closed
                // writer makes the read return EOF, which is "readable".
                if (has_data || broken)
                    entries[i].revents = static_cast<short>(entries[i].events);
                else
                    pipe_index.push_back(i);
                continue;
            }
            if (kind != FdKind::Socket) {
                // A regular file is always ready for reading and writing.
                entries[i].revents = static_cast<short>(entries[i].events);
                continue;
            }
        } else if (!fd_is_socket(entries[i].fd)) {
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

    // ARGENT 2026-12-02: name the guest call site (opt-in).
    spin_trace_caller("poll", caller,
                      static_cast<unsigned long>(count),
                      static_cast<unsigned long>(sockets.size()),
                      trace_fd, trace_kind, trace_avail);

    // ARGENT 2026-12-02: scan the descriptor table for pipes every so often,
    // so the pipes the guest only *waits* on are found as well (opt-in).
    {
        static unsigned long snapshots = 0;
        if (pipe_trace_enabled() && ((++snapshots % 200) == 0))
            pipe_trace_snapshot();
    }

    if (!sockets.empty()) {
        int wait_ms = timeout;
        if (real_mode && !pipe_index.empty() && timeout < 0)
            wait_ms = static_cast<int>(poll_real_cap_ms());
        int result = WSAPoll(sockets.data(), static_cast<ULONG>(sockets.size()), wait_ms);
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
    } else if (real_mode && !pipe_index.empty()) {
        // Wait for the pipes to get data instead of reporting them ready.
        // Mode 3 waits for real (linux semantics), see poll_real_mode().
        int budget = timeout < 0 ? static_cast<int>(poll_real_cap_ms()) : timeout;
        const bool wait_forever = (real_mode == 3 && timeout < 0);
        if (budget < 0)
            budget = 0;
        int waited = 0;
        for (;;) {
            bool got = false;
            for (size_t idx : pipe_index) {
                bool has_data = false;
                bool broken = false;
                classify_fd(entries[idx].fd, has_data, broken);
                if (has_data || broken) {
                    entries[idx].revents = static_cast<short>(entries[idx].events);
                    got = true;
                }
            }
            if (got)
                break;
            if (!wait_forever && waited >= budget)
                break;
            int slice = wait_forever ? 20 : budget - waited;
            if (slice > 20)
                slice = 20;
            if (slice < 0)
                slice = 0;
            Sleep(static_cast<DWORD>(slice));
            waited += slice;
            guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
        }
    } else if (timeout > 0) {
        // Nothing to wait for: honour the timeout instead of returning at once.
        if (g_net_trace.enabled) ++g_net_trace.poll_nosocket_branch;
        Sleep(static_cast<DWORD>(timeout > 100 ? 100 : timeout));
        guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
    }

    if (real_mode && !pipe_index.empty()) {
        // Report the pipes that really became readable ...
        for (size_t idx : pipe_index) {
            if (entries[idx].revents)
                continue;
            bool has_data = false;
            bool broken = false;
            classify_fd(entries[idx].fd, has_data, broken);
            if (has_data || broken)
                entries[idx].revents = static_cast<short>(entries[idx].events);
        }
        if (real_mode == 1) {
            // ... and fall back to the legacy answer for the ones that stayed
            // empty, so the guest never sees an empty set.
            for (size_t idx : pipe_index) {
                if (!entries[idx].revents)
                    entries[idx].revents = static_cast<short>(entries[idx].events);
            }
        }
    }

    if (slice_ms)
        poll_throttle(started, slice_ms);

    int ready = 0;
    for (size_t i = 0; i < count; ++i) {
        if (entries[i].revents)
            ++ready;
    }
    if (g_net_trace.enabled) g_net_trace.poll_ready += (unsigned long long)ready;
    // ARGENT 2026-12-02: an empty result is the evidence for the guest's
    // clean-exit hypothesis (peer VOLTA2): a guest that waits for a pipe
    // which never becomes readable may read the empty set as end-of-stream.
    if (ready == 0)
        spin_trace_empty("poll", caller, timeout);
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
    // ARGENT 2026-12-02: the guest call site has to be captured here, inside
    // the shim function: a helper's return address would point into the shim.
    const void* caller = SHIM_CALLER_ADDRESS();
    ensure_wsa();
    if (g_net_trace.enabled) {
        ++g_net_trace.selects;
        ++g_net_trace.ops;
        g_net_trace.announce(256u, "select");
        g_net_trace.maybe_report();
    }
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

    // ARGENT 2026-12-02: the opt-in rate tracer.
    const bool trace_select = select_trace_enabled();
    unsigned long long trace_call = 0;
    if (trace_select) {
        trace_call = ++g_select_trace_calls;
        select_trace_t0(); // start the rate clock on the first call
        if (trace_call <= 6) {
            std::fprintf(stderr,
                         "[select-trace] call=%llu nfds=%d timeout_ms=%d read=%zu write=%zu except=%zu mode=%d\n",
                         trace_call, nfds, timeout_ms, read_list.size(), write_list.size(),
                         except_list.size(), poll_real_mode());
            std::fflush(stderr);
        }
    }

    std::vector<WSAPOLLFD> sockets;
    std::vector<int> socket_fd;
    std::vector<size_t> pipe_index; // indices into all
    std::vector<bool> ready(all.size(), false);
    const int real_mode = poll_real_mode();
    const bool throttle_arm = poll_wait_arm();
    const unsigned long slice_ms = throttle_arm ? poll_wait_slice_ms() : 0;
    const ULONGLONG started = GetTickCount64();
    // ARGENT 2026-12-02: the first descriptor of the set, for the opt-in
    // trace - it tells us *what* the guest waits on (pipe with no data, a
    // socket, a regular file).
    int trace_fd = -1;
    int trace_kind = -1;
    long trace_avail = -1;
    for (size_t j = 0; j < all.size(); ++j) {
        int fd = all[j];
        if (fd < 0)
            continue;
        bool wanted_read = std::find(read_list.begin(), read_list.end(), fd) != read_list.end();
        bool wanted_write = std::find(write_list.begin(), write_list.end(), fd) != write_list.end();
        if (trace_select) {
            bool has_data = false;
            bool broken = false;
            unsigned long avail = 0;
            FdKind kind = classify_fd(fd, has_data, broken, &avail);
            select_trace_note_kind(kind, has_data);
            if (trace_call <= 6) {
                std::fprintf(stderr, "[select-trace]   fd=%d kind=%s avail=%lu\n",
                             fd, select_trace_kind_name(kind, has_data, broken),
                             kind == FdKind::Pipe ? avail : 0ul);
            }
        }
        if (trace_fd < 0 && (spin_trace_enabled() || pipe_trace_enabled())) {
            // ARGENT 2026-12-02: the first descriptor of the set, for the
            // opt-in trace.
            bool has_data = false;
            bool broken = false;
            unsigned long avail = 0;
            FdKind kind = classify_fd(fd, has_data, broken, &avail);
            trace_fd = fd;
            trace_kind = kind == FdKind::Pipe ? 2
                       : kind == FdKind::Socket ? 1
                       : kind == FdKind::Other ? 0 : 3;
            trace_avail = kind == FdKind::Pipe ? static_cast<long>(avail) : -1;
            if (kind == FdKind::Pipe)
                pipe_trace_note_pipe(fd);
        }
        if (real_mode) {
            bool has_data = false;
            bool broken = false;
            unsigned long avail = 0;
            FdKind kind = classify_fd(fd, has_data, broken, &avail);
            if (kind == FdKind::Pipe) {
                // A pipe is writable unless the reader is gone, and readable
                // when it holds data (a closed writer means EOF).
                if (wanted_write)
                    ready[j] = true;
                if (wanted_read && (has_data || broken))
                    ready[j] = true;
                if (!ready[j])
                    pipe_index.push_back(j);
                continue;
            }
            if (kind != FdKind::Socket) {
                // Regular files are always ready for reading and writing.
                if (wanted_read || wanted_write)
                    ready[j] = true;
                continue;
            }
        } else if (!fd_is_socket(fd)) {
            // Regular files are always ready for reading and writing.
            if (wanted_read || wanted_write)
                ready[j] = true;
            continue;
        }
        WSAPOLLFD item = {};
        item.fd = static_cast<SOCKET>(_get_osfhandle(fd));
        bool wanted_except = std::find(except_list.begin(), except_list.end(), fd) != except_list.end();
        if (wanted_read) item.events |= POLLRDNORM;
        if (wanted_write) item.events |= POLLWRNORM;
        if (wanted_except) item.events |= POLLPRI;
        sockets.push_back(item);
        socket_fd.push_back(fd);
    }

    // ARGENT 2026-12-02: name the guest call site (opt-in).
    spin_trace_caller("select", caller,
                      static_cast<unsigned long>(all.size()),
                      static_cast<unsigned long>(sockets.size()),
                      trace_fd, trace_kind, trace_avail);

    // ARGENT 2026-12-02: scan the descriptor table for pipes every so often,
    // so the pipes the guest only *waits* on are found as well (opt-in).
    {
        static unsigned long snapshots = 0;
        if (pipe_trace_enabled() && ((++snapshots % 200) == 0))
            pipe_trace_snapshot();
    }

    if (!sockets.empty()) {
        if (g_net_trace.enabled) g_net_trace.select_socket_fds += sockets.size();
        int wait_ms = timeout_ms;
        if (real_mode && !pipe_index.empty() && timeout_ms < 0)
            wait_ms = static_cast<int>(poll_real_cap_ms());
        int result = WSAPoll(sockets.data(), static_cast<ULONG>(sockets.size()), wait_ms);
        guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
        if (result < 0) {
            set_errno_from_wsa(WSAGetLastError());
            return -1;
        }
        for (size_t i = 0; i < sockets.size(); ++i) {
            if (!sockets[i].revents)
                continue;
            if (g_net_trace.enabled) ++g_net_trace.select_ready;
            for (size_t j = 0; j < all.size(); ++j) {
                if (all[j] == socket_fd[i])
                    ready[j] = true;
            }
        }
    } else if (real_mode && !pipe_index.empty()) {
        // Wait for the pipes to get data instead of reporting them ready.
        // Mode 3 waits for real (linux semantics): the call blocks until a
        // pipe becomes readable or the timeout expires, and the legacy
        // fallback is not applied.  Modes 1 and 2 keep the capped wait, so a
        // guest that expects an answer sees one within the cap.
        int budget = timeout_ms < 0 ? static_cast<int>(poll_real_cap_ms()) : timeout_ms;
        const bool wait_forever = (real_mode == 3 && timeout_ms < 0);
        if (budget < 0)
            budget = 0;
        int waited = 0;
        if (trace_select) ++g_select_trace_blocked;
        for (;;) {
            bool got = false;
            for (size_t idx : pipe_index) {
                bool has_data = false;
                bool broken = false;
                classify_fd(all[idx], has_data, broken);
                bool wanted_read =
                    std::find(read_list.begin(), read_list.end(), all[idx]) != read_list.end();
                if ((wanted_read && (has_data || broken)) || ready[idx]) {
                    ready[idx] = true;
                    got = true;
                }
            }
            if (got)
                break;
            if (!wait_forever && waited >= budget) {
                if (trace_select) ++g_select_trace_timeouts;
                break;
            }
            int slice = wait_forever ? 20 : budget - waited;
            if (slice > 20)
                slice = 20;
            if (slice < 0)
                slice = 0;
            Sleep(static_cast<DWORD>(slice));
            waited += slice;
            guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
        }
    } else if (timeout_ms > 0) {
        Sleep(static_cast<DWORD>(timeout_ms > 100 ? 100 : timeout_ms));
        guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
    }

    if (real_mode && !pipe_index.empty()) {
        // Report the pipes that really became readable ...
        for (size_t idx : pipe_index) {
            if (ready[idx])
                continue;
            bool has_data = false;
            bool broken = false;
            classify_fd(all[idx], has_data, broken);
            bool wanted_read =
                std::find(read_list.begin(), read_list.end(), all[idx]) != read_list.end();
            if (wanted_read && (has_data || broken))
                ready[idx] = true;
        }
        if (real_mode == 1) {
            // ... and fall back to the legacy answer for the ones that stayed
            // empty, so the guest never sees an empty set.
            for (size_t idx : pipe_index) {
                if (ready[idx])
                    continue;
                bool wanted_read =
                    std::find(read_list.begin(), read_list.end(), all[idx]) != read_list.end();
                bool wanted_write =
                    std::find(write_list.begin(), write_list.end(), all[idx]) != write_list.end();
                if (wanted_read || wanted_write)
                    ready[idx] = true;
            }
        }
    }

    if (slice_ms)
        poll_throttle(started, slice_ms);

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
    if (trace_select && (trace_call % 4096) == 0)
        select_trace_report("summary", (unsigned long long)all.size());
    // ARGENT 2026-12-02: an empty result is the evidence for the guest's
    // clean-exit hypothesis (peer VOLTA2): a guest that waits for a pipe
    // which never becomes readable may read the empty set as end-of-stream.
    if (total == 0)
        spin_trace_empty("select", caller, timeout_ms);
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

// ARGENT (2026-12-04): read()/write() on a socket, and ioctl(FIONREAD).
//
// See socket_io.h for the whole story: the guest reads its UDP socket with
// read(), which the CRT cannot do, so the file layer hands the descriptor
// over to this one.
bool guest_fd_is_socket(int fd) {
    if (fd < 0)
        return false;
    SOCKET socket = socket_of(fd);
    if (socket == INVALID_SOCKET)
        return false;
    int type = 0;
    int length = sizeof(type);
    // A Winsock socket answers SO_TYPE; a file handle does not.
    return getsockopt(socket, SOL_SOCKET, SO_TYPE, reinterpret_cast<char*>(&type),
                      &length) == 0;
}

intptr_t guest_socket_read(int fd, void* data, size_t size) {
    ensure_wsa();
    const void* caller = SHIM_CALLER_ADDRESS();
    SOCKET socket = socket_of(fd);
    if (socket == INVALID_SOCKET) {
        errno = EBADF;
        return -1;
    }
    int result = ::recv(socket, static_cast<char*>(data), static_cast<int>(size), 0);
    if (g_net_trace.enabled) {
        // The counter is the same one api_recv() uses: from the outside a
        // read() on a socket and a recv() are the same event.
        ++g_net_trace.recvs;
        ++g_net_trace.ops;
        g_net_trace.announce(64u, "read(socket)");
        net_trace_ts(); fprintf(stderr, "[net-trace] read(fd=%d) -> %d caller=%p\n", fd, result, caller);
        fflush(stderr);
    }
    if (result < 0) {
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    return result;
}

intptr_t guest_socket_write(int fd, const void* data, size_t size) {
    ensure_wsa();
    const void* caller = SHIM_CALLER_ADDRESS();
    SOCKET socket = socket_of(fd);
    if (socket == INVALID_SOCKET) {
        errno = EBADF;
        return -1;
    }
    int result = ::send(socket, static_cast<const char*>(data), static_cast<int>(size), 0);
    if (g_net_trace.enabled) {
        ++g_net_trace.sends;
        ++g_net_trace.ops;
        g_net_trace.announce(128u, "write(socket)");
        net_trace_ts(); fprintf(stderr, "[net-trace] write(fd=%d) -> %d caller=%p\n", fd, result, caller);
        fflush(stderr);
    }
    if (result < 0) {
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    return result;
}

int guest_socket_pending(int fd, unsigned long* pending) {
    ensure_wsa();
    SOCKET socket = socket_of(fd);
    if (socket == INVALID_SOCKET) {
        errno = EBADF;
        return -1;
    }
    // The Windows spelling of FIONREAD.
    u_long count = 0;
    if (ioctlsocket(socket, FIONREAD, &count) != 0) {
        if (g_net_trace.enabled) {
            net_trace_ts(); fprintf(stderr, "[net-trace] FIONREAD(fd=%d) FAILED err=%d\n", fd,
                    WSAGetLastError());
            fflush(stderr);
        }
        set_errno_from_wsa(WSAGetLastError());
        return -1;
    }
    if (pending)
        *pending = count;
    if (g_net_trace.enabled) {
        net_trace_ts(); fprintf(stderr, "[net-trace] FIONREAD(fd=%d) -> %lu\n", fd, count);
        fflush(stderr);
    }
    return 0;
}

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
        {"sendmsg", (void*)api_sendmsg},
        {"recvmmsg", (void*)api_recvmmsg},
        {"sendmmsg", (void*)api_sendmmsg},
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
