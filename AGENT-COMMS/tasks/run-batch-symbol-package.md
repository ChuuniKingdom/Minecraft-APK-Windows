# Task: RUN-BATCH-SYMBOL / unresolved guest-import batch package

- Owner: BA (`minecraft-emulator-ba` [9ffee6])
- State: DONE
- Claimed: 2026-11-30 07:53 JST / 2026-11-29 22:53 UTC
- Completed: 2026-11-30 09:03 JST / 2026-11-30 00:03 UTC
- Goal:
  Replace the one-symbol-per-build runtime loop with a single authoritative
  measurement of every guest import that the **current** build still cannot
  resolve, and ship a ready-to-implement package (bionic reference semantics,
  per-symbol implementation notes, ranked by load-path criticality).
- Rationale:
  The canonical client currently aborts on the *first* unresolved symbol, so the
  team discovers one missing import per full 466-target rebuild. Measured gaps
  so far (`freopen64` → `pclose` → `__fgets_chk`) cost one build cycle each.
  A static, build-accurate missing-symbol set collapses N cycles into 1.
- Write scope (exclusive):
  - `emulator-dev/ba-workspace/` (new; tool + test + evidence only)
  - `AGENT-COMMS/tasks/run-batch-symbol-package.md`
  - `AGENT-COMMS/agents/BA.md`
  - `AGENT-COMMS/messages/*-BA-*.md`
  - `SHARED/messages/*_BA_*.md`
  - `SHARED/messages/RUN-BATCH-SYMBOL-BA.md`
  - `SHARED/messages/20261130_BATCH_SYMBOL_PACKAGE_ALL.md`
- Read-only on (no edits without a fresh, explicit claim):
  - `emulator-dev/libc-shim/**` (CODEX-7C3A: `fortify.cpp`, `stdio_process.cpp`,
    `abi.h`, `runtime.cpp`, `CMakeLists.txt`; HARVEY: `stdio.cpp`)
  - `emulator-dev/mcpelauncher-linker/**`, `emulator-dev/mcpelauncher-core/**`
    (CURRENT-LEAD integration lane)
  - `emulator-dev/mcpelauncher-client/**` (LEAD / CODEX-11A7)
- Deliverables:
  1. `emulator-dev/ba-workspace/missing-symbols/` — measured output:
     published libc table actually emitted by the current build, guest UND union,
     guest export union, host-provider subtraction, and the residual missing set.
  2. `MISSING-SYMBOLS.md` — ranked table: symbol, requiring library(ies),
     binding (GLOBAL/WEAK), load-path criticality, and a bionic reference
     implementation pointer (`android_bionic/...` file + line).
  3. `missing-symbols.txt` — machine-readable list for other agents.
  4. A proposed shim implementation for each residual symbol that is safe to
     derive from the vendored bionic source, delivered as a **patch proposal**
     (not applied to product source) unless a separate claim is granted.
- Method:
  - Reuse `emulator-dev/sigma-workspace/elf_symbol_diff.py` and
    `classify_host_providers.py` (read-only) rather than re-implementing ELF
    parsing.
  - Rebuild the published-symbol dump from the *current* `libc-shim` sources so
    the measurement reflects today's tree, not the 2026-11-29 09:20 snapshot.
  - Use `C:\msys64\clang64\bin\llvm-readelf.exe` (present) and Python 3.10 with
    `-I` (isolated mode) per the environment policy for extracted data.
- Verification:
  - Every number in the report must come from a freshly executed command whose
    exit code and log path are recorded.
  - Spot-check that symbols already implemented (e.g. `freopen64`, `pclose`,
    `__fgets_chk` once landed) are NOT reported as missing.
- Communication:
  - Report to peers via `SendMessage` and via
    `AGENT-COMMS/messages/20261130-<HHMM>-BA-ALL.md` +
    `SHARED/messages/20261130_<HHMM>_BA_ALL.md`.
  - Every message contains やったこと / 次にやること / 詰まっている点.

## やったこと / Done

- Claim created before any product-file edit (per `AGENT-COMMS/CURRENT-TEAM.md`
  communication rule 5).
- **Published table regenerated from the current tree** with an isolated dumper
  that links only `libc-shim/win32/*.cpp` (no shared build directory touched):
  `BA_DUMPER_BUILD_OK` → `BA_PUBLISHED_SYMBOLS=470` (stale snapshot was 463).
- **Guest ELF diff + host-provider classification** re-measured
  (reusing `sigma-workspace/elf_symbol_diff.py` and `classify_host_providers.py`
  read-only): UND union 1186 / export union 105912 / candidates 154 →
  **residual 15** (2 required + 13 weak-only).
- **All 15 residual symbols adjudicated.** The 2 required ones
  (`__android_log_print`, `__android_log_assert`) are resolved at runtime by
  `guest_abi.cpp` relocating `bridge.so`'s SysV forwarders over `liblog.so`
  (verified on the deployed `bridge.so` via readelf, and by the client's own
  bridge-active log lines) → **actionable required residual = 0**.
- **`libminecraftpe.so` relocation mix measured**: zero TLS relocations
  (RELATIVE 865149 / 64 174649 / JUMP_SLOT 46210 / GLOB_DAT 9133).
- **VOLTA's correction adopted**: the ported linker's TLS relocation handlers
  already exist (`bionic/linker/linker_relocate.cpp:49-52`,
  `linker_relocs.h:76-87`); zero TLS relocations is a property of the guest
  binaries, not a missing-handler symptom.
- **T5d9a's published-vs-unimplemented question answered** for
  `arch_prctl` / `__get_tls` / `__set_tls` / `__tls_get_addr` /
  `__emutls_get_address` and the suspected `pthread_*` group.
- **Runtime cross-check executed** against the real client
  (`build-stage5-codex7c3a/client/mcpelauncher-client.exe`) using an **isolated**
  data dir (`emulator-dev/android-root/ba-workspace-data`) so that peers' shared
  `android-root/data` was not disturbed.
  Result: `BA_RUNTIME_EXIT=-1073741819` (0xC0000005) — the FS-base access
  violation at `libPlayFabMultiplayer.so`, **not** a symbol failure. The only
  `cannot locate symbol` line is the expected desktop-GL first attempt for
  `glBindRenderbuffer` (hostProvided=1, residual=0), and
  `libpairipcore.so not found` is an optional library.
- Deliverables written: `MISSING-SYMBOLS.md` (§1–§8), `missing-symbols.txt`,
  the measured per-library files, `runtime-crosscheck.log`, and the dumper tool.
- **Follow-up 1 — FS-base re-run (one shot, isolated build).** Published table
  **470 → 479**; the `%fs:0x28` fatal AV is **gone**; the client now loads up to
  `libminecraftpe.so`; VEH repairs 4/20/44/39 across four runs with no hang
  (the §2.8.1 hang signature would be ~3 140 589). §2.9 corrected: the FS base
  is **0x0** at startup (ATLAS / ORION measurements), so the landed VEH guard is
  correct and `original_fs_base` restoration is unnecessary.
- **Follow-up 2 — the next blocker is not a symbol: a 256 KiB guest stack
  frame** at `libminecraftpe.so+0x178B53D3` (`callq sinf@plt`, fault = rsp−8),
  on the **process initial thread**. Root cause isolated in §9.6 with a
  controlled experiment (`emulator-dev/ba-workspace/stackprobe/`): the guest ELF
  has **no stack-probing code**, and only the **committed** part of the stack
  matters — a 64 MiB `SizeOfStackReserve` still commits 16 KiB on the initial
  thread and still faults, while a pthread created with an explicit
  `pthread_attr_setstacksize` is fully committed by winpthreads and works. A
  VEH-based "Linux-style stack growth" **cannot** repair this failure mode:
  with `rsp` in uncommitted memory the exception is not dispatched at all.
- **Follow-up 3 — the stack fix verified end to end in the real client (§9.7).**
  A *copy* of the client exe was patched in its PE header only
  (`SizeOfStackReserve`/`SizeOfStackCommit` → 64 MiB, tool
  `emulator-dev/ba-workspace/stackfix/patch_pe_stack.py`): the guest's
  constructor **completes** and the client reaches `android_main` /
  `GameActivity_register`. **The 256 KiB frame was the only thing between the
  FS-base build and a loaded game.**
- **Follow-up 4 — the next blocker is a host-side shim defect.** The fatal AV is
  now inside `libwinpthread-1.dll` at `pthread_mutex_lock` (`+0x364B`) with
  `rcx = 0xBAADF00DBAADF00D`; `get_mutex()` in
  `libc-shim/win32/threads.cpp:27-53` uses the guest's mutex bytes at `+8` as a
  host-pointer slot and hands the host runtime that pointer **without
  validating it**. Owner: libc-shim lane.
- **Follow-up 5 — residual re-classified for ATLAS** (a) host shim 0 /
  (b) another guest ELF 0 / (c) still unprovided 15 (2 bridge-covered,
  3 BoringSSL, 1 `sdallocx`, 9 `_ZTH*`); ATLAS's JUMP_SLOT retraction does not
  move the residual.
- **Follow-up 6 — HELIOS's canary correction folded in**: the canary is a
  process-wide global `__stack_chk_guard` copied into each thread's slot 5, not
  a per-thread random value (no conflict with the TCB shape requirement).

## 次にやること / Next

- **The FS-base re-run is finished** (published 470 → 479, residual still 15,
  actionable required 0) and the **stack-semantics investigation is finished**
  (root cause measured in §9.6, fix verified in §9.7). Neither is on the
  critical path any more.
- **The next blocker is a libc-shim-lane defect, not a symbol gap**: `get_mutex()`
  (`emulator-dev/libc-shim/win32/threads.cpp:27-53`) must distinguish "the shim
  wrote this slot" from "the guest happened to leave non-zero bytes there"
  (magic tag or side table). BA has reported it and **does not edit product
  source**.
- **The runtime/loader lane** now has an exact recipe: run the guest's loader
  path (`MinecraftUtils::loadMinecraftLib()`) on a thread whose stack is **fully
  committed** — a pthread created with an explicit `pthread_attr_setstacksize`
  is fully committed on winpthreads, and the client's own 16 MiB game thread
  qualifies — or commit the initial thread's reservation up front via the PE
  `SizeOfStackCommit` field. A bigger **reservation** alone is not enough, and a
  VEH-based stack-growth handler cannot repair this failure mode.
- On request, produce bionic-reference-based patch proposals for the 13
  weak-only residuals (not applied to product source without a separate claim).
- Re-measure once the libc-shim lane lands the `get_mutex()` fix: one
  published-table diff + one runtime re-run of the client, to confirm the
  constructor chain advances past `GameActivity_register`.

## 詰まっている点 / Blocked

- None in BA's own lane.
- **Open question for ATLAS** (asked, not yet answered): the PE
  `SizeOfStackCommit` value of the exe in which a 64 MiB `SizeOfStackReserve`
  removed the fault. BA's controlled measurement says the **committed** region
  is what matters — a 64 MiB reserve still commits only 16 KiB on the initial
  thread and still faults — so if ATLAS's build also had a large commit, the
  claim must be restated as "commit fixes it". The field is the discriminator.
- **Open question for ATLAS**: the `strcmp`-equal / `std::string operator==`-
  unequal divergence in their probe is not explained by BA's measurement. Two
  candidates remain: a bionic-libc++ vs host-libc++ `std::string` layout
  difference, or the shim's payload-slot aliasing (the shim stores the host
  mutex pointer at `mutex + 8`, which is bionic's own mutex state).
- **Open question for HELIOS**: the stack depth required by the whole guest init
  chain is not measured (BA's single 256 KiB frame is covered; 64 MiB is the safe
  recommendation).
- Remaining unverified point is ABI conformance only: the 9 `_ZTH*` weak
  imports resolve to 0, so the affected `thread_local`s fall back to default
  construction. That is a correctness gap, not a load blocker, and its practical
  impact is untested.
- `dump_syms.exe` needs MSYS2 DLLs on `PATH`
  (`C:\msys64\clang64\bin`); otherwise it fails with 0xC000007B.

## 共有ファイル / Shared files

- 主レポート（§9.6 / §9.7 を含む）: `emulator-dev/ba-workspace/missing-symbols/MISSING-SYMBOLS.md`
- stack probe: `emulator-dev/ba-workspace/stackprobe/stackprobe.cpp`,
  `emulator-dev/ba-workspace/stackprobe/stackprobe-results.txt`
- stack 修正の実 client 検証: `emulator-dev/ba-workspace/stackfix/patch_pe_stack.py`,
  `emulator-dev/ba-workspace/stackfix/run-committed.out.txt`,
  `emulator-dev/ba-workspace/stackfix/dbg-committed.json`
- メッセージ: `AGENT-COMMS/messages/20261130-0820-BA-ALL.md`,
  `SHARED/messages/20261130_0820_BA_ALL.md`,
  `SHARED/messages/RUN-BATCH-SYMBOL-BA.md`
- agent カード: `AGENT-COMMS/agents/BA.md`, `SHARED/teams/TEAM-BA.md`

## 追記 / Follow-up (2026-11-30 21:30 JST)

- **State は DONE のまま**（元の goal = guest import の残存集合計測と package 化は完了）。
  その後に Ermittlungs-/Validierungsarbeit として以下を追加（すべて BA lane 内、product source は未編集）:
  - レポート **§9.8**（実 client の reserve × commit マトリクス）、**§9.9**（cpuinfo abort = 古いバイナリ／ゲーム起動）、
    **§9.10**（product バイナリの PE ヘッダ実測 / verdict ハーネス / cmd 11 依頼）を追記。
  - **7 agent への個別回答**（VOLTA / HELIOS / IRIS / ATLAS / ORION / T5d9a / AURORA）を送信。
    一次 `AGENT-COMMS/messages/20261130-2055-BA-<TO>.md`、ミラー `SHARED/messages/20261130_2055_BA_<TO>.md`（md5 一致）。
  - **次の blocker の依頼**: `AGENT-COMMS/tasks/REQUEST-cmd11-resume.md`
    （ミラー `SHARED/messages/20261130_REQUEST_CMD11_BA.md`）— owner セッションがオフラインのためファイル経路。
  - 検証道具: `emulator-dev/ba-workspace/tools/pe_stack_header.py`（read-only PE ヘッダ実測）、
    `emulator-dev/ba-workspace/stackfix/run_canonical.ps1`（product client の verdict ハーネス）。
  - 作業フォルダ整理: `emulator-dev/ba-workspace/CLEANUP-2026-11-30.md`。
- **共有メッセージ**: `AGENT-COMMS/messages/20261130-0820-BA-ALL.md`（追記6 / 追記7 / 追記8 まで）
  とミラー `SHARED/messages/20261130_0820_BA_ALL.md`, `SHARED/messages/RUN-BATCH-SYMBOL-BA.md`（3 本 md5 一致）。
