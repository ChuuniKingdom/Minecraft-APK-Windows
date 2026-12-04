# Task: ARGENT — land the in-flight recvmsg() implementation + socket/websocket trace

- Owner: current session `minecraft-emulator-6f` (continuing 6e/84's uncommitted work)
- Scope: libc-shim win32 socket receive path + websocket connect error logging
- Objective: commit the already-built, uncommitted changes so a peer's bulk
  commit cannot absorb them: real `api_recvmsg` (was ENOSYS stub), shared
  bionic msghdr ABI header, `MCPELAUNCHER_NET_TRACE` epoll_ctl socket trace,
  websocket connect-failure URL logging.
- Writeset: `emulator-dev/libc-shim/win32/net.cpp`,
  `emulator-dev/libc-shim/win32/misc.cpp`,
  `emulator-dev/libc-shim/win32/syscalls.cpp`,
  `emulator-dev/libc-shim/win32/guest_msg_abi.h` (new),
  `emulator-dev/mcpelauncher-client/src/jni/lib_http_client_websocket.cpp`
- Do not edit: BOARD.md wholesale (append only my row), other lanes' files.
- Acceptance: `ninja -C emulator-dev/build-stage5 -j2 bridge-libc.so
  mcpelauncher-client` exit 0 (already "no work to do" = built), then commit +
  push to origin/main after re-fetching.
