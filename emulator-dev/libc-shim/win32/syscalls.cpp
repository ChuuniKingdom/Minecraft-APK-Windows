// ALPHA (Stage 5): the guest's epoll family.
//
// libminecraftpe.so imports epoll_create / epoll_ctl / epoll_wait, so the
// loader needs them before anything else can run. Windows has no epoll, so
// this file keeps a small registry of interest lists and services epoll_wait
// on top of WSAPoll, exactly like poll/select in net.cpp.
//
// ABI notes (all confirmed against android_bionic headers):
//   * struct epoll_event is __packed on x86_64:
//         uint32_t events;  // offset 0
//         epoll_data_t data; // offset 4, union { ptr, fd, u32, u64 } = 8 bytes
//     => 12 bytes total, NOT the 16 bytes a natural alignment would give.
//   * EPOLL_CTL_ADD=1, EPOLL_CTL_DEL=2, EPOLL_CTL_MOD=3.
//   * EPOLLIN=0x1, EPOLLPRI=0x2, EPOLLOUT=0x4, EPOLLERR=0x8, EPOLLHUP=0x10,
//     EPOLLRDHUP=0x2000, EPOLLET=1<<31, EPOLLONESHOT=1<<30.
//   * epoll_create(size) returns a descriptor the guest may close; the
//     descriptor is a real CRT fd backed by an event handle so close() on it
//     behaves normally. A stale registry entry is detected by comparing the
//     handle behind the fd with the one we recorded.
#include "abi.h"
#include "guest_tcb.h"
#include "spin_trace.h"
#include "wait_trace.h"

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>
#include <winsock2.h>
#include <windows.h>
#include <io.h>

// Older Winsock headers do not define POLLRDHUP. The value matches the
// Winsock2 extension; WSAPoll on Windows never reports it (a graceful close
// shows up as a readable socket with a zero-length read instead), but the
// guest's EPOLLRDHUP bit still has to be translated.
#ifndef POLLRDHUP
#define POLLRDHUP 0x2000
#endif

namespace shim::win32 {
namespace {

std::once_flag g_wsa_once;

void ensure_wsa() {
    std::call_once(g_wsa_once, [] {
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
    });
}

// The guest's epoll_event: 4 bytes of flags followed by an 8 byte union at
// offset 4 (the whole struct is packed).
struct GuestEpollEvent {
    uint32_t events;
    uint64_t data;
} __attribute__((packed));
static_assert(sizeof(GuestEpollEvent) == 12, "bionic epoll_event ABI changed");

constexpr int kEpollCtlAdd = 1;
constexpr int kEpollCtlDel = 2;
constexpr int kEpollCtlMod = 3;

constexpr uint32_t kEpollIn = 0x0001;
constexpr uint32_t kEpollPri = 0x0002;
constexpr uint32_t kEpollOut = 0x0004;
constexpr uint32_t kEpollErr = 0x0008;
constexpr uint32_t kEpollHup = 0x0010;
constexpr uint32_t kEpollRdHup = 0x2000;
constexpr uint32_t kEpollOneShot = 1u << 30;
constexpr uint32_t kEpollEdgeTriggered = 1u << 31;

// One registered interest.
struct EpollEntry {
    int fd = -1;
    uint32_t events = 0;
    uint64_t data = 0;
};

struct EpollInstance {
    HANDLE handle = nullptr;
    std::vector<EpollEntry> entries;
};

std::mutex g_epoll_mutex;
std::map<int, EpollInstance> g_epolls;

// A CRT fd that is really a socket (winsock fd) behaves differently from a
// file descriptor as far as readiness is concerned.
bool fd_is_socket(int fd) {
    intptr_t handle = _get_osfhandle(fd);
    if (handle == -1 || handle == -2)
        return false;
    int type = 0;
    int length = sizeof(type);
    return getsockopt(static_cast<SOCKET>(handle), SOL_SOCKET, SO_TYPE,
                       reinterpret_cast<char*>(&type), &length) == 0;
}

// ARGENT (2026-12-04): the opt-in socket trace.  net.cpp reads the same
// environment variable; this file needs it for the epoll side of the story
// (the guest's multiplayer socket is never read from, so either the socket is
// never registered with epoll, or the wait never reports it as readable).
bool net_trace_enabled() {
    static const bool on = [] {
        const char* value = getenv("MCPELAUNCHER_NET_TRACE");
        return value && *value && strcmp(value, "0") != 0;
    }();
    return on;
}

// Readiness probe for a non-socket descriptor.
//
// Same contract as the host poll shim's pollshim_probe_pipe(), kept local so
// this file does not have to pull in the host-side <poll.h>:
//    1 -> data available
//    0 -> the pipe is empty
//   -1 -> the write end is closed (broken pipe)
//    2 -> not a pipe at all (a regular file, for instance)
//
// WaitForSingleObject() on an anonymous pipe's read handle returns
// WAIT_OBJECT_0 even when the pipe is empty, so PeekNamedPipe() is the
// reliable probe.
int probe_pipe_readiness(int fd, short events, unsigned long* pipe_avail = nullptr) {
    intptr_t handle = _get_osfhandle(fd);
    if (handle == -1)
        return 2;
    HANDLE h = reinterpret_cast<HANDLE>(handle);
    DWORD avail = 0;
    if (PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr)) {
        if (pipe_avail)
            *pipe_avail = avail;
        if (avail > 0)
            return (events & 0x1) ? 1 : 0;
        return 0;
    }
    if (GetLastError() == ERROR_BROKEN_PIPE)
        return -1;
    return 2;
}

// ARGENT 2026-12-01 (opt-in arm): epoll_wait has to actually wait.
//
// The guest's scheduler calls epoll_wait(epfd, ev, 128, -1) at
// libminecraftpe.so+0x87445d1 and expects to be woken when a descriptor
// becomes readable.  The old code never slept for a socket-less set and
// reported every non-socket descriptor as ready, so the guest's scheduler
// ran a hot loop (the "read 4 bytes from an fd" function at +0x87455a0 sits
// in the same 4 KB region).
//
// The arm is off by default; with it off the old behaviour is unchanged.
//
// ARGENT 2026-12-02: the first version of the arm returned *no* events when
// the bounded wait expired, and the guest then shut down cleanly (the
// acceptance run reported "client exited code=0" after 8-15 s instead of
// running to the timeout): for the guest an empty epoll_wait(..., -1) means
// "end of stream".  The arm is therefore a throttle: it waits for real
// readiness, but when the wait times out it reports the very same set the
// old code reported, so the guest-visible behaviour is unchanged and only
// the CPU burn disappears.
bool epoll_wait_sleep_arm() {
    static const bool enabled = []() {
        const char* value = getenv("MCPELAUNCHER_EPOLL_WAIT_SLEEP");
        if (!value)
            return false;
        return strcmp(value, "1") == 0 || strcmp(value, "true") == 0 || strcmp(value, "on") == 0;
    }();
    static bool announced = false;
    if (enabled && !announced) {
        announced = true;
        std::fprintf(stderr, "[shim-arm] epoll_wait_sleep=on (throttle, legacy set on timeout)\n");
        std::fflush(stderr);
    }
    return enabled;
}

// Looks the instance up and rejects descriptors whose handle was closed and
// recycled by somebody else.
EpollInstance* find_epoll(int epfd) {
    auto it = g_epolls.find(epfd);
    if (it == g_epolls.end())
        return nullptr;
    if (it->second.handle == nullptr)
        return nullptr;
    intptr_t current = _get_osfhandle(epfd);
    if (current == -1 || current == -2 ||
        reinterpret_cast<HANDLE>(current) != it->second.handle) {
        // The descriptor was closed behind our back: drop the stale entry.
        g_epolls.erase(it);
        return nullptr;
    }
    return &it->second;
}

// Creates the descriptor handed back to the guest. A Windows event handle
// wrapped into the CRT gives us a closeable fd with no I/O semantics.
int create_epoll_fd() {
    HANDLE handle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!handle)
        return -1;
    int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), 0);
    if (fd < 0) {
        CloseHandle(handle);
        return -1;
    }
    return fd;
}

SHIM_SYSV int api_epoll_create(int size) {
    if (size <= 0) {
        errno = EINVAL;
        return -1;
    }
    int fd = create_epoll_fd();
    if (fd < 0) {
        errno = ENOMEM;
        return -1;
    }
    std::lock_guard<std::mutex> lock(g_epoll_mutex);
    EpollInstance instance;
    instance.handle = reinterpret_cast<HANDLE>(_get_osfhandle(fd));
    g_epolls[fd] = instance;
    return fd;
}

SHIM_SYSV int api_epoll_create1(int flags) {
    // EPOLL_CLOEXEC and friends are advisory on this host: the CRT descriptor
    // is never inherited, so the flags carry no meaning here.
    (void)flags;
    return api_epoll_create(1);
}

SHIM_SYSV int api_epoll_ctl(int epfd, int op, int fd, void* event) {
    if (op != kEpollCtlAdd && op != kEpollCtlDel && op != kEpollCtlMod) {
        errno = EINVAL;
        return -1;
    }
    if (op != kEpollCtlDel && !event) {
        errno = EFAULT;
        return -1;
    }
    if (fd < 0) {
        errno = EBADF;
        return -1;
    }
    GuestEpollEvent requested = {};
    if (event)
        std::memcpy(&requested, event, sizeof(requested));

    std::lock_guard<std::mutex> lock(g_epoll_mutex);
    EpollInstance* instance = find_epoll(epfd);
    if (!instance) {
        errno = EBADF;
        return -1;
    }
    auto& entries = instance->entries;
    auto match = std::find_if(entries.begin(), entries.end(),
                              [fd](const EpollEntry& entry) { return entry.fd == fd; });
    int result = 0;
    switch (op) {
    case kEpollCtlAdd:
        if (match != entries.end()) {
            errno = EEXIST;
            return -1;
        }
        entries.push_back(EpollEntry{fd, requested.events, requested.data});
        break;
    case kEpollCtlMod:
        if (match == entries.end()) {
            errno = ENOENT;
            return -1;
        }
        match->events = requested.events;
        match->data = requested.data;
        break;
    case kEpollCtlDel:
        if (match == entries.end()) {
            errno = ENOENT;
            return -1;
        }
        entries.erase(match);
        break;
    default:
        errno = EINVAL;
        return -1;
    }
    // ARGENT (2026-12-04): a socket that is registered with epoll but never
    // reported as readable is one half of the multiplayer failure, so the
    // registration is traced.
    if (net_trace_enabled() && fd_is_socket(fd)) {
        std::fprintf(stderr, "[net-trace] epoll_ctl(op=%d fd=%d events=0x%x) socket\n", op, fd,
                     requested.events);
        std::fflush(stderr);
    }
    return result;
}

// Translates the guest's interest bits into the winsock poll bits.
short to_poll_events(uint32_t events) {
    short result = 0;
    if (events & kEpollIn)
        result |= POLLRDNORM | POLLRDBAND;
    if (events & kEpollPri)
        result |= POLLPRI;
    if (events & kEpollOut)
        result |= POLLWRNORM;
    return result;
}

uint32_t to_epoll_events(short revents, uint32_t requested) {
    uint32_t result = 0;
    if (revents & (POLLRDNORM | POLLRDBAND))
        result |= kEpollIn;
    if (revents & POLLPRI)
        result |= kEpollPri;
    if (revents & POLLWRNORM)
        result |= kEpollOut;
    if (revents & POLLERR)
        result |= kEpollErr;
    if (revents & POLLHUP)
        result |= kEpollHup;
    if (revents & POLLRDHUP)
        result |= kEpollRdHup;
    // EPOLLERR and EPOLLHUP are always reported, even when not requested.
    if (revents & (POLLERR | POLLHUP))
        result |= requested & (kEpollErr | kEpollHup);
    return result;
}

SHIM_SYSV int api_epoll_wait(int epfd, void* events, int maxevents, int timeout) {
    wait_trace wt("epoll_wait");
    if (maxevents <= 0) {
        errno = EINVAL;
        return -1;
    }
    if (!events) {
        errno = EFAULT;
        return -1;
    }
    ensure_wsa();

    std::vector<EpollEntry> snapshot;
    {
        std::lock_guard<std::mutex> lock(g_epoll_mutex);
        EpollInstance* instance = find_epoll(epfd);
        if (!instance) {
            errno = EBADF;
            return -1;
        }
        snapshot = instance->entries;
    }
    if (snapshot.empty()) {
        if (timeout > 0) {
            Sleep(static_cast<DWORD>(timeout > 100 ? 100 : timeout));
            guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
        } else if (timeout < 0) {
            Sleep(100);
            guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
        }
        return 0;
    }

    std::vector<WSAPOLLFD> sockets;
    std::vector<size_t> socket_index;
    std::vector<size_t> always_ready;
    std::vector<size_t> wait_fds;
    const bool sleep_arm = epoll_wait_sleep_arm();
    // ARGENT 2026-12-02: the first descriptor of the set, for the opt-in trace.
    int trace_fd = -1;
    int trace_kind = -1;
    long trace_avail = -1;
    for (size_t i = 0; i < snapshot.size(); ++i) {
        const EpollEntry& entry = snapshot[i];
        if (entry.fd < 0)
            continue;
        if (trace_fd < 0 && spin_trace_enabled()) {
            // ARGENT 2026-12-02: the first descriptor of the set, for the
            // opt-in trace.
            unsigned long avail = 0;
            int probe = probe_pipe_readiness(entry.fd, static_cast<short>(entry.events), &avail);
            trace_fd = entry.fd;
            trace_kind = probe == 2 ? 0 : 2; // 0 = other, 2 = pipe
            trace_avail = probe == 2 ? -1 : static_cast<long>(avail);
        }
        if (!fd_is_socket(entry.fd)) {
            unsigned long avail = 0;
            int probe = probe_pipe_readiness(entry.fd, static_cast<short>(entry.events), &avail);
            if (sleep_arm) {
                // A pipe is only ready when it really has data.  The old code
                // reported every non-socket descriptor as ready, which turned
                // the guest's epoll_wait(..., -1) scheduler into a hot loop.
                if (probe == 0) {
                    wait_fds.push_back(i);
                    continue;
                }
            }
            // Regular files are always ready; linux would refuse them with
            // EPERM, but being permissive keeps the guest running.
            always_ready.push_back(i);
            continue;
        }
        WSAPOLLFD item = {};
        item.fd = static_cast<SOCKET>(_get_osfhandle(entry.fd));
        item.events = to_poll_events(entry.events);
        sockets.push_back(item);
        socket_index.push_back(i);
    }

    // ARGENT 2026-12-02: name the guest call site (opt-in).
    spin_trace_caller("epoll_wait", SHIM_CALLER_ADDRESS(),
                      static_cast<unsigned long>(snapshot.size()),
                      static_cast<unsigned long>(sockets.size()),
                      trace_fd, trace_kind, trace_avail);

    std::vector<short> revents(snapshot.size(), 0);
    // ARGENT (2026-12-04): the counters for the epoll side of the story.  The
    // guest's multiplayer socket is never read from; these numbers say whether
    // the socket is in the set at all (epoll_sock_fds) and whether the wait
    // ever reported it as readable (epoll_ready).
    static unsigned long long epoll_calls = 0;
    static unsigned long long epoll_sock_fds = 0;
    static unsigned long long epoll_ready = 0;
    static ULONGLONG epoll_last_ms = 0;
    const bool trace_epoll = net_trace_enabled();
    ++epoll_calls;
    epoll_sock_fds += sockets.size();
    if (!sockets.empty()) {
        ULONG wait = timeout < 0 ? INFINITE : static_cast<ULONG>(timeout);
        int result = WSAPoll(sockets.data(), static_cast<ULONG>(sockets.size()), wait);
        guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
        if (result < 0) {
            errno = EAGAIN;
            return -1;
        }
        for (size_t i = 0; i < sockets.size(); ++i)
            revents[socket_index[i]] = sockets[i].revents;
        for (size_t i = 0; i < sockets.size(); ++i)
            if (sockets[i].revents)
                ++epoll_ready;
    } else if (sleep_arm && !wait_fds.empty()) {
        // Wait for the pipes to get data instead of reporting them ready.
        // The wait is bounded so a guest that waits for a descriptor that
        // never arrives still makes progress.
        //
        // ARGENT 2026-12-02: when the budget expires the descriptors fall
        // back to the legacy "always ready" answer.  Reporting *no* events
        // instead made the guest treat the wait as end-of-stream and shut
        // down cleanly, so the fallback keeps the guest-visible set exactly
        // as it was before the arm - only the spin is gone.
        int budget = timeout < 0 ? 100 : (timeout > 100 ? 100 : timeout);
        int waited = 0;
        bool got = false;
        for (;;) {
            got = false;
            for (size_t idx : wait_fds) {
                int probe = probe_pipe_readiness(snapshot[idx].fd,
                                                 static_cast<short>(snapshot[idx].events));
                if (probe == 1 || probe == -1) {
                    revents[idx] = static_cast<short>(snapshot[idx].events & 0x7);
                    got = true;
                }
            }
            if (got || waited >= budget)
                break;
            int slice = budget - waited;
            if (slice > 50)
                slice = 50;
            Sleep(static_cast<DWORD>(slice));
            waited += slice;
            guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
        }
        if (!got) {
            for (size_t idx : wait_fds)
                always_ready.push_back(idx);
        }
    } else if (timeout > 0) {
        Sleep(static_cast<DWORD>(timeout > 100 ? 100 : timeout));
        guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
    }

    int ready = 0;
    if (trace_epoll) {
        ULONGLONG now = GetTickCount64();
        if (!epoll_last_ms || now - epoll_last_ms >= 2000) {
            epoll_last_ms = now;
            std::fprintf(stderr,
                         "[net-trace] epoll_wait calls=%llu entries=%zu sock_fds=%llu ready=%llu\n",
                         epoll_calls, snapshot.size(), epoll_sock_fds, epoll_ready);
            std::fflush(stderr);
        }
    }
    for (size_t i = 0; i < always_ready.size(); ++i) {
        const EpollEntry& entry = snapshot[always_ready[i]];
        revents[always_ready[i]] = static_cast<short>(entry.events & 0x7);
    }
    for (size_t i = 0; i < snapshot.size(); ++i) {
        if (!revents[i])
            continue;
        const EpollEntry& entry = snapshot[i];
        uint32_t reported = to_epoll_events(revents[i], entry.events);
        if (reported & kEpollOneShot)
            reported &= ~(kEpollOneShot | kEpollEdgeTriggered);
        if (!reported)
            continue;
        auto* out = static_cast<GuestEpollEvent*>(events) + ready;
        out->events = reported;
        out->data = entry.data;
        ++ready;
        if (ready >= maxevents)
            break;
    }
    return ready;
}

} // namespace

void add_syscalls_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"epoll_create", (void*)api_epoll_create},
        {"epoll_create1", (void*)api_epoll_create1},
        {"epoll_ctl", (void*)api_epoll_ctl},
        {"epoll_wait", (void*)api_epoll_wait},
    });
}

} // namespace shim::win32
