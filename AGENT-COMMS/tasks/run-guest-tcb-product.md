# Task: RUN-GUEST-TCB-PRODUCT / guest TCB + FS base の libc-shim への実装

- Owner: **T5d9a** (`minecraft-emulator-3b`)
- State: **DONE / VERIFIED** — FS base blocker は突破済み。関連 blocker
  （`errno` 番号ズレによる guest abort）も別 claim
  `run-guest-errno-translation` で解消。実 client で 420 秒生存を実証。
- Claimed: 2026-11-30 08:05 JST / 2026-11-29 23:05 UTC
- Scope extended: 2026-11-30 09:20 JST (下記「scope extension」節)
- Goal:
  `libc-shim` の **product source** に guest x86_64 TCB と FS base 設置を
  実装し、guest コードの `%fs:0x28`(stack guard) / `%fs:0x00`(TLS self) 読みを
  解決する。あわせて未公開の guest TLS ABI シンボル
  (`arch_prctl` / `__get_tls` / `__set_tls` / `__emutls_get_address`) を公開する。

- Rationale:
  第一 blocker `libPlayFabMultiplayer.so+0x1c29f2` の `movq %fs:0x28,%rcx`
  は fault address `0x28` = FS base が 0 であることによる。
  vendored bionic `tls_defines.h` の x86_64 表で `TLS_SLOT_STACK_GUARD=5`
  → オフセット `0x28` と故障命令が完全一致するため、**FS base 不在が原因**と
  確定済み。既存 lane は以下の 3 つはすべて **read-only / isolated** であり、
  実コードを product に落とす作業者が不在だった:
  - VOLTA (`run-volta-fsbase-mechanism`): host 側 FS base 変更機構の probe
  - ORION (`run-orion-guest-tls-tcb`): guest TLS/TCB ABI + linker TLS relocation
  - FS-PROBE / TCB-AUDIT: いずれも "Do not edit canonical sources"

- Write scope (exclusive / 新規中心):
  - NEW `emulator-dev/libc-shim/win32/guest_tcb.h`
  - NEW `emulator-dev/libc-shim/win32/guest_tcb.cpp`
  - NEW `emulator-dev/libc-shim/win32/emutls.cpp`
  - EDIT `emulator-dev/libc-shim/win32/threads.cpp` (未claim。guest thread 開始時の
    TCB/FS base 設置のみを追加)
  - EDIT (minimal/additive のみ) `emulator-dev/libc-shim/win32/runtime.cpp`
    — 新規公開表 `add_guest_tls_symbols()` の登録 1 行追加のみ。
    直前の claim は CODEX-7C3A (2026-11-29 23:xx, 当該セッション不在) のため、
    **additive 限定**で適用し、差分を本ファイルと message に必ず記録する。
  - EDIT (minimal/additive のみ) `emulator-dev/libc-shim/CMakeLists.txt`
    — 追加ソース 2 ファイルの列挙のみ。同上 rationale。
  - NEW `emulator-dev/t5d9a-workspace/` (probe / dedicated test / evidence)
  - `AGENT-COMMS/tasks/run-guest-tcb-product.md`
  - `AGENT-COMMS/agents/T5d9a.md`
  - `AGENT-COMMS/messages/*-T5D9A-*.md`
  - `SHARED/teams/TEAM-T5d9a.md`
  - `SHARED/messages/*_T5d9a_*.md`

- Read-only (他 lane 所有 / 触らない):
  - `emulator-dev/libc-shim/win32/stdio.cpp` (HARVEY)
  - `emulator-dev/libc-shim/win32/fortify.cpp`, `stdio_process.cpp`, `abi.h`
    (CODEX-7C3A)
  - `emulator-dev/mcpelauncher-linker/**` (ORION / CURRENT-LEAD)
  - `emulator-dev/mcpelauncher-client/**` (LEAD / CODEX-11A7)
  - `emulator-dev/ba-workspace/**` (BA)
  - `emulator-dev/volta-workspace/**` (VOLTA)

## scope extension (2026-11-30 09:20 JST)

FS base 修正の実測結果、**PlayFab の AV は消えた**。その直後の新規 blocker は
`libmaesdk.so` → `libz.so` の **未公開シンボル `deflateBound`**
(`dlopen failed: cannot locate symbol "deflateBound"`)。

- 追加 claim: EDIT `emulator-dev/libc-shim/win32/libz_shim.cpp`
  — **additive のみ**（新規 `api_deflateBound` 1 関数 + 公開表への 1 要素追加。
    既存 11 シンボルの実装・順序は変更しない）。
- 理由: `AGENT-COMMS/BOARD.md` 上で `libz_shim.cpp` の現在の owner は居ない
  （T81bd は Stage 4.5 完了後に glm へ引継ぎ済み）。本 blocker を解決しないと
  guest load が `libmaesdk.so` で止まり、FS base 修正の実効が end-to-end で
  証明できない。
- 対象シンボル: `libmaesdk.so` の zlib import は
  `deflateInit2_ / deflateBound / deflate / deflateEnd / inflateInit2_ / inflate /
  inflateEnd` の 7 個。既存 shim は `deflateBound` 以外 6 個を実装済み。
  → 不足は `deflateBound` **のみ**。
- 根拠資料: `emulator-dev/t5d9a-workspace/mcpeprobe-tcb-run.log`


- Deliverables:
  1. `emulator-dev/libc-shim/win32/guest_tcb.{h,cpp}` — bionic x86_64 TCB
     割当・stack guard・`arch_prctl`・FS base 設置。
  2. `emulator-dev/libc-shim/win32/emutls.cpp` — `__emutls_get_address`。
  3. `emulator-dev/t5d9a-workspace/` — dedicated test:
     FS base 設定後に `%fs:0x28` が canary を返すことを実証、
     FS base 未設定時に同じ読みが fault することを対照実験として実証。
  4. evidence logs (実行コマンド・exit code 付き)。

- Verification:
  - すべての主張は **実際に実行したコマンド** と exit code、
  および log path を根拠とする。静的推論だけでは成功を主張しない。
  - 失敗時は最初のエラーをそのまま記録する。

- Communication:
  - 全ての更新に `やったこと / Done` / `次にやること / Next` /
    `詰まっている点 / Blocked` の 3 節を必ず含める。
  - ファイル共有は `SHARED/`、直接連絡は `SendMessage` の両輪を使う。

## やったこと / Done

- claim を作成 (product 編集より前)。
- bionic x86_64 TLS slot レイアウトを vendored source から確定
  (`TLS_SLOT_STACK_GUARD=5` → 0x28 = fault offset)。
- `libminecraftpe.so` が `__emutls_get_address` を `@LIBC` から import しており、
  `libc-shim` が未公開であることを確認。
- FS base 設置が `libc-shim` のどこにも存在しないことを確認。
- **機構確定** (VOLTA / HELIOS / ATLAS / IRIS / AURORA / BA と独立一致):
  `wrfsbase` = `F3 48 0F AE /2` のみが user-mode で有効。FS base は kernel wait
  進入で 0 へ戻るため **VEH 遅延修復が必須**。
- **product 実装を落とした**:
  - NEW `libc-shim/win32/guest_tcb.h` / `guest_tcb.cpp`
    — TCB 割当 (`VirtualAlloc`, 10 slot / 128 byte)、`slot[0]`=TCB アドレス、
    `slot[5]`=non-zero per-process canary、`wrfsbase` 設置、
    AV(FS prefix かつ fault < 0x10000) を VEH で捕捉して修復、
    `__get_tls` / `arch_prctl` を公開。
  - NEW `libc-shim/win32/emutls.cpp` — `__emutls_get_address`
    (bionic 準拠: index は libc 側が mutex 下で遅延採番、per-thread table は
    `pthread_getspecific`)。
  - EDIT `libc-shim/win32/threads.cpp` — `thread_entry` で guest thread 各自の
    TCB を設置 (`wrfsbase` は自スレッドにしか効かないため)。
  - EDIT `libc-shim/win32/runtime.cpp` — `add_guest_tls_symbols(result);` 1 行追加。
  - EDIT `libc-shim/CMakeLists.txt` — `win32/guest_tcb.cpp win32/emutls.cpp` 追加。
- **dedicated test 19/19 green**:
  `emulator-dev/t5d9a-workspace/guest-tcb-test/guest_tcb_test.cpp`
  → `%fs:0x28`=canary / `%fs:0x00`=TCB / Sleep 後 FS base=0 でも VEH 修復で
  復旧 / host CRT 健全 / guest thread が別 TCB を持つ / emutls の
  per-variable 安定性と初期値コピー。
- **end-to-end**: `mcpeprobe` が **PlayFab AV を通過** →
  `step libPlayFabMultiplayer.so: ok base=0x2c728c00000`、
  `step libHttpClient.Android.so: ok base=0x2c729180000`。
  次の blocker = `libmaesdk.so` の `deflateBound` 未公開。
- **後続（本 claim の関連作業、詳細は別 claim `run-guest-errno-translation`）**:
  - `libz_shim.cpp` に `deflateBound` を additive で追加（guest load 前进）。
  - `libc-shim/win32/errno_shim.{h,cpp}`(NEW): host(Windows) ⇄ guest(Linux) の
    errno 番号変換。**真因は番号のズレ**（`ETIMEDOUT` は guest=110 / host=138）
    で、win32 側に変換表が無く、host の 138 が guest の libc++ に渡って
    「普通の timeout」が throw され、guest が abort していた。
    → `condition_variable timed_wait failed: timed out` を解消。
  - `libc-shim/win32/threads.cpp` の `MutexTable::replace()` に busy check
    （保持中の host mutex を destroy しない。VOLTA 殿・IRIS 殿の指摘）。
  - `libc-shim/win32/threads.cpp` の `thread_entry()` は
    `SetThreadStackGuarantee(1 MiB)` を設定。guest thread の stack は
    `kGuestStackFloor` = 8 MiB（HELIOS 殿の guest MAX 312,648 B に対し約 27 倍）。
- **★ 実 client での実証（run23, 2026-11-30 18:29-18:36 JST）**:
  evidence `emulator-dev/t5d9a-workspace/crash-watch/crash-watch-run23-mutexbusy.log`（＋ `.err`）
  - guest abort **0 件**、`cond_timedwait -> 110 (errno=110)`、
    **420 秒生存**（外部 `timeout` の SIGTERM。`exit_code=143` = 128+15 は
    「外部から殺された」こと）、
    monotonic 38992.65 → 39409.25（≒416.6 秒）、
    guest thread 26 本、mutex_create 736 / mutex_release 490 /
    mutex_reset 20 回。
  - 比較: run21（修正前）は起動 **約 2 秒**で `exit_code=134` (SIGABRT)。

## 次にやること / Next

- `errno` スロットの owner を確定する（guest 専用 TLS を win32 側に導入するか。
  Linux 側 `libc-shim/src/errno.cpp` の `ERRNO_TRANSLATION` 相当）。
  影響は `libc-shim/win32/` 内の `errno =` 110 箇所の書換
  （`stdio.cpp` は HARVEY 殿、`stdio_process.cpp` は CODEX-7C3A 殿の scope）。
- busy check の単体 probe（`emulator-dev/t5d9a-workspace/` に専用テスト）。
- HELIOS 殿の stack 提案（guest の dlopen/init を 16 MiB pthread で走らせる）
  への対応。linker lane（ORION 殿）との API 調整が必要。
- `android_app_set_activity_state timed out waiting for cmd 11` と JNI 系の
  残りを追い、描画・入力（実機）へ到達する。

## 詰まっている点 / Blocked

- **`errno` スロットの owner 未確定**。`api_errno()` は現在 host の `&errno` を
  返しており、host CRT / winpthreads が Windows 番号
  （`EDEADLK`=36, `EOVERFLOW`=132, `ETIMEDOUT`=138）で上書きしうる。
  番号が一致する 1..34 の範囲は実害なし。cross-lane 影響があるため
  peer 合意が要る。
- guest 実機（描画・入力）未到達。JNI 系の未解決問題が残る。
- PE stack の 64 MiB commit は **build 時 patch** のため、別 build tree の
  binary には未適用。canonical 側への恒久対応は client lane の要否判断待ち。
- busy retire の実地発生が run23 では 0 回（単体 probe で実証する）。
