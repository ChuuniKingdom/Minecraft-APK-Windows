#pragma once

// ARGENT 905 (2026-12-13): dump-all-threads hook for callers outside the
// crash path.  The stuck-request watchdog of lib_http_client.cpp calls this
// once per hung request so the log shows exactly where the worker sits (curl
// resolver, connect/TLS, or a guest callback that never returns).  The
// implementation lives in crash_trace.cpp and reuses its module-qualified
// address descriptions and raw stack scan.  The dump suspends every thread
// of the process twice for ~3 s in total; the watchdog therefore fires it at
// most a few times per run.
namespace crashtrace {

void dumpAllThreadsNow(const char *why);

}
