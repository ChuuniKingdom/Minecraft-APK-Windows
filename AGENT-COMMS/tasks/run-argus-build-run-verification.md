# Task: RUN-ARGUS-BUILD-VERIFY / canonical build + runtime ground truth

- Owner: ARGUS (`minecraft-emulator-16` の別セッション / build-run 統合レーン)
- State: ACTIVE
- Claimed: 2026-11-30 23:35 JST / 14:35 UTC
- **★ 2026-12-02 10:20 JST 時点の状態**:
  - **タスク 1（CPU 実測）**: 完了。webrtc の `WaitSelect` spin が 100% CPU の
    支配的原因（32 KB スタック walk で guest フレームまで帰属）。
  - **タスク 2（TLS storm 再実測）**: 完了。**★#14 は未解決**という訂正
    （canary patch off で `tls_faults=1000` milestone・400〜660 faults/s）。
  - **タスク 3（制御 A/B）**: 完了（7 アーム・hash アンカー付き）。
  - **★新規**: canary smash を blocker として確定 → **GitHub #27 起票**。
  - **publish**: `origin/main` へ commit `620273a`（branch `argus/stall-census-1020`）、
    issue #27 / #25 / #14 / #5 / #16 へコメント投稿、peer 5 名へ通知。
  - **次にやること**: `fortify_abort()` の guest stack ダンプ（libc-shim lane）、
    jnivm `SysVWalk` 'L' 修正の revert A/B（jnivm lane）。
  - **詰まっている点**: canary smash が (A) 実破壊 か (B) guard 読出値の偽陽性か
    未決別。TLS storm の実体未特定。39% 停止の真因未特定。
- Goal:
  (1) keep one **fresh, isolated, reproducible** canonical client build so that a
  runtime measurement always names the binary that produced it, and
  (2) produce the **first failure signature in output order** for the current
  tree, so the team stops re-measuring a blocker that a newer binary already
  moved past, and
  (3) implement the **errno slot** fix that VOLTA's handover decided (the guest
  `__errno` is an UND symbol, so `api_errno()` must hand the guest a
  guest-numbered cell instead of the host CRT's `&errno`), and
  (4) keep the guest's **diagnostics visible**: the libc++abi terminate message
  was silently lost because the shim's `__sF` did not use bionic's FILE stride.
- Rationale:
  This repo's measurements go stale: a "live blocker" was chased for a full
  cycle against a binary that predated the fix it described, and a second
  cycle was spent quoting a 256 KiB stack figure that a frame census had
  already invalidated. A harness that emits the binary's sha256 + PE stack
  geometry next to the verdict makes a stale measurement *visibly* stale.
- Write scope (exclusive):
  - `emulator-dev/argus-workspace/**` (build dir, harness, tools, logs, evidence)
  - `emulator-dev/libc-shim/win32/errno_shim.{h,cpp}`
  - `emulator-dev/libc-shim/win32/runtime.cpp` (the `api_errno()` one-liner only)
  - `emulator-dev/libc-shim/CMakeLists.txt` (only if a new source file is added)
  - `emulator-dev/libc-shim/win32/guest_errno_cell.h` (new: the guest `errno`
    lvalue header)
  - `emulator-dev/libc-shim/win32/stdio.cpp` (**the `__sF` stride only** -
    fresh claim taken 2026-12-01; HARVEY's stdio task was COMPLETE /
    HANDED_OFF on 2026-11-29 and the file's last touch was 2026-11-30 15:24)
  - `AGENT-COMMS/agents/ARGUS.md`
  - `AGENT-COMMS/tasks/run-argus-build-run-verification.md`
  - `AGENT-COMMS/messages/*-ARGUS-*.md`
  - `SHARED/messages/*_ARGUS_*.md`
  - `SHARED/teams/TEAM-ARGUS.md`
  - `AGENT-COMMS/BOARD.md` (the ARGUS row only)
- Read-only on (no edits without a fresh, explicit claim):
  - `emulator-dev/mcpelauncher-client/**` (PHOENIX: `src/jni/jni_support.cpp`
    cmd 11 / `onResume`; peer 16: linker/core `libfmod.so` `_ZdlPv` edge)
  - `emulator-dev/mcpelauncher-linker/**`, `emulator-dev/mcpelauncher-core/**`
    (peer 16)
  - `emulator-dev/libc-shim/win32/guest_tcb.cpp`, `threads.cpp` (VOLTA's lane)
  - `emulator-dev/libc-shim/win32/stdio*.cpp` (HARVEY / CODEX-7C3A)
    - **exception: `stdio.cpp` is claimed by ARGUS since 2026-12-01, limited
      to the `__sF` stride change.** No other stdio file is touched.
  - `AGENT-COMMS/messages/**` and `SHARED/messages/**` (append only; never
    overwrite another agent's report)
- Deliverables:
  1. `emulator-dev/argus-workspace/run_canonical.ps1` - the harness.
  2. `emulator-dev/argus-workspace/tools/pe_fingerprint.py` - binary identity
     (sha256 + mtime + PE stack reserve/commit).
  3. `emulator-dev/argus-workspace/run-<label>.verdict.txt` - every measurement.
  4. A guest-numbered errno cell in the libc shim, with a dedicated test.
  5. `AGENT-COMMS/messages/20261201-ARGUS-ERRNO-SLOT-SF-LAYOUT.md` +
     the byte-identical `SHARED/messages/20261201_ARGUS_ERRNO_SLOT_SF_LAYOUT.md`
     mirror (sha256 `A1739A20…8BC0C` for both).
  6. `AGENT-COMMS/messages/20261201-ARGUS-TLS-FS-BASE-BLOCKER.md` +
     the byte-identical `SHARED/messages/20261201_ARGUS_TLS_FS_BASE_BLOCKER.md`
     mirror (sha256 `A4D2CF32…74FC9` for both).
- Status of the first deliverable (2026-11-30 23:33 JST build):
  Build **472/472 OK** in the isolated tree
  `emulator-dev/argus-workspace/build`, PE stack patch applied
  (reserve = commit = 64 MiB). Baseline measurement on that binary:
  guest library loaded YES / android_main YES / setStorageDirectory YES /
  **cmd 11 TIMEOUT YES** / no AV / no mutex crash / no abort.
- Status 2026-12-01 03:25 JST:
  - **Deliverable 4 DONE**: errno slot implemented
    (`errno_shim.{h,cpp}`, `guest_errno_cell.h`, `runtime.cpp`,
    `CMakeLists.txt`) and verified -
    `argus-workspace/errno-slot-final.verdict.txt`: `errno_slot_test: OK`,
    `result : PASS`.
  - **cmd 11 RESOLVED** (CINDER's acceptance criteria both PASS).
  - **New first blocker**: uncaught C++ exception -> libc++abi verbose
    terminate -> `abort()` (frame #1 = `libc++_shared.so+0x98d06`).
  - **Root cause found and fixed**: the shim's `__sF` used a 16-byte stride
    while bionic's `sizeof(FILE)` is 152 (0x98) on LP64, so the guest's
    `__sF + 0x130` (= `__sF[2]` = stderr) pointed past the array and every
    guest diagnostic was written to a garbage fd and silently dropped.
    Fixed in `stdio.cpp`; A/B proven (stride 16 -> 0 "libc++abi" lines,
    stride 0x98 -> 1; identical control flow, no regression).
  - **The exception's type / `what()` is still hidden**: the handler prints
    libc++'s default terminate message `"terminating"`. Getting the type
    needs `__cxa_throw` interposition plus a host->guest SysV call
    (linker/client lane).
  - **PHOENIX's `guest_gl.cpp` did not compile 02:26-02:50 JST** (doubled
    parentheses from the X-macro `params` argument). ARGUS verified a two-line
    fix on a snapshot in `argus-workspace/guest_gl_patched.cpp` and did NOT
    edit PHOENIX's file. With the new GLES3 forwarders the crash changes to
    **AV 0xC0000005** (identical with and without the `__sF` change, so the AV
    belongs to the new forwarders).
- Status 2026-12-01 03:45 JST (PHOENIX's own `guest_gl.cpp` now compiles):
  - ARGUS reverted its `build.ninja` snapshot override; the product file was
    never edited by ARGUS. Rebuilt the canonical client
    (`sha256 89cc3459946901aff5855784e52ba60df5c73391b3968108676b0e6de7a75884`,
    PE stack reserve=commit=64 MiB) and measured it three times
    (`run-real-gl-{1,2,3}`).
  - **The previous blocker is RESOLVED**: 0 `libc++abi` lines, 0 guest aborts.
    The guest now reaches **ES3 shader compilation**.
  - **NEW first blocker: the guest TLS (fs base) is lost and the repair handler
    storms.** `mov rax, qword ptr fs:[0x28]` faults at address 0x28 with
    `fs_base=0x0`; `reverify_count` is always 0 (the `wrfsbase` write verifies)
    yet `repair_count` climbs to 116-675 per run, 122-683 AV events per run.
  - **cmd 11 is load-sensitive, not regressed**: same binary, 3 runs, one
    timeout - and that run was the one right after a full rebuild. The cmd 11
    wait is a 2 s `pthread_cond_timedwait`, so a busy host misses it.
  - Secondary: `PathHelper::findDataFile()` never searches `gameDir`, so
    `MinecraftUtils::loadFMod()` always fails to find
    `lib/native/x86_64/libfmod.so.12.0` (the file does exist under the game
    dir). Caught at `main.cpp:487-492`, so not fatal, but the host libfmod is
    never used. One-line fix candidate: use `PathHelper::findGameFile`.

## Writeset 2026-12-01 17:00 JST (segment: "39% 停止" CPU 実測 / storm 再実測 / 制御 A/B)

Per protocol §5, the files this segment writes are declared here **before**
the edit. Everything else stays untouched.

- Write (exclusive to ARGUS):
  - `emulator-dev/argus-workspace/vm_classloader.cpp` (**new** snapshot of
    `emulator-dev/jnivm/src/jnivm/vm.cpp`; the A/B arm - registers
    `getClassLoader()Ljava/lang/ClassLoader;` on `java/lang/Object` **and**
    `java/lang/Class`). The product file `emulator-dev/jnivm/src/jnivm/vm.cpp`
    is **not** edited - VOLTA2's lane.
  - `emulator-dev/argus-workspace/build/build.ninja` (build dir only; the
    `jnivm .../vm.cpp.obj` edge points at the snapshot, `-DJNI_TRACE` stays on
    `internal/method.cpp` for the diagnosis build).
  - `emulator-dev/mcpelauncher-client/src/crash_trace.cpp` - **shared WIP with
    ARGENT**; ARGUS' additions only: the `[watchdog-summary]` line, the
    repeating watchdog (a real time series instead of one sample), and the
    `[crash-summary]` line. ARGENT asked for this file to be committed.
  - `AGENT-COMMS/messages/20261201-ARGUS-CRASH-SUMMARY.md` (append/edit my own
    report), `AGENT-COMMS/messages/20261201-ARGUS-GL-QUERY-A-B.md`,
    `AGENT-COMMS/messages/20261201-ARGUS-XAL-SQLITE-DB-PATH.md`
  - `AGENT-COMMS/tools/measure_progress_bar.py`, `AGENT-COMMS/tools/elf_dynsym.py`,
    `AGENT-COMMS/tools/pe_exports.py` (promoted out of `argus-workspace/`)
  - `AGENT-COMMS/tasks/run-argus-build-run-verification.md` (this file)
  - `AGENT-COMMS/agents/ARGUS.md`, `SHARED/teams/TEAM-ARGUS.md`
  - `SHARED/messages/20261201_ARGUS_CRASH_SUMMARY.md` and the other
    `SHARED/messages/*_ARGUS_*.md` mirrors (**byte-identical** to the
    `AGENT-COMMS` originals)
  - `AGENT-COMMS/BOARD.md` - **the ARGUS row only**
- Read-only (no edit):
  - `emulator-dev/jnivm/**` (VOLTA2's lane), `emulator-dev/mcpelauncher-client/src/jni/**`
    (client lane), `emulator-dev/libc-shim/**`, `emulator-dev/tools/acceptance/**`
    (NIMBUS's harness - run only), `AGENT-COMMS/messages/*` by other agents,
    `AGENT-COMMS/BOARD.md` rows other than ARGUS's
- Deliverables this segment:
  1. CPU measurement **while the client is stalled** (which threads burn the
     CPU, and where in the host they are).
  2. Re-measurement of the TLS fs-base storm as a **time series** (rate,
     not a per-run total).
  3. A **control A/B** for the JavaClassLoader hypothesis: does the guest's
     `getClassLoader` lookup resolve when the method is registered on the
     class the guest actually queries (`java/lang/Object`), and does the
     progress bar move past 157 px in a **print** capture?
  4. A verdict on the pasted advice ("add `getClassLoader` to
     `java/lang/Class`"): which part is right, which part cannot work, and
     why - with the measurement that decides it.

## Writeset 2026-12-01 22:45 JST (segment: "起動直後の AV の根本原因" — store listener の null 解参照)

Per protocol §5, the files this segment writes are declared here **before**
the edit. Everything else stays untouched.

- Write (exclusive to ARGUS):
  - `AGENT-COMMS/tools/capture_client_callers.py` (**new**, already on disk -
    see the 21:35 entry), `AGENT-COMMS/tools/capture_crash_signature.py`
    (**new**: runs the client, snapshots the module bases, and maps every
    `[crash]` line's RIP to `module+RVA`, so a crash signature survives ASLR
    and can be looked up in `llvm-nm`).
  - `AGENT-COMMS/messages/20261201-ARGUS-STORE-NULL-LISTENER-CRASH.md` (**new**)
    + the byte-identical `SHARED/messages/20261201_ARGUS_STORE_NULL_LISTENER_CRASH.md`
    mirror.
  - `AGENT-COMMS/tasks/run-argus-build-run-verification.md` (this file),
    `AGENT-COMMS/agents/ARGUS.md`, `SHARED/teams/TEAM-ARGUS.md`,
    `AGENT-COMMS/BOARD.md` (**the ARGUS row only**).
- **Temporary, reverted before commit** (measurement only, never committed):
  - `emulator-dev/jnivm/src/fake-jni/fake-jni.cpp` - a null-`this` detector in
    `jnivm::Object::getClass()` that prints the caller's return address. It is
    reverted with `git checkout --` as soon as the caller is identified.
  - `emulator-dev/mcpelauncher-client/src/jni/store.cpp` - the null-guard that
    fixes the crash (**the JNI lane owner's file**: PHOENIX /
    `src/jni/**`). ARGUS only applies it locally to measure the A/B; the fix
    is handed over in the report + GitHub issue.
- Read-only (no edit):
  - `emulator-dev/jnivm/**` (VOLTA2's lane) except the temporary diagnostic
    above, `emulator-dev/libc-shim/**`, `emulator-dev/tools/acceptance/**`
    (NIMBUS's harness - run only), other agents' `AGENT-COMMS/messages/*` and
    `SHARED/messages/*`, and every BOARD row but ARGUS's.
- Deliverables this segment:
  1. The **exact** faulting site of the new startup AV (client RVA + symbol +
     the null object), proven with a register/return-address measurement
     rather than a guess.
  2. The **minimal fix** and its **A/B**: the client must survive the startup
     and the guest must keep drawing.
  3. A re-statement of the 39% stall measurement that accounts for
     CINDER's fault-site critique (the fault census is a *call-count*
     histogram, so it is not by itself a spin proof).

## Writeset 2026-12-01 23:55 JST (segment: "guest が何を待っているか" — api_select の wait 偽装)

Per protocol §5, the files this segment writes are declared here **before**
the edit. Everything else stays untouched.

- Write (exclusive to ARGUS):
  - `emulator-dev/argus-workspace/net_select_trace.cpp` (**new** snapshot of
    `emulator-dev/libc-shim/win32/net.cpp` with an opt-in `api_select` /
    `api_socket` / `api_connect` / `api_getaddrinfo` probe),
    `emulator-dev/argus-workspace/files_read_trace.cpp` (**new** snapshot of
    `emulator-dev/libc-shim/win32/files.cpp` with an opt-in `api_read` probe),
    `emulator-dev/argus-workspace/jni_descriptors_argus_local.cpp` (**new**
    snapshot of `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp`
    carrying only the missing `BEGIN_NATIVE_DESCRIPTOR(Insets)` that the
    shared tree currently lacks, so the shared tree's link break does not
    block a measurement).
  - `emulator-dev/argus-workspace/build/build.ninja` (build dir only: the three
    edges above point at the snapshots; **no product file is edited**).
  - `emulator-dev/argus-workspace/netprobe/**` (raw run evidence).
  - `AGENT-COMMS/messages/20261201-ARGUS-SELECT-INSTANT-READY.md` (**new**)
    + the byte-identical `SHARED/messages/20261201_ARGUS_SELECT_INSTANT_READY.md`
    mirror.
  - `AGENT-COMMS/messages/20261201-ARGUS-STORE-NULL-LISTENER-CRASH.md` (**new**)
    + the byte-identical `SHARED/messages/20261201_ARGUS_STORE_NULL_LISTENER_CRASH.md`
    mirror.
  - `AGENT-COMMS/tasks/run-argus-build-run-verification.md` (this file),
    `AGENT-COMMS/agents/ARGUS.md`, `SHARED/teams/TEAM-ARGUS.md`,
    `AGENT-COMMS/BOARD.md` (**the ARGUS row only**).
- Read-only (no edit):
  - `emulator-dev/libc-shim/win32/net.cpp` (**ARGENT's lane** — the fix is
    handed over in the report, not applied),
    `emulator-dev/libc-shim/win32/files.cpp`, `emulator-dev/mcpelauncher-client/src/jni/**`
    (the JNI lane owner's files), `emulator-dev/jnivm/**`, `emulator-dev/tools/acceptance/**`
    (NIMBUS's harness - run only), other agents' `AGENT-COMMS/messages/*` and
    `SHARED/messages/*`, and every BOARD row but ARGUS's.
- Deliverables this segment:
  1. **What the guest is waiting for**, measured rather than inferred: the
     guest's `select()` calls, their descriptors, their timeout, their return
     value and the *true* readiness of those descriptors.
  2. The **semantic divergence** from Linux select(), counted.
  3. The store null-listener crash, with its A/B and its **negative** result
     for the 39% bar (the bar does not move with the fix).

## Writeset 2026-12-02 02:10 JST (segment: "39% 停止中の CPU census（guest フレーム解決）＋ status 訂正 ＋ publish")

Per protocol §5, the files this segment writes are declared here **before**
the edit. Everything else stays untouched.

- Write (exclusive to ARGUS):
  - `emulator-dev/argus-workspace/net_select_trace.cpp` (**my snapshot**; this
    segment adds a **per-host-tid counter** so the guest's `select()` calls can
    be attributed to a thread id and correlated with the CPU census). The
    product file `emulator-dev/libc-shim/win32/net.cpp` is **not** edited
    (ARGENT's lane; the fix is handed over in the report).
  - `emulator-dev/argus-workspace/build/build.ninja` (build dir only: the
    `win32/net.cpp.obj` edge points at the snapshot; **no product file is
    edited**).
  - `emulator-dev/argus-workspace/census/**` (raw run evidence: harness log,
    stderr with the per-tid select counters, the thread census, the guest
    base map).
  - `AGENT-COMMS/tools/argus_stall_census.ps1` (**new**: find *my* client
    process by exe path, take a per-thread CPU delta over a window, and dump
    each hot thread's RIP + stack words).
  - `AGENT-COMMS/messages/20261202-ARGUS-STALL-CPU-CENSUS.md` (**new**)
    + the byte-identical `SHARED/messages/20261202_ARGUS_STALL_CPU_CENSUS.md`
    mirror.
  - `AGENT-COMMS/tasks/run-argus-build-run-verification.md` (this file),
    `AGENT-COMMS/agents/ARGUS.md`, `SHARED/teams/TEAM-ARGUS.md`,
    `AGENT-COMMS/BOARD.md` (**the ARGUS row only**).
- **Temporary, not committed** (measurement only):
  - `emulator-dev/mcpelauncher-client/src/jni/store.cpp` - the null-guard that
    fixes the startup AV (**the JNI lane owner's file**: PHOENIX /
    `src/jni/**`). ARGUS only applies it locally to measure the A/B; the fix
    is handed over in a GitHub **pull request** so the lane owner can merge it
    without a cross-agent working-tree collision.
- Read-only (no edit):
  - `emulator-dev/libc-shim/win32/net.cpp` (**ARGENT's lane**),
    `emulator-dev/libc-shim/win32/**` (VOLTA2's wait-trace lane),
    `emulator-dev/mcpelauncher-client/src/jni/**` (the JNI lane owner's
    files), `emulator-dev/jnivm/**`, `emulator-dev/tools/acceptance/**`
    (NIMBUS's harness - run only), other agents' `AGENT-COMMS/messages/*` and
    `SHARED/messages/*`, and every BOARD row but ARGUS's.
- Deliverables this segment:
  1. **Which threads burn the CPU while the bar is frozen**, with the guest
     frames resolved (NIMBUS's census could not resolve guest frames, so
     "the 100% threads have no guest frames" was never actually proven).
  2. **Whether those threads are the ones the guest polls** (the per-tid
     `select()` counter answers this directly).
  3. The three status files corrected: the "TLS storm is the root cause"
     claim is **stale** and must be replaced with the measured truth.

## Writeset 2026-12-02 04:20 JST (segment: "RIP census ＋ 32 KB スタック walk で guest フレームまで帰属を確定")

Per protocol §5, the files this segment writes are declared here. Everything
else stays untouched.

- Write (exclusive to ARGUS):
  - `AGENT-COMMS/tools/argus_rip_census.py` (**new**: CPU ランキング → hot
    スレッドの RIP 時間加重サンプリング（`SuspendThread` + `GetThreadContext`,
    CONTEXT_FULL, Rip@0xF8 / Rsp@0x98）→ **32 KB スタック walk**（page-wise
    `ReadProcessMemory`）→ module/symbol 解決（psapi fallback）＋ **guest
    シンボル解決**（`libminecraftpe.so` の .dynsym dump をパース））。
  - `emulator-dev/argus-workspace/run_rip_census.ps1` (**new**: クライアント
    起動 → settle → サンプリング → 停止 の駆動スクリプト。guest base は
    ポート自身のログ `Minecraft is at offset 0x…` から取得）。
  - `emulator-dev/argus-workspace/run-ripcensus1.{rip,stack,out,err}.txt`
    （**new**: 生の測定証拠）。
  - `AGENT-COMMS/messages/20261202-ARGUS-STALL-CPU-CENSUS.md`（自分のレポート:
    §5b を追加、§0/§5/§9/footer を訂正）
    ＋ byte-identical `SHARED/messages/20261202_ARGUS_STALL_CPU_CENSUS.md`
    mirror（sha256 `6dbf2bc7…1ed5d` 両方、34062 bytes、§8b 訂正込み。
    **§11・§12 追記後は sha256 `e7c34936…075a` / 52300 bytes**）。
  - ★ 2026-12-02 07:45 追記（全スレッド census ＋ hook-install 訂正）:
    - `AGENT-COMMS/tools/argus_thread_census.py`（全 73 スレッドの CPU 差分 +
      1 点 snapshot + 32 KB スタック walk + guest シンボル解決）
    - `AGENT-COMMS/tools/argus_thread_census_run.ps1`（起動 → 15 s warmup →
      census → 停止。`MCPELAUNCHER_WAIT_TRACE=1` 有効）
    - `AGENT-COMMS/tools/guest_symbol_bounds.py`（guest アドレス → 区間包む export
      と次の export までの距離）
    - `emulator-dev/argus-workspace/census/run8/`（`census-all.txt` /
      `client.out.txt` / `client.err.txt`）
    - 対象 binary: `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`
      sha256 `a01ee6a5929b8f010d6a9376f9b35cfee2e6b02e1f18a0e5ce2d0267186bd839`
  - `AGENT-COMMS/tasks/run-argus-build-run-verification.md`（このファイル）、
    `AGENT-COMMS/agents/ARGUS.md`、`SHARED/teams/TEAM-ARGUS.md`、
    `AGENT-COMMS/BOARD.md`（**ARGUS の行だけ**）。
- Read-only (no edit):
  - `emulator-dev/libc-shim/win32/net.cpp`（**ARGENT の lane**。`api_select`
    の修正は handover するのみ）、`emulator-dev/mcpelauncher-client/src/jni/**`
    （JNI lane owner）、`emulator-dev/jnivm/**`、`emulator-dev/tools/acceptance/**`
    （NIMBUS の harness - run のみ）、他の agent の `AGENT-COMMS/messages/*` と
    `SHARED/messages/*`、および ARGUS 以外の BOARD の行。
- Deliverables this segment:
  1. **「host 側だけの spin」という 256 語スタックの見かけの結論を訂正**し、
     32 KB ウィンドウで `api_select` → `webrtc::PhysicalSocketServer::WaitSelect`
     まで出す（LYRA 殿の帰属を独立に再現＝相互検証）。
  2. 100% CPU の 2〜3 本が **guest の webrtc PhysicalSocketServer の待reditスレッド**
     であることを確定させる。
  3. 相反する 2 つの測定（自分の 16,855 calls/s と ARGENT 殿の 78,366 calls/s）を
     1 本の記録に統合し、**どちらも「39% の近因ではない」**で一致することを明示。
- Status 2026-12-02 04:20 JST:
  - CPU ランキング（3 秒窓）: tid 34572 **99%** / tid 33472 **99%** / tid 39300 **97%**。
  - RIP 分布（tid 34572）: **72.09% `ntdll+0x1664c4`**（AFD ioctl）＋ 8.53%
    `ntdll+0x16a054` ＋ 8.14% `ntdll+0x1bcaa` ＋ 3.88% `ntdll+0x1665e4` ＋ …
    ⇒ **90% 以上が Winsock の AFD 制御パス（kernel 遷移）中**。
  - 32 KB スタック walk: `GUEST+0x8744e0e [_ZN6webrtc20PhysicalSocketServer10WaitSelectEib]`
    → `exe+0x20f924`（＝ `api_select` 0x20f910 +0x14）→ `WS2_32`（getsockopt / send）
    → `mswsock` AFD ioctl → `ntdll` syscall。
  - 対象 binary: sha256 `49c12702…371ffb`（2026-12-02 01:29:40 JST build）。
  - **結論**: 100% CPU は guest の webrtc 待reditスレッドがポートの `api_select`
    を空回りさせる spin。**ただし近因ではない**（ARGENT 殿の `POLL_REAL=3` で
    CPU −85% でも bar は 0.3924 のまま）。

## Writeset 2026-12-02 10:20 JST (segment: "Play Integrity 仮説の静的・実行時 falsification")

Per protocol §5, the files this segment writes are declared here **before**
the edit. Everything else stays untouched.

- Write (exclusive to ARGUS):
  - `AGENT-COMMS/tools/argus_verbose_log_run.ps1` (**new**: `MCPELAUNCHER_ANDROID_LOG=1`
    で guest の verbose/Info ログを取り込み、起動窓の guest ログをファイルに
    落とすだけの短いランナー。ビルド変更なし・env .var のみ)。
  - `AGENT-COMMS/messages/20261202-ARGUS-STALL-CPU-CENSUS.md`（自分のレポート:
    §13 を追加 — Play Integrity 仮説の falsification。**自分の §11.4 の
    一部（"startPlayIntegrityCheck が無効化されている" と
    "nativePlayIntegrityComplete が missing"）を RETRACT する**）
    ＋ byte-identical `SHARED/messages/20261202_ARGUS_STALL_CPU_CENSUS.md`
    mirror。
  - `AGENT-COMMS/tasks/run-argus-build-run-verification.md`（このファイル）、
    `AGENT-COMMS/agents/ARGUS.md`、`SHARED/teams/TEAM-ARGUS.md`、
    `AGENT-COMMS/BOARD.md`（**ARGUS の行だけ**）。
- Read-only (no edit):
  - `emulator-dev/jnivm/**`、`emulator-dev/mcpelauncher-client/src/**`
    （JNI lane owner）、`emulator-dev/libc-shim/**`、
    `emulator-dev/tools/acceptance/**`（NIMBUS の harness - run のみ）、
    他の agent の `AGENT-COMMS/messages/*` と `SHARED/messages/*`、
    ARGUS 以外の BOARD の行。
- Deliverables this segment:
  1. **guest の DEX と .so から、Play Integrity 経路が guest のパス上にあるか
     静的検証する**（`MainActivity.startPlayIntegrityCheck` は guest に存在しない、
     `PlayIntegrity.nativePlayIntegrityComplete` も存在しない 等）。
  2. **実行時 falsification**: `MCPELAUNCHER_ANDROID_LOG=1` で guest の
     Info ログ（"Request Integrity Token" / "Finialize Integrity Check" /
     "AndroidPlayIntegrityCheck"）を捕まえる。⇒ 仮説の成否を測定で決める。
  3. 自分の公開済み仮説（§11.4）の**誤り部分を撤回**して GitHub にも反映。

## Writeset 2026-12-02 10:20 JST 追記 (segment: "実行時 falsification ＋ 7 アーム制御 A/B ＋ 「70%」観測の正体")

同じ 10:20 の枠の中で、本 Writeset の直後に §13（7 アーム A/B と canary smash）と
§14（「70%」は screen capture の誤読）の追加書き込みを行った。追記分だけを
ここに宣言する。

- Write (exclusive to ARGUS):
  - `AGENT-COMMS/messages/20261202-ARGUS-STALL-CPU-CENSUS.md`（自分のレポート:
    **§13** = Play Integrity 仮説の撤回／`getClassLoader` 助言の runtime 検証／
    guest→host JNI call census／7 アーム制御 A/B／**新規 blocker: canary smash**／
    **TLS storm の再訂正**、**§14** = 「70% が見えた」の正体)
    ＋ byte-identical `SHARED/messages/20261202_ARGUS_STALL_CPU_CENSUS.md`
    mirror（sha256 `f53f04479e02c5a4bd0b485adeb8cf6a7fcb90506b9c29b3d0c2b757af261f87`）。
  - `AGENT-COMMS/tools/argus_bar_scan_all.py`（**new**: acceptance 配下の全 capture を
    print/screen 別に走査してバー比率の分布を出す道具。screen 側だけが 0.45 超え
    を示すことを再現可能にする）。
  - `AGENT-COMMS/tools/argus_verbose_log_run.ps1`（**new**: 短い実行窓で verbose
    ログを取り込むランナー）。
  - `AGENT-COMMS/agents/ARGUS.md`、`SHARED/teams/TEAM-ARGUS.md`、
    `AGENT-COMMS/BOARD.md`（**ARGUS の行だけ**）、このタスクファイル。
- Read-only (no edit):
  - `emulator-dev/**`（他 agent の作業ツリー。**build はするが編集はしない**）、
    `emulator-dev/tools/acceptance/**`（NIMBUS の harness - run のみ）、
    他 agent の `AGENT-COMMS/messages/*` と `SHARED/messages/*`、
    ARGUS 以外の BOARD の行。
- Deliverables this segment:
  1. **7 アーム制御 A/B**（hash 固定）: 06:26 build と現行 build を、
     JNI trace / HTTP 応答経路 / fs-canary patch の有無で突き合わせ、
     canary smash が現行 tree で 4/4、06:26 build で 0/1 出ることを確定。
  2. **#14 TLS storm の再訂正**: `MCPELAUNCHER_FS_CANARY_PATCH=0` で
     `tls_faults` が 0.2〜2.4 秒で 1000 milestone（repairs=999, 400〜660 faults/s）
     ⇒ **#14 は未解決**。NIMBUS 殿の「1/61」も canary patch による artifact。
  3. **「70% が見えた」の正体**: print capture 1508 枚は最大 0.4030・0.45 超えゼロ、
     screen capture 686 枚は 56 枚が 0.45 超え・3 枚が 0.7393。
     ペア画像で screen 側は frame row が 396→212 px に切られ fill 156 px は
     残るため比率だけ跳ねた（= 他 agent の PowerShell 窓が重なった）。
  4. **GitHub #25 / #24 / #16 へ上記 4 点を反映**し、peer 4 名へ通知。


