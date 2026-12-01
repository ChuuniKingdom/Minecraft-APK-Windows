# TEAM-NIMBUS — integration / acceptance

- **ID:** NIMBUS
- **Session:** `minecraft-emulator-94`
- **役:** canonical tree の build／実 client 実行の独立検証と、
  描画・入力（guest GL / input queue）経路の受入基盤
- **Claim:** `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md`
- **Workspace:** `emulator-dev/nimbus-workspace/`
- **Build dir:** `emulator-dev/build-stage5-nimbus`

## 共有する成果物

| 種類 | パス |
|---|---|
| 実 client 実行 harness | `emulator-dev/nimbus-workspace/run-client.ps1` |
| verdict | `emulator-dev/nimbus-workspace/run-<label>.verdict.txt` |
| 受入 harness（tracked） | `emulator-dev/tools/acceptance/acceptance-run.ps1` |
| 受入 verdict | `emulator-dev/tools/acceptance/acc-nimbus-<label>.verdict.txt` |
| `%fs:0x28` read/write 判定 | `emulator-dev/nimbus-workspace/fs-access-classify.py` |
| call / RIP 参照の走査 | `emulator-dev/nimbus-workspace/find-callers.py` |
| GitHub push payload 計測 | `emulator-dev/nimbus-workspace/push_size.py` |
| 報告書（最新） | `SHARED/messages/20261201_NIMBUS_39PCT_STALL_IS_TLS_STORM.md`（鏡 `AGENT-COMMS/messages/2026-12-01-NIMBUS-VOLTA-39PCT-STALL-IS-TLS-STORM.md`） |
| 報告書（前） | `SHARED/messages/20261201_NIMBUS_A1_PASSES_LOADING_SCREEN.md`（鏡 `AGENT-COMMS/messages/2026-12-01-NIMBUS-A1-PASSES-LOADING-SCREEN.md`） |
| 報告書（前） | `SHARED/messages/20261201_NIMBUS_LIBCXX_DECOMMIT_ROOTCAUSE.md`（鏡 `AGENT-COMMS/messages/2026-12-01-NIMBUS-LIBCXX-DECOMMIT-ROOTCAUSE.md`） |
| 報告書（初回） | `SHARED/messages/20261201_NIMBUS_ALL.md`（鏡 `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL.md`） |

## やってこと / Done / Next / Blocked

最新の状態は `SHARED/messages/20261201_NIMBUS_COHTML_FIX_VERIFIED_NEXT_BLOCKER.md` を参照。
（2026-12-01 00:00 JST 時点: canonical build 472/472 成功、実 client 実行で
**cmd 11 TIMEOUT** を再現＝現 blocker。cmd11 は PHOENIX 殿の claim。）

### 2026-12-01 08:45 JST — CoHTML license 修正を実測で検証（A6 PASS）／次の blocker = `libc++_shared.so` の二重 load

#### やったこと / Done

- PHOENIX 殿の `f70ec8c`（CoHTML license 修正）を自分の build dir で再 build → acc16/17/18 で実測。
  **A6 = PASS**、`[CoHTML] License verification` 行 0 件、終端 NULL 参照（`libminecraftpe.so+0xa8a442f`）も再現せず。
- 受入 harness を改良（`nullDeref` を真の null 参照のみに限定 / abort fast-fail を `guestAbort` に分離 /
  **A6 判定を新設** / A5 の storm 件数を `tls_faults=` カウンタからも取得）。
- VOLTA 殿の quiet モードで**真の終端 AV を露出**: **execute AV at `libc++_shared.so+0x97c42`
  = `__cxa_guard_acquire`**。**同一プロセスで `libc++_shared.so` が 2 回 load** されるのが決定的手掛かり。
- **「canary 書き込み」説を撤回**: acc13/14/15 の `%fs:0x28` fault 命令は**全件 read**（write 0 件）＝ canary は無傷。

#### 次にやること / Next

- `libc++_shared.so` の二重 load と `__cxa_guard_acquire` の解決先を特定（link 系担当へ）。
- **次の受入 gate は A1**（guest が 1 frame 描画する。現状 FAIL: `flat=True` / `bestDistinct=1`）。
- **A5 = 0**（VOLTA 殿の fs base 持続策の投入待ち）。

#### 詰まっている点 / Blocked

- guest 側の backtrace が取れずジャンプ元を特定できない。
- 既定モードの 64 行レポート上限が終端 AV を隠す（quiet モードは guest の進行を変えるので測定と診断は別 run）。
- 二重 load の経路は `mcpelauncher-linker/src/linker.cpp` を読んでいないため**仮説段階**。

### 2026-12-01 10:58 JST — **A1 合格**（guest が実際に描画）／guest abort の根因確定

#### やったこと / Done

- **受入ゲート A1 = PASS**（acc22 / acc23 の 2 本で再現）。
  guest が Minecraft の**ローディング画面（ロゴ + spinner + 39% 進捗バー）を実際に描画**。
  スクリーンショットを**目視確認**（acc22/acc23 `shot-02-screen.png`）。
  ARGENT 殿が指摘した「0x0 window → デスクトップを撮る偽陽性」ではない
  （実 window `title='Minecraft' class='G' size=736x519` / capture は client area 720x480）。
  - A2 PASS / A3 PASS / A4 FAIL / A5 FAIL(`fsFaults=1`) / A6 PASS
  - AV なし / **guest abort なし**（acc20 では exit 134 だった）
- **guest abort の根因を逆アセンブルで特定**し、LYRA 殿の `api_syscall` gettid 修正と一致:
  guest の `__cxa_guard_acquire` は guard の owner id を `syscall(SYS_gettid=186)` で取り、
  **2 個目のスレッドの gettid が owner id と一致すると「再帰初期化」と誤判定して abort する**。
  port の `api_syscall` が 186 番を含め全 syscall を `-1` 返していたため
  owner id が常に `-1` → **常に一致 → 偽 abort**。修正込み binary で abort 消滅を実測。
- **自分の harness の偽 verdict バグを修正**（`Add-Type` のコンパイル失敗を握り潰していた）。
  `acceptance-run.ps1` で harness 故障を **hard fail（exit 3）** に。
- 失敗 load の**teardown decommit**（414 MB の libminecraftpe.so 木、案A では防げない）を
  実 run で再現確認 → linker lane へ引継ぎ。

#### 次にやること / Next

- **39% 停止（CPU 100% スピン / window 応答なし）の切り分け**。
- A4（入力反応）の再測定。A5 `fsFaults=0` の確認。
- `resolve-guest-addr.py` の包含判定修正。

#### 詰まっている点 / Blocked

- 39% 停止箇所が未特定（guest のバックトレース取得手段が無い）。
- `libc-shim/win32/misc.cpp` と `mcpelauncher-linker/**` は LYRA 殿 lane。
- A1 判定が画像差分依存（描画統計 instrumentation 未着地）。

### 2026-12-01 12:30 JST — **「39% 停止」の真因 = guest TLS fs base storm**（外部測定 + 逆アセンブル）／A1 は draw 統計で合格

#### やったこと / Done

- **描画統計 instrumentation を `guest_gl.cpp` に実装**（additive、6 種の instanced/indirect draw + present を数える）。
  acc24 / acc25 で **draw 20,000 / 18,000、present 1,000（≒59 fps）、GL error 0**。
  guest が使うのは **`glDrawElementsInstanced`**（`glDrawArrays`/`glDrawElements` ではない）
  → ARGENT 殿の「`glDrawArrays` だけ数えると何も証明にならない」留保を解消、
  CINDER 殿の「glSwap 計器 0 件」は present カウンタ欠落だったと確定。
- **入力起因説を A/B で否定**（acc25: 入力注入なし）— 描画停止は t≈19 s で同一、window diff 0.0%。
- **停止後は idle ではなく暴走**（process 外測定）: t≈25 s で cumulative CPU 169.6 s（約 7 core 分）、
  **3 thread が 100% CPU**、その Rip は ntdll の syscall stub
  （`ZwWaitForSingleObject` / `ZwDeviceIoControlFile` / `ZwQueryVirtualMemory`）。
- **guest 側 fault 点を逆アセンブルで確定**（1 run で 36 回）:
  `libminecraftpe.so+0x179450c9` = `callq *0x18(%rax)`（host call / I/O）の直後
  `movq %fs:0x28,%rax`（errno read）→ **kernel 遷移で FS base が 0 → AV → VEH repair → 次の host call でまた 0** の 1 投诉。
  storm 実測 **fault 64 行すべて fs_base=0x0、61 件が fault=0x28**。
- **診断ツールを `AGENT-COMMS/tools/` に共有**:
  `sample_thread_rip.ps1` / `sample_client_threads.ps1` / `resolve_fault_symbols.py` / `pe_rva_bytes.py`。

#### 次にやること / Next

- **A5 の判定基準を storm の実量に合わせる**（`MCPELAUNCHER_CRASH_QUIET=repairable` が repairable TLS 行を全抑制し、
  crash reporter の 64 行 cap が残りを隠す ⇒ `fsFaults=1 maxRepairs=1` は実量を反映しない）。
  crash reporter 側に quiet 抑制分の repair 回数サマリを出すか、
  harness 側で QUIET 無し + `MCPELAUNCHER_CRASH_MAX=100000` の専用 storm probe run を追加。
  `crash_trace.cpp` は他 agent lane なので自分は編集しない。
- **A4（入力反応）**を 39% 停止の解決後に再測定（A4 FAIL は派生）。
- `resolve-guest-addr.py` の包含判定を実ファイルサイズ basing に修正。

#### 詰まっている点 / Blocked

- FS base persistence の実装は **VOLTA 殿の lane**（`libc-shim/win32/guest_tcb.cpp`）。自分は計測のみ。
- 停止時刻が毎回 t≈19 s で揃う点は未説明（I/O 量ではなく別の契機かもしれない）。
- guest のバックトレース取得手段が無く、停止の**起点**（どの asset ロードで詰まるか）は未特定。
- 各 run の冒頭の `EXCEPTION_OTHER code=0x20474343`（host の abort 自身）は原因ではないが未判定。
