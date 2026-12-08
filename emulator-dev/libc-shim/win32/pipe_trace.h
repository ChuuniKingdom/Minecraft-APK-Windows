#pragma once

// ARGENT 2026-12-02: opt-in pipe-traffic tracer.
//
// After the select() spin was pinned down, the remaining question was what
// the guest actually waits for: the hot loop polls two pipes (fd 8 and fd 10,
// read ends) that stay empty, so the question is whether anything ever
// writes to them.
//
//   MCPELAUNCHER_PIPE_TRACE=1
//
// Three things are recorded:
//
//   * every descriptor whose handle is a pipe (FILE_TYPE_PIPE) - found by a
//     periodic snapshot of the CRT descriptor table, so a pipe that the guest
//     only *polls* (and never reads) is still seen;
//   * every read()/write() on such a descriptor, with the guest call site
//     that issued it;
//   * the name of the pipe, so the two ends of the same pipe can be paired
//     (the CRT creates an anonymous pipe as a named pipe with a unique name,
//     and both ends carry that name).
//
// The summary is printed periodically and once at exit, so a run that dies
// early still leaves the counters behind:
//
//   [pipe-trace] new pipe fd=8 name=\\.\pipe\msvcrt-1234-5678-1
//   [pipe-trace] op=write fd=9 req=4 result=4 avail=0 caller=0x7f2a1c40
//   [pipe-trace] summary fd=9 reads=0 writes=3 write_bytes=12 avail=0
//   [pipe-trace] pipe \\.\pipe\msvcrt-1234-5678-1 fds=8,9
//
// "avail" is the number of bytes PeekNamedPipe() finds waiting, so a pipe that
// holds data although no write was counted points at a producer outside the
// shim (the port's own code).
//
// The arm is off by default: with it off every hook reads one static bool and
// returns, and the default path is unchanged.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <windows.h>
#include <io.h>

#include "spin_trace.h"

namespace shim::win32 {

inline bool pipe_trace_enabled() {
    static const bool on = [] {
        const char* value = getenv("MCPELAUNCHER_PIPE_TRACE");
        return value && *value && strcmp(value, "0") != 0;
    }();
    return on;
}

// Per-descriptor counters.  Only pipes are recorded.
struct PipeTraceStat {
    int fd = -1;
    std::string name;       // pipe name, shared by the two ends
    unsigned long long events = 0;
    unsigned long long reads = 0;
    unsigned long long read_bytes = 0;
    unsigned long long writes = 0;
    unsigned long long write_bytes = 0;
    long long last_read_result = 0;
    long long last_write_result = 0;
    unsigned long long first_ms = 0;
    unsigned long long last_read_ms = 0;
    unsigned long long last_write_ms = 0;
    const void* last_read_caller = nullptr;
    const void* last_write_caller = nullptr;
    bool peeked = false;
    unsigned int last_peek_head = 0;
};

// The map and the mutex are heap-allocated so they outlive the static
// destructors: the exit handler below still has to be able to print.
inline std::mutex& pipe_trace_mutex() {
    static std::mutex* m = new std::mutex();
    return *m;
}

inline std::map<int, PipeTraceStat>& pipe_trace_map() {
    static std::map<int, PipeTraceStat>* m = new std::map<int, PipeTraceStat>();
    return *m;
}

// True when the descriptor's handle is a pipe.  A CRT fd that is not a pipe
// (a file, a socket) is ignored by the tracer.
inline bool pipe_trace_is_pipe(int fd) {
    if (fd < 0)
        return false;
    intptr_t handle = _get_osfhandle(fd);
    if (handle == -1)
        return false;
    return GetFileType(reinterpret_cast<HANDLE>(handle)) == FILE_TYPE_PIPE;
}

// Bytes waiting in the pipe right now (0 when the probe fails).
inline unsigned long pipe_trace_avail(int fd) {
    intptr_t handle = _get_osfhandle(fd);
    if (handle == -1)
        return 0;
    DWORD avail = 0;
    if (!PeekNamedPipe(reinterpret_cast<HANDLE>(handle), nullptr, 0, nullptr, &avail, nullptr))
        return 0;
    return avail;
}

// The name of the pipe behind a descriptor.  The CRT creates an anonymous pipe
// as a named pipe ("\\.\pipe\msvcrt-...") and opens the other end under the
// same name, so both ends report the same name and can be paired.
inline std::string pipe_trace_name(int fd) {
    intptr_t handle = _get_osfhandle(fd);
    if (handle == -1)
        return std::string();
    char buffer[512];
    DWORD length = GetFinalPathNameByHandle(reinterpret_cast<HANDLE>(handle), buffer,
                                            sizeof(buffer) / sizeof(buffer[0]) - 1, 0);
    if (length == 0 || length >= sizeof(buffer) / sizeof(buffer[0]))
        return std::string();
    buffer[length] = '\0';
    return std::string(buffer);
}

// Peeks the bytes waiting in a pipe **without consuming them** and prints the
// first word.  The caller holds the lock.
//
// The guest's GameActivity command pipe is the interesting one: it holds a
// 32 byte record whose first word is the command code (1 = finish, 6 = set
// text input state, ...).  PeekNamedPipe copies the bytes without removing
// them, so the probe does not change what the guest sees.
//
// The line is printed only when the head word changes, so a pipe that keeps
// the same record does not flood the log.
inline void pipe_trace_peek_locked(int fd, PipeTraceStat& stat) {
    intptr_t handle = _get_osfhandle(fd);
    if (handle == -1)
        return;
    unsigned char buffer[16] = {};
    DWORD read = 0;
    DWORD avail = 0;
    if (!PeekNamedPipe(reinterpret_cast<HANDLE>(handle), buffer, sizeof(buffer), &read, &avail,
                       nullptr))
        return;
    if (read == 0)
        return;
    unsigned int head = 0;
    std::memcpy(&head, buffer, read < sizeof(head) ? read : sizeof(head));
    if (stat.peeked && stat.last_peek_head == head)
        return;
    stat.peeked = true;
    stat.last_peek_head = head;
    std::fprintf(stderr, "[pipe-trace] peek fd=%d avail=%lu read=%lu head=0x%08x bytes=", fd,
                 avail, read, head);
    for (DWORD i = 0; i < read && i < 8; ++i)
        std::fprintf(stderr, "%02x", buffer[i]);
    std::fprintf(stderr, "\n");
    std::fflush(stderr);
}

// Prints one line per pipe and one line per pipe name.  The caller holds the
// lock.
inline void pipe_trace_report_locked() {
    std::map<std::string, std::string> by_name;
    for (auto& entry : pipe_trace_map()) {
        PipeTraceStat& stat = entry.second;
        std::fprintf(stderr,
                     "[pipe-trace] summary fd=%d name=%s reads=%llu read_bytes=%llu writes=%llu "
                     "write_bytes=%llu last_read_result=%lld last_write_result=%lld avail=%lu\n",
                     stat.fd, stat.name.c_str(), stat.reads, stat.read_bytes, stat.writes,
                     stat.write_bytes, stat.last_read_result, stat.last_write_result,
                     pipe_trace_avail(stat.fd));
        pipe_trace_peek_locked(stat.fd, stat);
        if (!stat.name.empty()) {
            std::string& list = by_name[stat.name];
            if (!list.empty())
                list += ",";
            list += std::to_string(stat.fd);
        }
    }
    for (auto& entry : by_name) {
        std::fprintf(stderr, "[pipe-trace] pipe %s fds=%s\n",
                     entry.first.c_str(), entry.second.c_str());
    }
    std::fflush(stderr);
}

inline void pipe_trace_report() {
    if (!pipe_trace_enabled())
        return;
    std::lock_guard<std::mutex> lock(pipe_trace_mutex());
    pipe_trace_report_locked();
}

inline void pipe_trace_atexit() {
    if (!pipe_trace_enabled())
        return;
    std::lock_guard<std::mutex> lock(pipe_trace_mutex());
    std::fprintf(stderr, "[pipe-trace] exit summary\n");
    pipe_trace_report_locked();
}

// Registers the exit handler once, the first time the tracer is used.
inline void pipe_trace_arm() {
    static bool registered = false;
    if (registered)
        return;
    registered = true;
    std::atexit(pipe_trace_atexit);
    std::fprintf(stderr, "[pipe-trace] pipe_trace=on\n");
    std::fflush(stderr);
}

// Remembers a descriptor that turned out to be a pipe.  The caller holds the
// lock.
inline void pipe_trace_register_locked(int fd) {
    auto& stats = pipe_trace_map();
    if (stats.find(fd) != stats.end())
        return;
    PipeTraceStat stat;
    stat.fd = fd;
    stat.name = pipe_trace_name(fd);
    stat.first_ms = GetTickCount64();
    stats.emplace(fd, stat);
    std::fprintf(stderr, "[pipe-trace] new pipe fd=%d name=%s\n", fd, stat.name.c_str());
    std::fflush(stderr);
}

// Notes a descriptor that the guest polls but never reads: without this the
// tracer would only ever see the pipes that carry traffic.
inline void pipe_trace_note_pipe(int fd) {
    if (!pipe_trace_enabled())
        return;
    pipe_trace_arm();
    std::lock_guard<std::mutex> lock(pipe_trace_mutex());
    if (pipe_trace_map().find(fd) != pipe_trace_map().end())
        return;
    if (!pipe_trace_is_pipe(fd))
        return;
    pipe_trace_register_locked(fd);
}

// Scans the CRT descriptor table for pipes.  This finds the pipes the guest
// only waits on - the ones with no traffic at all.
inline void pipe_trace_snapshot() {
    if (!pipe_trace_enabled())
        return;
    pipe_trace_arm();
    std::lock_guard<std::mutex> lock(pipe_trace_mutex());
    bool found = false;
    for (int fd = 0; fd < 256; ++fd) {
        if (!pipe_trace_is_pipe(fd))
            continue;
        found = true;
        pipe_trace_register_locked(fd);
    }
    static unsigned long snapshots = 0;
    ++snapshots;
    if (found && (snapshots % 20) == 0)
        pipe_trace_report_locked();
}

// Counts one read()/write() on a descriptor.  "caller" is the guest call site
// that issued the call (captured inside the shim function), so a write can be
// attributed to the guest code that produced it.
inline void pipe_trace_io(const char* op, int fd, size_t requested, long long result,
                          const void* caller) {
    if (!pipe_trace_enabled())
        return;
    pipe_trace_arm();
    std::lock_guard<std::mutex> lock(pipe_trace_mutex());
    if (pipe_trace_map().find(fd) == pipe_trace_map().end()) {
        if (!pipe_trace_is_pipe(fd))
            return; // not a pipe: not interesting
        pipe_trace_register_locked(fd);
    }
    PipeTraceStat& stat = pipe_trace_map()[fd];
    const unsigned long long now = GetTickCount64();
    ++stat.events;
    if (op[0] == 'r') {
        ++stat.reads;
        if (result > 0)
            stat.read_bytes += static_cast<unsigned long long>(result);
        stat.last_read_result = result;
        stat.last_read_caller = caller;
        stat.last_read_ms = now;
    } else {
        ++stat.writes;
        if (result > 0)
            stat.write_bytes += static_cast<unsigned long long>(result);
        stat.last_write_result = result;
        stat.last_write_caller = caller;
        stat.last_write_ms = now;
    }
    // The first few events are printed in full; after that only a periodic
    // summary, so a busy pipe cannot flood the log.
    if (stat.events <= 4 || (stat.events % 2000) == 0) {
        std::fprintf(stderr,
                     "[pipe-trace] op=%s fd=%d req=%zu result=%lld avail=%lu caller=0x%llx\n",
                     op, fd, requested, result, pipe_trace_avail(fd),
                     static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(caller)));
        if ((stat.events % 2000) == 0)
            pipe_trace_report_locked();
        else
            std::fflush(stderr);
    }
}

// A closed descriptor is forgotten: the number can be reused for a different
// kind of handle.
inline void pipe_trace_close(int fd) {
    if (!pipe_trace_enabled())
        return;
    std::lock_guard<std::mutex> lock(pipe_trace_mutex());
    auto& stats = pipe_trace_map();
    auto it = stats.find(fd);
    if (it == stats.end())
        return;
    std::fprintf(stderr, "[pipe-trace] close fd=%d reads=%llu writes=%llu\n",
                 fd, it->second.reads, it->second.writes);
    std::fflush(stderr);
    stats.erase(it);
}

} // namespace shim::win32
