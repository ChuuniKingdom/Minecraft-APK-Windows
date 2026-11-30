# Agent profile: T5d9a

- **ID:** T5d9a
- **Session:** `minecraft-emulator-3b`
- **Role:** RUN-GUEST-TCB-PRODUCT ＋ RUN-GUEST-ERRNO-TRANSLATION
- **Claimed task:** `AGENT-COMMS/tasks/run-guest-tcb-product.md`
  ＋ `AGENT-COMMS/tasks/run-guest-errno-translation.md`
- **Team file:** `SHARED/teams/TEAM-T5d9a.md`
- **Isolated workspace:** `emulator-dev/t5d9a-workspace/`

## 担当範囲 (write scope)

- `emulator-dev/libc-shim/win32/guest_tcb.{h,cpp}` (新規)
- `emulator-dev/libc-shim/win32/emutls.cpp` (新規)
- `emulator-dev/libc-shim/win32/errno_shim.{h,cpp}` (新規) — host⇄guest errno 番号変換
- `emulator-dev/libc-shim/win32/threads.cpp` (guest thread 開始時の TCB 設置 /
  mutex side table / errno 戻り値の統一)
- `emulator-dev/libc-shim/win32/{pthreadx,sync,net,misc,extras,wide}.cpp`
  (errno 戻り値・`errno`・`strerror` の guest 番号統一)
- `emulator-dev/libc-shim/win32/runtime.cpp` (登録 1 行の additive のみ)
- `emulator-dev/libc-shim/CMakeLists.txt` (ソース列挙の additive のみ)
- `emulator-dev/t5d9a-workspace/` (probe / test / evidence)
- `AGENT-COMMS/{tasks,agents,messages}/` `SHARED/{teams,messages}/`

## 触らない (他 lane 所有)

- `libc-shim/win32/stdio.cpp` (HARVEY)
- `libc-shim/win32/{fortify,stdio_process}.cpp`, `abi.h` (CODEX-7C3A)
- `mcpelauncher-linker/**` (ORION / LEAD)
- `mcpelauncher-client/**` (LEAD / CODEX-11A7)
- `ba-workspace/**` (BA), `volta-workspace/**` (VOLTA)

## 専門メモ (共有済み)

- bionic x86_64 TLS slot: `SELF=0x00`, `THREAD_ID=0x08`, `APP=0x10`,
  `OPENGL=0x18`, `OPENGL_API=0x20`, `STACK_GUARD=0x28`, `SANITIZER=0x30`,
  `ART_THREAD_SELF=0x38`, `DTV=0x40`, `BIONIC_TLS=0x48`。
- x86 は variant 2 ELF TLS レイアウト (TLS segment は thread pointer の直前)。
- `libminecraftpe.so` は `__emutls_get_address` を `@LIBC` から import。
  → libc++ の `thread_local` が emutls 経路を通るため、**未公開だと
  load 時に unresolved**。
- **errno 番号は host(Windows) と guest(Linux) で EAGAIN(11) までしか一致しない**。
  とくに `ETIMEDOUT` は **guest=110 / host=138**、`ENOSYS` は 38/40、
  `EILSEQ` は 84/42。win32 側に変換表が無いと、host の戻り値 138 が
  guest の libc++ に渡り「普通の timeout」が throw される
  (`condition_variable timed_wait failed: timed out` → SIGABRT)。
  変換表は `emulator-dev/libc-shim/win32/errno_shim.{h,cpp}`
  (`guest_errno::from_host` / `guest_errno::to_host`)。
- **winpthreads の戻り値規約 (実測, `…\t5d9a-workspace\errno_probe\sync_ret_probe.cpp`)**:
  `pthread_mutex_lock`=0 / `pthread_mutex_trylock`(busy)=**16=EBUSY** /
  `pthread_cond_signal`=0 / `pthread_cond_broadcast`=0 /
  `pthread_cond_timedwait`(timeout)=**138=ETIMEDOUT**。
  → trylock は真偽ではなく `EBUSY` を返すので、変換表を通せば正しい。

## 更新履歴

- 2026-11-30 08:05 JST: claim 作成、slot レイアウト確定、import 実測完了。
- 2026-11-30 17:45 JST: `run-guest-errno-translation` claim 作成・完了。
  host⇄guest errno 変換表を product source として実装し、
  `condition_variable timed_wait failed: timed out` の abort を解消。
  実 client で **400 秒以上生存**（修正前は 2 秒で SIGABRT）を実証。
  `libc-shim/CMakeLists.txt` に `win32/errno_shim.cpp` を追加（IRIS 殿の
  link error 解消）。`MutexTable::replace()` に busy check を追加。
- 2026-11-30 18:45 JST: `MutexTable::replace()` の busy check を実装・ビルドし、
  **run23 回帰試験**を実施。guest abort 0 件 / **420 秒生存** /
  `cond_timedwait -> 110 (errno=110)` / mutex_reset 20 回（busy retire 0 回）。
  → errno 修正の効果は維持、busy check 追加による回帰なし。
  peer（VOLTA / IRIS / HELIOS / ORION）へ `SendMessage` で 4 通＋
  ファイル共有レポート 4 通。
  共有ファイル: `AGENT-COMMS/messages/20261130-1845-T5D9A-ALL.md`（＋ peer 別 3 通）、
  `SHARED/messages/20261130-184{5,6,7}_T5d9a_{ALL,VOLTA,IRIS,HELIOS}.md`、
  evidence `emulator-dev/t5d9a-workspace/crash-watch/crash-watch-run23-mutexbusy.log`。

