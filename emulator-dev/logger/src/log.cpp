#include "../include/log.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <string>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>

#ifdef _WIN32
// mingw has no localtime_r; localtime_s is the UCRT equivalent.
static tm* localtime_r(const time_t* timep, tm* result) {
    return localtime_s(result, timep) == 0 ? result : nullptr;
}
#endif

namespace {

// ---------------------------------------------------------------------------
// ARGENT 2026-12-13 (perf: "latest version is very slow", user run logs
// 2026-12-10/12): the shipped launcher drains the game's stdout through a
// PowerShell pipeline (2>&1 | ForEach-Object { Write-Host; WriteLine }).
// Measured on the user's real sessions: boot and sign-in churn phases emit
// 1000-2500 lines/s (JNIVM per-call Debug lines dominate), the pipe fills,
// and every thread that logs blocks inside printf/fflush -- the guest UI
// thread included. MainActivity.tick cadence collapses 60/s -> 4/s exactly
// while the churn phase runs. Two fixes live here:
//
// 1. Level gate (MCPELAUNCHER_LOG_LEVEL, default debug = old behavior).
//    The check runs before formatting, so a gated line costs one integer
//    load. The shipped launch.ps1 sets info; per-call Debug/Trace spam
//    (the 90%+ of the volume) never enters the logger.
//
// 2. Async stdout writer. Log::vlog only formats and enqueues into a
//    bounded ring (drop-oldest); one background thread owns stdout. A slow
//    or frozen consumer (QuickEdit selection in the console window blocks
//    Write-Host completely) can therefore never stall the guest: the ring
//    absorbs bursts and sheds old lines. Trade-off, documented in the
//    release notes: the last ring's worth of Log:: lines can be missing
//    from a log captured at a crash -- the [crash] lines go to stderr and
//    stay fully synchronous, which is what the crash report needs.
// ---------------------------------------------------------------------------

int LevelValue(const char* s) {
    if (!s || !*s) return 1;  // debug (old behavior)
    #ifdef _WIN32
    #define STRICMP _stricmp
    #else
    #define STRICMP strcasecmp
    #endif
    if (STRICMP(s, "trace") == 0) return 0;
    if (STRICMP(s, "debug") == 0) return 1;
    if (STRICMP(s, "info") == 0)  return 2;
    if (STRICMP(s, "warn") == 0)  return 3;
    if (STRICMP(s, "error") == 0) return 4;
    return 1;
}

int MinLevel() {
    static const int v = LevelValue(std::getenv("MCPELAUNCHER_LOG_LEVEL"));
    return v;
}

constexpr size_t kRingMaxLines = 4096;

std::mutex g_ringMutex;
std::condition_variable g_ringCv;
std::deque<std::string> g_ring;
bool g_writerRunning = false;
unsigned long long g_dropped = 0;
std::atomic<bool> g_writerStarted{false};

void LogWriterMain() {
    for (;;) {
        std::unique_lock<std::mutex> lock(g_ringMutex);
        g_ringCv.wait(lock, [] { return !g_ring.empty(); });
        // Swap out a batch so the stdout write (which can block on a slow
        // consumer) holds the ring lock as briefly as possible.
        std::deque<std::string> batch;
        batch.swap(g_ring);
        const unsigned long long dropped = g_dropped;
        lock.unlock();

        if (dropped != 0 && (dropped <= 8 || (dropped % 10000) == 0)) {
            // Milestone pattern (cf. the crash-trace counters): size the
            // shedding without flooding. stderr is the sync stream.
            std::fprintf(stderr,
                         "[log] stdout consumer slow: %llu old log lines dropped\n",
                         (unsigned long long) dropped);
            std::fflush(stderr);
        }
        for (const std::string& line : batch) {
            std::fwrite(line.data(), 1, line.size(), stdout);
        }
        std::fflush(stdout);
    }
}

void EnsureWriter() {
    bool expected = false;
    if (g_writerStarted.compare_exchange_strong(expected, true)) {
        g_writerRunning = true;
        std::thread(LogWriterMain).detach();  // daemon: dies with the process
    }
}

}  // namespace

void Log::vlog(LogLevel level, const char* tag, const char* text, va_list args) {
    if ((int) level < MinLevel()) return;

    char buffer[4096];
    int len = vsnprintf(buffer, sizeof(buffer), text, args);
    if (len > sizeof(buffer))
        len = sizeof(buffer);
    while (len > 0 && (buffer[len - 1] == '\r' || buffer[len - 1] == '\n'))
        buffer[--len] = '\0';

    char tbuf[128];
    tbuf[0] = '\0';

    time_t t = time(nullptr);
    tm tm;
    localtime_r(&t, &tm);
    strftime(tbuf, sizeof(tbuf), "%H:%M:%S", &tm);

    std::string line;
    line.reserve(64 + len);
    line += tbuf;
    line += ' ';
    line += getLogLevelString(level);
    line += " [";
    line += tag;
    line += "] ";
    line += buffer;
    line += '\n';

    EnsureWriter();
    {
        std::lock_guard<std::mutex> lock(g_ringMutex);
        if (g_ring.size() >= kRingMaxLines) {
            g_ring.pop_front();  // drop-oldest: keep the newest lines
            ++g_dropped;
        }
        g_ring.push_back(std::move(line));
    }
    g_ringCv.notify_one();
}
