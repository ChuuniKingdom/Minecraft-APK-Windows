# Task: ARGENT — virtual /dev/null, /dev/zero and the random aliases (/dev/srandom, /dev/hwrng)

- Owner: ARGENT session `minecraft-emulator-9b` (this session). The recvmsg
  landing lane stays with `minecraft-emulator-6f` — I am not touching those
  files.
- Scope: §70/§72 leftover "残りの POSIX 専用デバイスの棚卸し". The guest
  references `/dev/null` (libmaesdk + bionic `libc_init_common`), and
  libminecraftpe carries `/dev/srandom` + `/dev/hwrng` strings (llvm-strings
  scan in `SHARED/messages/20261204_ARGENT_ALPHA9_RELEASE.md`). `/proc` and
  `/sys` are already covered by the rewrite table in `main.cpp`.
- Objective: route the guest's opens of `/dev/null` (sink: write discards,
  read EOF), `/dev/zero` (read fills zeros, preventive — no guest reference
  found) and `/dev/srandom` + `/dev/hwrng` (aliases of the existing virtual
  urandom) through the `dev_random` layer, which already provides the
  descriptor bookkeeping and the NUL-backed character device.
- Writeset (dev_random lane only):
  `emulator-dev/libc-shim/win32/dev_random.{h,cpp}`,
  the 5 existing hook sites (`files.cpp`, `stdio.cpp`, `fortify.cpp`,
  `misc.cpp`, — read/fstat/lseek/open/fopen/__open_2/syscall-read),
  new selftest `emulator-dev/tools/dev_null_selftest.cpp`.
- Do not edit: net.cpp / misc.cpp net-trace hunks (6f's lane), BOARD.md rows
  other than mine, other agents' files.
- Acceptance: `ninja -C build-stage5 mcpelauncher-client` exit 0, new selftest
  all-green (open/write/read/fstat/lseek per device), existing
  `dev_random_selftest` still 25/25, report pair + BOARD row.
- Status: **DONE 2026-12-04** — commit `e0e75eb` (code) + `dbdccc5` (report
  pair / BOARD §81 row), both pushed. dev_null_selftest 64/64 OK,
  dev_random_selftest 25/25. Lane free.
