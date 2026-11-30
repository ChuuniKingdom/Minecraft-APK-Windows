# MCEmulator - Windows Port Report

Generated: 2026-11-28T17:50:09

## Toolchain

- git : OK (C:\Program Files\Git\cmd\git.exe)
- cmake : OK (C:\Program Files\CMake\bin\cmake.exe)
- ninja : MISSING
- python : OK (C:\Users\GALLERIA_USER\AppData\Local\Programs\Python\Python310\python.exe)
- msvc : OK (Visual Studio Community 2026)

## Sources

- mcpelauncher-core : OK
- mcpelauncher-client : OK
- game-window : OK
- libc-shim : OK
- android_bionic : OK
- mcpelauncher-linker : OK
- fake-jni : OK
- baron : OK
- mcpelauncher-common : OK
- minecraft-symbols : OK
- minecraft-imported-symbols : OK
- mcpelauncher-elfinfo : OK
- mcpelauncher-apkinfo : OK

## Windows blocker scan (count of code sites per repository)

| repository | __linux__ / __unix__ guards | __APPLE__ guards | epoll (Linux event loop) | pthread-specific calls | dlopen/dlsym | /proc filesystem reads | fork/daemon/process | unix domain sockets | memfd/shm/mmap anon | eventfd/timerfd | Unix headers (unistd/sys) | Signals (POSIX) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| mcpelauncher-core | 0 | 11 | 0 | 0 | 31 | 0 | 1 | 0 | 0 | 0 | 3 | 17 |
| mcpelauncher-client | 4 | 24 | 0 | 4 | 45 | 3 | 3 | 0 | 0 | 0 | 6 | 0 |
| game-window | 0 | 6 | 0 | 0 | 1 | 1 | 0 | 0 | 0 | 0 | 1 | 0 |
| libc-shim | 29 | 38 | 10 | 167 | 10 | 0 | 0 | 10 | 1 | 5 | 15 | 8 |
| android_bionic | 33 | 13 | 160 | 1736 | 643 | 148 | 382 | 51 | 77 | 163 | 408 | 210 |
| mcpelauncher-linker | 2 | 3 | 0 | 1 | 14 | 0 | 0 | 0 | 0 | 0 | 1 | 0 |
| fake-jni | 1 | 1 | 0 | 0 | 15 | 0 | 0 | 0 | 0 | 0 | 0 | 7 |
| baron | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| mcpelauncher-common | 0 | 3 | 0 | 6 | 0 | 1 | 0 | 0 | 0 | 0 | 2 | 0 |
| minecraft-symbols | 0 | 1 | 0 | 0 | 220 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| minecraft-imported-symbols | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| mcpelauncher-elfinfo | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 3 | 0 |
| mcpelauncher-apkinfo | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

