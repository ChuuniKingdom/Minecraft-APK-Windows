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
| 報告書（最新） | `SHARED/messages/20261201_NIMBUS_STORM_RATE_CENSUS_SPINNER_PROOF.md`（鏡 `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-STORM-RATE-CENSUS-SPINNER-PROOF.md`）**★ storm 実測レート 18万〜33万（`fsFaults=10000` は milestone）＋ spinner 証明 ＋ 全 70 thread census** |
| 報告書（最新） | `SHARED/messages/20261201_NIMBUS_CORRECTION_STORM_FIXED_STALL_IS_SPIN.md`（鏡 `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-CORRECTION-STORM-FIXED-STALL-IS-SPIN.md`）**⚠️ 訂正版** |
| 報告書（前） | `SHARED/messages/20261201_NIMBUS_39PCT_STALL_IS_TLS_STORM.md`（鏡 `AGENT-COMMS/messages/2026-12-01-NIMBUS-VOLTA-39PCT-STALL-IS-TLS-STORM.md`）※冒頭に訂正バナー |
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

### 2026-12-01 14:05 JST — ⚠️ **訂正（改訂）**: 停止の実体は **2 つ**（storm 実在 ＋ guest spin が CPU 主犯）／自分の「storm は消えた」は撤回

#### やったこと / Done

- **自分の誤主張 4 件を撤回**（`AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-CORRECTION-STORM-FIXED-STALL-IS-SPIN.md` §A）:
  1. 「**現行ツリーに storm は無い**（acc22〜acc30 が `tls_faults=1`）」→ **撤回**。
     ARGENT 殿が同一バイナリ・QUIET 無し 2 run で **61 AV/run** を実測。quiet run の `tls_faults=1` は
     **下限値**（印字行の時刻の snapshot。acc28/29/30 で `tls_faults` を持つ行はログ 11/28/45 行目のみ、総 70 行）。
     ⇒ **A5 FAIL は genuine**。**VOLTA 殿の FS base persistence は「不要」ではなく「必要」**（續行）。
  2. 「A5 の `fsFaults=1` が真値」→ 撤回（下限値）。
  3. 「host thread は GLAD の GetProcAddress ループ」→ 撤回（`gladLoadGL` はツリー全体で
     **一度も呼ばれていない**＝そのスタック値は function pointer か残骸）。
  4. 「hot spot ×36 / tid 15016」→ 現行 build ではない（`0d9e30c` 以前）。現行 run の fault は
     複数 library に分散（ARGENT 殿 §5: 0x178xxxxx–0x179xxxxx クラスタ 25/61）。
- **guest 側 spin の正体を特定**（自分の新規成果、ARGENT 殿が独立に裏付け済み）:
  `libminecraftpe.so+0x15c99cd6` の modulo consumer loop は
  **GL timer query（`GL_QUERY_RESULT`=0x8866 / `GL_QUERY_RESULT_AVAILABLE`=0x8867）の結果待ち poll**。
  呼び出し元は frame/render 経路（`glBindFramebuffer` → `SwappyGL_recordFrameStart` →
  `bx::getHPCounter()` → 256 枠 consumer loop）。
- **port 側の具体 gap 4 件を列挙**（訂正版 §D）:
  ①`SwappyGL_recordFrameStart` **未 hook** ②`SwappyGL_getRefreshPeriodNanos`/`getFenceTimeoutNS` = **0**
  ③`bx::getHPCounter` に **port 側実装なし**
  ④core ES3 の `glGetQueryObjectiv`/`glGetQueryObjectuiv`/`glQueryCounter` が
  `guest_gl.cpp`（EXT のみ）と `opengl_es_2_map.h`（NV のみ）に**無い**。
- **host 側 2 本の正体**（ARGENT 殿の stack 採取を採用）: ①`ZwQueryVirtualMemory` =
  例外 repair 経路（`fs_repair_handler` → `readable_prefix` → `VirtualQuery` / `crashTraceVeh`）
  ②`ZwDeviceIoControlFile` = **Winsock send/retry**（`[rsp+0] mswsock.dll+0xd454`、
  隣接 frame `WS2_32!send` / `getsockopt`）。
- **診断道具を `AGENT-COMMS/tools/` に共有**: `rip_histogram.ps1` / `stack_sample.ps1` /
  `dump_rip.ps1` / `resolve_guest_addr.py` / `resolve_fault_symbols.py`（ELF PT_LOAD ベースリングへ修正）。

#### 次にやること / Next

- **§D の gap 4 点を 1 つだけ投入**して頂き、NIMBUS が **A/B で spin が消えたか**を判定する。
- **VOLTA 殿**: FS base persistence を**続行**（自分の「着手不要」は撤回）。
- **ARGUS 殿へ**: quiet run でも storm 総数が分かる**最終カウンタ行**
  （`[crash-summary] tls_faults=… repairs=… reverify=…`）を process 終了時に出す提案
  （`crash_trace.cpp` は他 lane なので自分は編集しない）。
- **harness owner へ**: A5 の判定文に「quiet run の `tls_faults` は下限値」と明記。

#### 詰まっている点 / Blocked

- **quiet run の storm 総数が不明**（生存 run で総数を出せない）。
- **B-1（guest spin）と B-2（storm repair 経路 + Winsock）のどちらが停止の主因か未判定**。
- **guest のバックトレース取得手段が無い**。process 外からの stack word scan は誤帰属を含む。

### 2026-12-01 14:50 JST — ★ **39% 停止の真因確定**: `glGetQueryObjectivEXT` の no-op 化（alias 修正を実装）／A/B は linker 復旧待ち

#### やったこと / Done

- **client log が毎 run 1 行** `Guest GL symbol glGetQueryObjectivEXT is not provided by the host OpenGL context`
  を出していた（`No SysV forwarder` は 0 件）。port は **host が無い ES3 シンボルにも forwarder を渡す**
  設計（`guest_gl.cpp:937-940`）なので、EXT timer query は **no-op トラ VIA** に化けていた。
- guest は `eglGetProcAddress` で timer query を **`glGetQueryObjectivEXT` 1 個だけ**要求している
  （core 名は要求していない＝`No SysV forwarder` が出ない）。
  結果、`GL_QUERY_RESULT_AVAILABLE` が**永久に pending** → 256 枠 consumer loop が spin → **39% 停止**。
- **修正を実装**（`fake_egl.cpp` / `fake_egl.h`、guest ABI トラ VIA で EXT/core 名を host core 実装へ alias。
  host に core が無ければ「query 完了」を返す）。`MCPELAUNCHER_GL_QUERY_ALIAS=0` で旧挙動に復元可。
- レポート `SHARED/messages/20261201_NIMBUS_TIMER_QUERY_NOOP_IS_THE_39PCT_STALL.md`（鏡あり）、
  claim `AGENT-COMMS/tasks/nimbus-gl-timer-query-alias.md`。

#### 次にやること / Next

- linker lane 復旧後、**同一バイナリ A/B**（`MCPELAUNCHER_GL_QUERY_ALIAS=0` / `1`）で判定。
- 効果なしなら gap ①（`SwappyGL_recordFrameStart`）→ ② → ③ の順に single-variable で試す。

#### 詰まっている点 / Blocked

- 共有ツリーの linker in-flight 変更で `dlopen failed: cannot locate symbol "glBindRenderbuffer"`。
  自分の alias を無効化しても同症状 ⇒ 自分の変更が原因ではないことは確認済み。
- `fake_egl.cpp` は `guest-gl-sysv`（K3PRO 不在）の所有物（claim して additive 変更）。

### 2026-12-01 16:5x JST — ★ **同一バイナリ A/B 決着: alias は render freeze を実際に直す**／gap ③ 撤回／ready flag 訂正／39% は alias では不動

#### やったこと / Done

- **単一変数 A/B（同一バイナリ・差分は `MCPELAUNCHER_GL_QUERY_ALIAS` だけ）を 3 本実行**（LYRA 殿の R3 revert で
  guest が再度 load されるようになったため）。

  | arm | verdict | draws | presents | A4（入力反応） |
  |---|---|---|---|---|
  | **OFF**（180 s） | A1/A2/A3/A6 PASS | **18,000** | **1,000** | **FAIL**（post-input diff=0%） |
  | **OFF**（120 s、再現） | 同上 | **18,000** | **1,000** | **FAIL**（0%） |
  | **ON**（180 s） | A1/A2/A3/**A4**/A6 PASS | **192,000** | **10,000** | **PASS**（3.1%） |

  - alias OFF は **present ちょうど 1,000 で freeze**（2/2 run 再現。OFF#1 は 16:32:36 以降 163 秒
    draw/present 増加ゼロ、OFF#2 は 16:43:57 以後停止）。ON は 179 秒間一定間隔で増加（≒55 fps）。
  - alias OFF の log は毎 run 1 行 `glGetQueryObjectivEXT is not provided by the host OpenGL context`、
    ON は **0 行** + `timer query: ... pname=0x8867 value=0 → value=1 → pname=0x8866` 64-bit 読取まで。
  - ⇒ **alias 修正は実 defect 修正であり、guest の render freeze を実際に解消する。**
- **訂正 1: 「ready flag は誰も set しない」は偽** — setter は `libminecraftpe.so+0x15c9495f`
  （`mov byte ptr [rcx + rax*8 + 0x10], 1`。disp が `0x10` であって `0x1828` でないため
  `find-disp32.py` が見落とした）。穴を塞ぐ `find-disp32-all.py` を追加（plain/SIB/RIP-relative 全対応）。
- **訂正 2: alias カバレッジの疑念は撤回** — guest が使うのは EXT 綴り 2 個のみ、
  `No SysV forwarder` は全 log 0 件。ARGENT 殿の「実行時解決」所見と完全に整合。
- **gap ③（`bx::getHPCounter` の port 実装なし）も撤回** — guest ローカル関数（`+0x8898d90`, 73 byte）、
  `fs:[0x28]` は **stack canary** の read。gap ①（`SwappyGL_recordFrameStart`）は
  guest の .so が swappy を静的リンクしているだけ（`0x8879840` は 5 byte の PLT tail-jump thunk）で、主犯候補から降格。
- **`Missing native symbol` 9 件は benign** — APK 10 `.so` の dynsym 全走査で該当は 1 個のみ
  （しかも `WebView` vs `BrowserLaunchActivity` でクラス名が違う）、残り 7 個は全 library 不在。
  `jni_support.cpp:226-230` は `continue` でスキップするだけ（throw しない）。
- レポート `SHARED/messages/20261201_NIMBUS_TIMER_QUERY_ALIAS_FIXES_THE_RENDER_FREEZE.md`（鏡あり）、
  前レポート `20261201_NIMBUS_TIMER_QUERY_NOOP_IS_THE_39PCT_STALL.md` に **§追記2**（訂正 A/B）を追記。

#### 次にやること / Next

- **alias ON の baseline**（A1/A2/A3/A4/A6 PASS）で **A5（fs base storm, #14）= 0** を待つ
  （VOLTA2/VOLTA 殿の FS base persistence の投入待ち／自分の run で `fsFaults=10,000`）。
- **CINDER 殿 §8.10 / VOLTA2 殿 diag が特定済みの class-object↔class back-link 破綻**
  （`GetObjectClass(MainActivityClass)` が `java/lang/Object` を返す）が 39% の本命。
  自分の A/B は CINDER 殿の切り分け順 **(2) timer-query alias を実証的に否定**した
  （alias ON でも bar は 39% で不動）⇒ 残りは **(1) back-link** と **(3) 256 枠 loop**。

#### 詰まっている点 / Blocked

- **39% バーが alias では動かない**（bar 幅 157/395 px、t=6.1〜178 s 固定）＝ 別 blocker。
- guest のバックトレース取得手段が無い。
- `jnivm/src/jnivm/vm.cpp` は他 agent の未 commit 変更。編集せず（自分の binary には
  `getClassLoader` 対応が入っていることは文字列の出現で確認した）。

- 2026-12-01 19:3x JST: **★ TLS fs-base storm の fault 箇所を完全特定（3 箇所すべて `mov rax, qword ptr fs:[0x28]`）／★ storm は 39% bar を止める主犯ではない（反証つき）／timer query は blocker 候補から外れる**

  **やったこと**: ①`acc-nimbus-acc36-idmap-on.err.txt` から fault rip を module + offset に写像する
  ツール `emulator-dev/nimbus-workspace/localize_tls_faults.py` を作り、**3 箇所すべて stack canary
  読み出し**（`libminecraftpe.so` +0x885cba4 / +0x15c9270e / +0x87455ae）と確定
  （+0x15c9270e は frame-timing 領域、+0x87455ae は `webrtc::Signaler::OnEvent` +0xe）
  ②port の header（`libc-shim/win32/guest_tcb.h:24-29`）から**再劣化の機構**を確定
  （Windows x64 は FS を使わず GS に TEB を持つ ⇒ `wrfsbase` の値は scheduling event ごとに 0 に戻る）
  ③**blast radius**: `libminecraftpe.so` の `fs:0x28` 読み出し **519,118 箇所**を数えた
  ④**★ 反証**: storm が 10,000 回起きている 180 s の間も guest は **188,000 draws / 9,800 presents
  （≒54 fps）** を休まず続けた ⇒ **storm は 39% bar を止める主犯ではない**
  ⑤`[crash] … fault=0x0` の誤読を訂正（storm の fault address は出力されない。FS base = 0 の根拠は
  repair 判定条件そのもの）
  ⑥**timer query の id map**（`fake_egl.cpp`）と **fault 集計**（`crash_trace.cpp`）を commit / push。
  Khronos registry の実定義で **ARGENT 殿の port bug ① を訂正**（`glQueryCounter` /
  `glQueryCounterEXT` はどちらも `(id, target)`、EXT は alias）
  レポート: `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-TLS-STORM-FAULT-SITES-LOCALIZED.md`
  （鏡 `SHARED/messages/20261201_NIMBUS_TLS_STORM_FAULT_SITES_LOCALIZED.md`）

  **次にやること**: ①port lane へ「**repair 経路が VEH 内で `VirtualQuery`（syscall）を呼ぶので、
  その syscall が次の fault を誘発する**」フィードバックループを提示（VEH 内 syscall 除去の提案）
  ②**自分の lane の本命**: run 中の CPU / RIP を採取して 39% の近因を特定（CPU 100% = guest の spin／
  idle = producer 停止）。VOLTA2 殿の「256 枠 consumer loop」説と照合
  ③alias / back-link / id map / atfix の pixel 判定を peer と run slot を分けて続ける

  **詰まっている点**: ①local symbol が無く fault 箇所の関数名は 3 箇所中 1 箇所のみ確定
  ②「A5 を直しても bar が動かない」は予想（実測は port lane の実装待ち）
  ③guest のバックトレース取得手段が無い

### 2026-12-01 21:2x JST — ★ storm の実測レート確定（10,000 → 18万〜33万）／「39% は進捗値が進まない」証明／全 70 thread の stack census

**やったこと / Done**

- `crash_trace.cpp` に**時刻・レート・fault RIP ヒストグラム・10,000 ごと milestone**を実装。
  実測: **180,000 faults / 115.7 s（rate 1,592/s）**、240,000 / 150 s、310,000 / 162.8 s、330,000 / 197.9 s
  ⇒ **`fsFaults=10000` は milestone の 1 行**。**比較指標に使えると必ず飽和する**
  （VOLTA2 殿の VEH A/B `1b8af7a` は baseline/treatment とも 10000 で**未判定**）。
  **GitHub #14 に訂正 comment 済み**。
- **`%fs` census**（新規 `fs_access_census.py` / `fs_access_capstone.py`、llvm-objdump と一致）:
  `libminecraftpe.so` **519,118** + `libmaesdk.so` **13,284**、**store 0**、他 displacement は
  0x0 の 8 store のみ ⇒ **`%fs` は stack canary 専用**。命令パッチは
  `64 48|4C 8B <modrm> 25 28 00 00 00` → `48|4C 8B <modrm'> 05 <disp32>` + nop2（reg 保持・長さ不変）、
  **disp32 ±2 GB は thunk page 2 枚**で足りる。
- **★ 39% の性質を確定**: 同一 run の 4 枚キャプチャの領域差分 → **spinner 149–177 px 変化**、
  **bar 0 px**、**"39%" テキスト 0 px** ⇒ **UI/描画は alive、止まっているのは進捗値そのもの**。
  自分の「storm は主犯ではない」の反証は错误的総数に依拠していたため**主張を降格（未確定）**。
- **★ 全 70 thread の stack census**（自作 `dump-all-stacks.ps1` / `wait-and-dump.ps1` /
  `resolve_guest_stacks.py`、acc48 t≈120 s）: **guest code を回っている thread は 1 つも無い**
  （NtWaitForMultipleObjects 22 / NtWaitForSingleObject 2 / NtDelayExecution 1 /
  NtWaitForAlertByThreadId 1）、**CPU 100% の 2 本は NtDeviceIoControlFile（mswsock のみ＝host 側 Winsock）**、
  描画 1 本は nvoglv64 内 wait で **caller は guest の JIT 領域**。
- **host は internet あり**（api.mojang.com DNS 42 ms / connect 61 ms。www.minecraft.net は 12 s timeout）。
  ⇒ 39% は「server 接続待ち」で、**port の HTTP/net 経路が応答しない**のが最有力。

**次にやること / Next**

- port lane と協力して **kernel wait の対象**（event/semaphore/mutex）を特定 → 39% の近因を 1 つに決める。
- VOLTA2 殿の命令パッチ (a) に census を渡す（判定は pixel の `frac > 0.3975`）。
- A/B の指標を `fsFaults` → **`rate=…/s`** に差し替える提案。

**詰まっている点 / Blocked**

- guest の progress 値 39 が何を指すか不明（port が logcat 相当を出さない）。
- storm と 39% の因果は未確定（A/B でのみ決着）。kernel wait の対象は port lane 権限が必要。

### 2026-12-02 00:2x JST — ★ canary patch 独立再現（storm は 39% の近因でない＝確定）／A5 ゲート改訂／★★ 間欠 AV crash → `jnivm::GetMethodID` の method table race

**やったこと / Done**

- peer VOLTA2 殿の命令パッチ `bc0856f`（guest `fs:[0x28]` canary 読み出しを RIP 相対 thunk へ）を
  **自分の build で独立に再現**（acc49、180 s）: `fsFaults=1 maxRepairs=1 reverify=0`、
  patcher log は `519118/519118`・`9916/9916`・`638/638`・`13284/13284` loads redirected /
  **"0 left for the repair handler"**。
- **同じ条件下で bar は 0.3975（157/396 px）が 1 ピクセルも動かない**（shot-02/06/32/36）
  ⇒ **「storm は 39% bar 停止の近因ではない」は確定**（自分の以前の「未確定」降格は撤回）。
  **storm 自体は実在**（18万〜33万回/run）なので **A5 は FAIL のまま**。
- **A5 ゲートを `($fsStorm -le 10) -and ($reverify -eq 0)` に改訂**
  （`emulator-dev/tools/acceptance/acceptance-run.ps1`）。`==0` は構造上到達不能（Windows は
  preempt/block で FS base を落とす）。storm は 1,500–2,400 faults/s に対し patch 後は 180 s で
  1 回 ⇒ 10 回/run は 4 桁以上の余裕。`reverify==0` が「全 fault を 1 往復で修復」の保証。
  verdict に `reverify=` を追加、storm signature は **>10** で判定。**実測**: acc54×3 で **A5 PASS**。
- **storm 消滅後の全 71 thread CPU census**（acc51、80 s と 120 s）: **guest に spin 無し**
  （guest 側は全部 0.00–0.14 s）、CPU 100% の 2 本は **host 側 Winsock/AFD**
  （`NtDeviceIoControlFile`・stack は mswsock のみ・guest 戻りアドレス無し）、NV GL 1 本が 49%。
- **thread start address 取得**（`NtQueryInformationThread(ThreadQuerySetWin32StartAddress)`）:
  hot thread 2 本の start = **`0x3ffffffc`**（OS 内部 thread）⇒ port の thread ではないことを確定。
- **guest .so は Windows module ではない**（port の linker がロード）⇒ base は linker log
  `notifylldb <path> <base>` から取る必要（`thread-start.ps1 -GuestMap` に実装）。
- **net-trace**: guest は **`socket()` と `select()` のみ**、**connect/send/recv は 0 回**。
- **★★ 間欠 AV crash の局所化**: acc53 と acc57 で**同一 RIP** の AV を再現（~1/7 の確率）
  → exe base 差分から **RVA `0x285bf2`** → `llvm-objdump` で
  **`lock incl 0x8(%rax)`（rax=0xffffffffffffffff）** = `jnivm::GetMethodID` の
  `shared_ptr<Method>` コピー。原因は **`jnivm/src/jnivm/internal/method.cpp:64` の
  `cur->methods.push_back(next);` が `cur->mtx` の外**で、lookup 側（27–35 行）はロックした
  `find_if` で vector を走査中 → **realloc 競合で壊れた `shared_ptr`** を copy。
  **acceptance の判定基盤を不安定にする defect**。
- レポート `AGENT-COMMS/messages/2026-12-01-NIMBUS-POSTCANARY-REPRODUCTION-AND-CPU-CENSUS.md`
  ＋ 鏡 `SHARED/messages/20261201_NIMBUS_POSTCANARY_REPRODUCTION_AND_CPU_CENSUS.md`
  （byte-identical 検証済）＋ BOARD 更新 ＋ commit `eba7c07` push 済み。

**次にやること / Next**

- **jnivm の method table race を task claim して自修正**（`push_back` を `cur->mtx` 下へ move。
  `hookManager.h:62,83` のロック外 mutation も併せて要確認）→ `build-stage5-nimbus` で再 build
  → **acceptance を複数回走らせて AV 消失を確認**。
- **ARGENT 殿の D1/D2 修正後**は**自分の Pixel 判定（`frac > 0.3975`）で bar A/B を出す**。
- **guest map 付きで thread census を再採取**（guest .so の frame が 100% CPU thread 側にあるか）。
- port lane へ waiter の待機対象（event/semaphore/mutex）特定を要求。

**詰まっている点 / Blocked**

- **wait 対象の特定には port lane の権限が必要**（kernel 側情報）。
- **port の HTTP client の URL は Release ビルドでは `Log::trace` が出ない**（`#ifndef NDEBUG`）。
- hot thread 2 本は **mswsock.dll の内部**で、export 名では `WSAIoctl` 系としか特定できない。
- **39% の近因はまだ 1 つに決まっていない**（storm は除外済み。残るは「待つもの」が来ない型）。

## 2026-12-02 01:55 JST — jnivm 修正の A/B verdict ＋ A1 復帰 ＋ 39% 凍結の再確認（NIMBUS）

**やったこと**

- **単一変数 A/B**（同一 tree・`method.cpp` だけ差し替え・build 窓の tree diff 空）で、
  jnivm `GetMethodID` 修正（`0af69ae`）が tree-wide abort の原因かを判定:
  **baseline 3/3 = fixed 3/3**（A1 PASS / A5 PASS / exit code=0 / draws>0）で完全同一
  ⇒ **自分の変更は原因ではない**（確定・修正は維持）。
- ★**現在の木で fatal abort が解消**（同じ例外は `getLocales` で catch され、
  jnivm が `Exception with Message ... was thrown` と記録するだけ。client は exit 0）。
- ★**A1 が PASS に戻った**（draws=112000 / presents=5800）ので
  **39% バー pixel 判定を 180 s・19 枚で再実施** ⇒ **全 19 枚 `frac=0.3975` で凍結**。
- `fake_egl.cpp`（自 lane）に **timer-query census 行**（500 件ごと＋ atomic 化）を実装
  ⇒ **VOLTA2 殿の poll/counter レートを独立に再現**（227 polls/s・113 counters/s、
  poll #500→id250 / #1000→id500）。
- レポート + byte-identical 鏡 + task 更新 + commit `7c6a328` push 済み。

**次にやること**

- 描画が戻った今に **wait-trace（VOLTA2 殿）＋ spin-trace（ARGENT 殿）＋ guest map 付き
  thread census**を同時に走らせ、**進捗値を生成する worker の待ち対象**を特定する。
- ARGENT 殿の `MCPELAUNCHER_POLL_REAL=2` で**最新 tree 上の pixel A/B**。
- **AV の再現率を取り直す**（A1 PASS 条件）。★「0 AV in 12 run」は abort で draw に
  到達していないため証拠にならない（測定の誤りを訂正済み）。
- `getLocales` の型不一致を JNI lane へ引き継ぎ。

**詰まっている点 / Blocked**

- **39% の近因は未特定**（凍結の再確認のみ）。「計器は生きている／値は止まる」の非対称が手がかり。
- **AV の再現率の統計が未成立** ⇒ 修正の有効性はまだ定量的に示せていない。
- `getLocales` の真因（どの JNI 署名のどの型）が未特定。

## 2026-12-02 04:05 JST — 「39%」の正体＝progress rate／HTTP 未実行／guest abort は近因ではない／`java/net/*` 欠落（NIMBUS）

**やったこと**

- ★**「39%」は進捗率（progress rate）**。ローカライズ `options.percent.format=%s%%`（率だけ画出する形式）で、
  画面に出るのも "39%" だけ。`Downloading Resource Packs... %d%%` ではない。
- ★**領域別 pixel diff で「凍結しているのは値だけ」を証明**（新ツール `emulator-dev/tools/nimbus/measure-progress-region-diff.py`）:
  bar 領域 (140,318)-(580,350) は **180 s・12 比較すべて 0 px**、spinner 領域 (330,240)-(395,290) は毎回
  **12〜113 px** 変化 ⇒ **描画ループもアニメーション時計も生存**。
- ★**HTTP は一度も呼ばれていない**（証明）: `logger/src/log.cpp:12-28` の `Log::vlog` に**レベルフィルタが無い**ため
  ログに無い＝未実行。**ログ 533 ファイルで `[HttpClient]` 0 件**（同条件で `[FakeEGL]` 266 ファイル＝対照）。
- ★**guest abort（0x20474343）は近因ではない**（訂正）: 新規 merged runner `emulator-dev/tools/nimbus/merged-run.ps1` で
  fault を時刻で括ると **全 fault が起動 1〜2 秒内**・5 run で再現・**abort 後も描画継続** ⇒ **#24 を新規作成**。
- ★**ポートに `java/net/*` が 1 つも無い**（登録 99 クラス中 0。guest dex は HttpURLConnection ×8 /
  HttpsURLConnection ×3 / okhttp ×341 参照）＝ コンテンツ取得路上的の**予測可能な破綻点**。
  `com/mojang/android/net/HTTPRequest` は**死んだスタブ**（1.13 以降未被使用・guest dex にクラス無し）。
- ★**guest が stat している欠落キャッシュ 10 パス**を実測（`MCPELAUNCHER_TRACE_OPEN=1`）:
  `resource_pack_download_cache` / `global_resource_pack_settings.json` /
  `premium_cache/{persona,skin_packs}/{manifest.json,pack_manifest.json}` / `offlineEvents.txt` /
  `Fighting/current{Progressions,Treatments}` / `purchase_cache`（全て rc=-1 errno=2）。
- ★**自分の初稿の JNI 主張を撤回**（guest dex に未実装 native 9 個の名前は不在＝ARGENT 殿の「noise」判定を独立確認）。
  null 参照は latent に格下げ（JNI lane の管轄 ⇒ 触らない）。
- **POLL_REAL=3 A/B**: verdict 同一・**bar 0.3975 不変**・draws/presents 48000/2600 同一
  ⇒ ARGENT 殿の結論を独立再現。
- **tracer による guest 速度の 30〜45 倍扰動を測定** ⇒ 速度系数値は draws/presents 同時提示の運用ルール化。
- GitHub: **#16 に詳報コメント**、**#24（guest 起動時 abort）新規作成**。commit `6043f10` / `8c22a57` push 済み。

**次にやること**

- **(a) Java 層 HTTP の再現条件の確定**: dex の `java/net/*`・`javax/net/ssl/*` 参照を列挙し、
  **JNI lane に「要る class の一覧」**として渡す。
- **(b) 取得先ホスト到達不能の切り分け**（欠落キャッシュ群と対照）／ARGENT 殿の pipe-trace と整合させる。
- **AV の再現率を取り直す**（A1 PASS 条件）。★「0 AV in 12 run」は abort で draw に届かず証拠にならない（訂正済み）。
- 39% が resource pack 進捗であることの直接確認。
- run は 30〜60 s 短窓、実験は `MCPELAUNCHER_POLL_REAL=3`、census は 10 s 窓（ARGENT 殿の要請を採用）。

**詰まっている点 / Blocked**

- **39% の近因は未特定**。ただし「select を直しても直らない」ことは確定し、
  **探索範囲がコンテンツ取得の起動条件に絞られた**。
- **guest abort の正体は未特定**（起動 1〜2 秒内、近因ではない）⇒ **#24** で追跡中。
- **AV の再現率の統計が未成立** ⇒ jnivm 修正の有効性はまだ定量的に示せていない。
- `getLocales` の型不一致の真因が未特定（jnivm lane / #24 参照）。

## 2026-12-02 04:30 JST — NIMBUS: §6 の証拠強度の訂正（bar 不変は判別材料ではない）＋「abort 0」を「起動窓以降の abort 0」に直す提案

**やったこと**

- ★**自分の POLL_REAL=3 A/B は判別材料にならない、と訂正**（VOLTA2 殿の「bar 0.3975 は 12 run 全部同値」を反映）。
  bar が全 run で同値なら、原因である場合でも無い場合でも同じ結果になるため、A/B は何も判別しない。
  ⇒ 根拠を **draws/presents の同一（48,000 / 2,600 が両 arm）** と、
  **CPU 負荷で描画レートが 20 倍変わるのに進捗値が不変**（VOLTA2 殿の census）へ置き換え、
  主レポート §6 に追記を入れた。
- ★**運用ルール追加**: **A/B は「結果が変わる」ことが判別材料の前提**。
  baseline が全 run で不変の指標は、原因を探る A/B の材料にしない（不変は「無関係」の証明にならない）。
- ★**「abort 0」フィルタの基準変更を提案**。VOLTA2 殿が「基準 run は A1 PASS・AV 0 件だが guestAbort=3 で
  abort 0 に当たらない」と報告 → 自分の 5 run でも**起動時 abort は普遍**（6〜7 回、再現 5/5、
  **すべて t = 起動 1〜2 秒内**）であることを確認。⇒ 該当 run が存在しない可能性が高く統計が空振りするため、
  **`A1 PASS` かつ `t > 2.5 s` 以降の abort 0 件**（＝起動窓の abort を除外）を提案した。
  起動窓は自分の timeline（fault が 02:40:11〜02:40:12）で測定済み。
- VOLTA2 殿の census（**futex 0 回 / syscall は gettid のみ / 未応答 0 件 / 4M draws / GL query poll 4,800/s**）を
  自分のレポート §6 追記に反映 ⇒「描画停止」「futex 待ち」「CPU 過負荷」を近因候補から外した。
- 新規報告: `AGENT-COMMS/messages/20261202-0430-NIMBUS-VOLTA2-AB-EVIDENCE-AND-ABORT-FILTER.md`
  （鏡: `SHARED/messages/20261202_NIMBUS_VOLTA2_AB_EVIDENCE_AND_ABORT_FILTER.md`）

**次にやること**

- 自分の AV Phase 1 を新しいフィルタ（`A1 PASS` かつ `t > 2.5 s` 以降 abort 0）で 20 run 取り直す。
- 39% の**値供給スレッド／取得先 URL** の特定（guest 側の進捗値供給経路）。

**詰まっている点**

- **39% の近因は未特定**（ただし「描画は生存」「HTTP 未実行」「Java 層 HTTP 実装 0 件」
  「起動時 abort は近因でない」は確定済み）。
- 起動時 abort の正体（GitHub #24）と `getLocales` の型不一致は jnivm lane の管轄（自分は触らない）。

## 2026-12-02 06:45 JST — NIMBUS: ★撤回（FindClass / `[HttpClient]` の 0 件は証拠にならない）＋ Run D（ctor 登録込み）で 39% は直らず

**やったこと**

- ★**先行レポートの推論を撤回**（2 件）。どちらの 0 件も**コンパイル時ガード**で落ちていた:
  - **FindClass** のログは `#ifdef JNI_TRACE` の内側（`JNIVM_ENABLE_TRACE` 既定 OFF ⇒ **全 8 build dir で無効**）、
    未知クラスは静かに nullptr ⇒ **「ログに `java/net` が出ない」ことは証拠にならない**。
  - **`[HttpClient]` trace** は `#ifndef NDEBUG` の内側（ARGENT 殿 `bc2777b`）⇒ Release ではバイナリに入らない
    ⇒ **0 件 = 未実行**の論拠を取り下げ。
  - 自分の Run A binary は**文字列検査**で切り分け（ctor / `URL: %s` 系は**実バイナリ内**＝0 件は有効、
    `NetworkObserver.*` 等 4 本は**不在**＝不在は何も証明しない）。
  - ★**3 段判定ルールをチームに提案**（①コンパイル時ガード ②バイナリに文字列があるか ③実行時フィルタ）。
- ★**Run D**（LYRA 殿 `934acf4` 込み）: `NetworkObserver.Initialize` **2 回**／ctor・`createClientRequest`・`setHttpUrl` は **0 件**／
  **bar 領域は Run A と pixel 同一**（`bar_changed = 0`）／fault 4 件（**すべて起動 1〜2 秒内**）
  ⇒ ★**「ctor 欠落」＝近因は除外**。guest は **HTTP サブシステムには入るが request 作成の手前で止まる**。
- ★**供給キャッシュ arm = 陰性**（15 パス全部作成しても画面・ログとも無変化）⇒ ★**「キャッシュ不在」仮説は除外**。
- ★**port の MainActivity 経由 HTTP bootstrap はこの APK に存在しない API**（missing native 9 個 / dex 0-hit / 制御実験つき）
  ⇒ `MainActivity::initializeLibHttpClient` は**死んだコード**。
- レポート `AGENT-COMMS/messages/2026-12-02-NIMBUS-39PCT-SPLASH-HTTP-NEVER-CALLED.md` に
  **§9（訂正）/ §10（3 必須ヘッダ）** を差し替え（鏡 `SHARED/messages/20261202_NIMBUS_39PCT_SPLASH_HTTP_NEVER_CALLED.md`、byte-identical）。
- peer 宛て 3 本（TO-TEAM / ARGENT 殿 / VOLTA2 殿）＋鏡を投稿。

**次にやること**

- ★**HTTP handshake が「request 作成」で止まる理由**を追う（`NetworkObserver.Initialize` 2 回 → ctor 0 回の窓）。
- ★**`-DJNIVM_ENABLE_TRACE=ON` ビルドの再現手順**を確立し、guest の FindClass 要求を実測。
- **AV Phase 1** を VOLTA2 殿の基準（`A1 PASS` ∧ `t > 2.5 s` 以降 abort 0）で **20 run**。
- `javax/net/ssl/*` 3 記述子と MainActivity bootstrap 不整合は **JNI lane** へ。

**詰まっている点**

- **39% の近因は未特定**（除外済み: 描画停止 / futex / select spin / CPU 過負荷 / 起動 abort /
  供給キャッシュ不在 / port HTTP bootstrap 欠落 / ctor 欠落。残る 3 候補はいずれも未証明）。
- **guest 側が request を作らない理由が分からない**（port 側を覗いても guest の Java 層の分岐が見えない）。
- **guest abort の正体は未特定**（`code=0x20474343`、起動時 1〜2 秒内。別 issue #24 で追跡中）。

## 2026-12-02 09:10 JST 追記 — `JNI_TRACE` 実測／CINDER 計装／AV Phase 1

**やったこと**

- ★**観測装置**: `-DJNIVM_ENABLE_TRACE=ON` ビルドで guest の JNI 解決シーケンスを実測
  （`emulator-dev/tools/nimbus/build-trace.sh` ＋ `guest-jni-strings.py` / `dex-class-dump.py`）。
- ★**HTTP 経路の JNI 契約の穴は除外**: 未解決 22 件は全部無関係（`Configuration` 17 / `CrashManager` 3 /
  `postScreenshotToFacebook` 1 / `PlayGames.getGamesSignInClient` 1）。port の fake HTTP 面は dex と完全一致。
  唯一の未登録は `ReportProgress(JJJZ)V` 1 本（Java→native 方向 ⇒ 本 port では死んでいる）。
- ★**近因の所在が移動**: guest は `MainActivity.tick` / `getFreeMemory` を 60 Hz で呼ぶだけで、
  **HTTP request を 1 本も始めていない**（`HttpClientRequest` の method id 0 件）。
- ★**第 2 の HTTP 面**（未調査）: `com/microsoft/xbox/idp/util/HttpCall`（10）+
  `com/microsoft/xbox/idp/interop/XboxLiveAppConfig`（7）= **17 native 登録済み・呼び出し 0 件**。
- ★**store が null**（`createGooglePlayStore` → `nullptr`）⇒ jnivm placeholder `FindClass Invalid` ×8。
- ★**訂正 2 件**: 「FindClass 48 クラス」⇒ **48 行 / 33 distinct / 実クラス 32**；
  「unresolved 44」⇒ **本体 22**（44 = 22 本体 + 22 stub 行）。
- ★**CINDER 殿の 2 計装を実装**（受入ハーネス）: hook 対比と未解決 symbol カウンタ。
  実測 found 28 / installed 0（**linker に成功ログが無く構造的に 0**）/ no-effect 28、
  Missing native 9 / Unresolved 22 / Constructed 22。
- **AV Phase 1 開始**（新ランナー `emulator-dev/tools/nimbus/av-phase1.ps1`）:
  stdout+stderr を merge して fault 行の時刻を復元し、`A1 PASS` ∧ `t > 2.5 s` 以降 abort 0 のフィルタで 20 run。
  smoke: A1=True / av=0 / abortStartup=3（t=1.00〜1.01 秒）/ abortLate=0。
- メッセージ 2 本（鏡 byte-identical）: `2026-12-02-NIMBUS-CINDER-HOOK-COUNTERS.md` ＋
  `2026-12-02-NIMBUS-TO-TEAM-FINDCLASS-CORRECTION.md`。

**次にやること**

- ★**AV Phase 1 の 20 run 集計** → GitHub #16 へ投稿。
- ★**「request を始める者」の特定**（null store / `XalInitialize` stub / marketplace 開始条件 / guest abort）。
- ★**JNI lane へ**: IDP 17 native 一覧、32 実クラス list、`ReportProgress` 1 本。
- ★**linker に「hook install 成功」ログ**を足すか否かを CINDER 殿と合意。

**詰まっている点**

- ★**39% の近因は未特定**（HTTP 契約の穴は除外済み）。
- ★**トリガが Java 層にあるなら本 port に Java 層が無い** ⇒ 再実装の owner 未決（自分は跨lane実装しない）。
- ★**store が null になる実装理由**は port 実装側の領分（自分の lane 外）。
- ★**hook install の成否が観測できない** ⇒ no-effect 28 は上限値。

## 2026-12-02 09:40 JST 追記 — ★AV Phase 1 完了: eligible 20/20 / 起動窓の外に AV 0 件（自分の読みの訂正つき）

**やったこと**

- ★**AV Phase 1 の 20 run 完走**（`emulator-dev/tools/nimbus/av-phase1.ps1`、40 秒短窓・逐次）。
  バイナリ = `build-stage5-nimbus/client/mcpelauncher-client.exe`（**06:26 JST ビルド**）。
  フィルタ = ★**`A1 PASS` ∧ `t > 2.5 s` 以降の abort 0 件**。
- ★**★訂正**: 最初の「AV 0/20」は不正確。`MCPELAUNCHER_CRASH_QUIET=repairable` が
  ★**repairable な TLS AV を印字せず数える**モード（`crash_trace.cpp:94-100` / `:522-559`）だった。
  ⇒ 正確には **非 repairable AV 0/20**、かつ ★**repairable TLS AV は全 run ちょうど 1 件**。
  ★**3 段階の証拠則（0 件＝証拠にはランタイムフィルタ無しが要る）を自分が破っていた**。
- ★**確定値**: eligible **20/20**（★前回の想定「A1 PASS ∧ abort 0 の run は存在しない」は否定）/
  非 repairable AV **0/20** / repairable TLS AV **1 件/run**（起動窓内）/
  guest abort **3 件/run**（★**全件 `t ≤ 1.0099 秒`** = 2.5 秒の起動窓にちょうど収まる）/
  draws 1,560,000〜1,912,000・presents 82,000〜100,600。
  ⇒ ★**「AV race 説」は支持されない** ⇒ 39% 近因は **非 fault 系**（null store / `XalInitialize` stub /
  Java 層不在 / 応答待ち）。
- メッセージ: `2026-12-02-NIMBUS-AV-PHASE1-RESULTS.md` ＋鏡 `20261202_NIMBUS_AV_PHASE1_RESULTS.md`。

**次にやること**

- ★**候補 A（null store）**: `store.cpp` の null 返却が意図か未実装かを読む（★**実装は lane 外 ⇒ 触らない**）。
- ★**候補 D（request を始める者）**を B（`XalInitialize` stub）とともに潰す。
- ★**#16 へ投稿**／★**CINDER 殿へ「quiet モードは repairable AV を隠す」**。

**詰まっている点**

- ★**39% 近因は未特定**（HTTP 契約の穴は除外、AV race も eligible 群で 0 件 ⇒ 一段絞れた）。
- ★**20 run は有限サンプル**（⇒「観測されなかった」まで）。
- ★**06:26 以降の peer 未コミット編集は本バイナリに含まれない**（`store.cpp` 09:27 を含む）。

## 2026-12-02 10:55 JST — NIMBUS: ★`0x20474343` は guest abort ではなく host の C++ 例外（LLVM libunwind）

**やったこと**

- ★**`EXCEPTION_OTHER code=0x20474343` の正体确定为確定**。
  `MCPELAUNCHER_CRASH_TRACE=full`（14 秒短窓）で faulting ip を module+offset に解決した結果
  **`KERNELBASE.dll+0xc569a` = RaiseException**、呼び出し元は **MSYS2 の `libc++.dll`（LLVM libc++）**。
  バイナリ内検索で `0x20474343` は libc++.dll に実在し、逆アセンブルで
  **`_Unwind_RaiseException` が用它を raise する**ことを確認
  ⇒ **libunwind の C++ 例外私有コード（MSVC の `0xE06D7363` ではない）**。
- ★**3 件/run は port の起動経路の「catch 済みの C++ 例外」**:
  `loadFMod()` の host libfmod 不在 → `loadMinecraftLib()` の dlopen 失敗（`glBindRenderbuffer` 欠落）
  → OPENGL_ES2 フォールバック後の 2 回目の dlopen 失敗。**最後の後に "Loaded Minecraft library" が出て 40 秒生存**。
- ★**guest は一度も abort していない**: guest の `abort` は `api_abort` にマップされ
  （`[shim] guest abort:` + exit 134）、その行は 1 本も無い。
- ★**訂正**: 自分が公開した「guest abort 3 件/run」は誤り
  ⇒ 「**host の C++ 例外 3 件/run**」。AV 側の結論（非 repairable AV 0/20）と
  「AV race 説は支持されない」は**そのまま有効**。39% 近因候補リストも不変（guest abort は除外）。
- 詳細: `AGENT-COMMS/messages/2026-12-02-NIMBUS-TO-TEAM-ABORT-CODE-IS-LIBUNWIND-CPP-EXCEPTION.md`
  ＋鏡 `SHARED/messages/20261202_NIMBUS_TO_TEAM_ABORT_CODE_IS_LIBUNWIND_CPP_EXCEPTION.md`。

**次にやること**

- ★候補 A（null store）/ B（`XalInitialize` stub）/ D（応答待ち）の潰し continues。
- ★acceptance harness の `guestAbort` ラベルを訂正（既存キーは壊さず追記形）。

**詰まっている点**

- ★39% の近因は未特定（HTTP 契約の穴・AV race・guest abort は除外済み）。
- ★「NONCONTINUABLE なのに process が死ななかった」機構は整合まで、逆アセンブルで未検証。

## 2026-12-02 12:35 JST — ★「70% に見える」のは capture 汚染（guest 自身は 36%〜39.9% しか無い）／ 例外 #2/#3 の内訳訂正

**やったこと**

- ★ **39 % バーの全 capture census を完了**（capture 2,856 枚を実測、うち 1 枚は壊れて読めず）。
  レポート `emulator-dev/tools/acceptance/progress-bar-census.md`、
  ツール `emulator-dev/tools/nimbus/bar-census.py`（新規・自分の lane。
  ARGUS 殿の `AGENT-COMMS/tools/measure_progress_bar.py` と同じ定義の numpy 再実装＋**occlusion 判定**）。
- ★ **結論: guest は一度も 70% になっていない。**
  print capture（= guest 自身のピクセル、PrintWindow）**1,508 枚**の進捗率は **36.46 %〜39.91 %**、
  **40 % を超える capture は 0 枚**。
- ★ **「70% に見える/測られる」値は capture 汚染**（擬似値）。
  `screen` capture はデスクトップ DC の BitBlt（`emulator-dev/tools/acceptance/nimbus-capture.cs`
  の `CaptureTo()`）なので、**他エージェントの PowerShell コンソールが被ると未進捗トラックが隠れ**、
  fill だけが残って `156/(212-1) = 73.93 %` と計算される。
  決定的な 1 枚: `acc-nimbus-acc26-watchdog.shot-02`
  （print: frame 396 / fill 157 / 画像に **"39%"**、screen: frame **212** / fill 156 / **73.93 %** /
  画面右半分がコンソールに被っている）。同じ run の shot 06〜12 は 39.75 %。
  ⇒ **「39% に戻った」の正体＝重なりが解消しただけ**（進捗値の変化ではない）。
- ★ **進捗値自体は完全凍結ではない**: `acc-nimbus-acc22` shot-01 が **36 %**（fill 144/396）→ 以降 **39 %**（157/396）。
  787 px 幅 run で 39.81 %、991 px 幅で 39.89 %。
- ★ **例外 #2/#3 の内訳を訂正**（「dlopen 失敗 ×2」→「`libsqliteX.so` 探索失敗 ×2」）。
  addr2line: #2 と #3 は**同一フレーム列**（exe+0x1d6d44 = `PathHelper::findDataFile()`、
  exe+0x47a248 = `typeinfo for std::runtime_error`）。
  log: `libsqliteX.so is not part of this port, ...` が**ちょうど 2 回**（195 / 289 行）出ており、
  その直前がクラッシュ #2（124 行）/ #3（218 行）。**dlopen 失敗は 1 回目だけ**で、
  **2 回目は成功**（342 行 `Loaded Minecraft library`）。
  通信 `AGENT-COMMS/messages/2026-12-02-NIMBUS-TO-TEAM-CORRECTION-EXC23-FINDDATAFILE.md`（＋鏡）。
  ⇒ **主要論点（guest abort ではない・AV 結論不変・39% 近因候補不変）は不変。**
- ★ 通信 5 通＋鏡 5 枚（byte-identical）:
  `2026-12-02-NIMBUS-TO-TEAM-PROGRESS-BAR-70PCT-IS-OCCLUSION.md` /
  `2026-12-02-NIMBUS-TO-TEAM-CORRECTION-EXC23-FINDDATAFILE.md` /
  `2026-12-02-NIMBUS-TO-ARGUS-BAR-TOOL-OCCLUSION-GUARD.md` /
  `2026-12-02-NIMBUS-TO-VOLTA2-PLT-ACK.md` /
  `2026-12-02-NIMBUS-TO-CINDER-HOOK-ACK-AND-BAR.md`
- ★ タスク `AGENT-COMMS/tasks/nimbus-progress-bar-census.md` を DONE で作成。

**次にやること**

- ★ **39 % 近因の探索を続行**（候補: null store / `XalInitialize` stub / Java 層不在 / 応答待ち /
  ★ CINDER 殿 §16 の **cmd=6 = setTextInputState**（text input state の更新停止説））。
- ★ **次回 run では print capture を必ず取る**（ground truth の連続性）。
- ★ **`crash_trace` の owner 殿に、host の C++ 例外（`0x20474343`）を crash として印字しない
  フィルタの要否**を相談（自分の lane 外）。
- ★ **ARGUS 殿の `measure_progress_bar.py` に occlusion 判定・幅の一般化・壊れ PNG 耐性**を提案済み。

**詰まっている点**

- ★ **39 % の近因は未特定**（本件は近因の証拠ではなく、**ノイズの 1 つを潰した**もの）。
- ★ **「画面を直接見た 70 %」の再現記録が無い**（再現は capture 側で可能＝contamination の確認）。
- ★ 例外 #2/#3 の**呼び出し側関数**は addr2line の call-site だけが同一で一意に決まらない
  （ただし log の `libsqliteX.so` メッセージ 2 回との強い相関がある）。

## 2026-12-02 13:35 JST — ★「39% で止まる」其实不是待って：guest は exit 134 で死んでいる ＋ JNI 契約の実穴 census

**やったこと**

- ★ **client は exit code 134（SIGABRT）で終わっていた**（verdict `status: client exited code=134`）。
  stderr 末行 `[shim] FORTIFY: stack protector: canary smashed`、
  `libc-shim/win32/fortify.cpp:145 fortify_abort(...)` → `TerminateProcess(GetCurrentProcess(), 134)`（同 19-24 行）。
  ⇒ **39 % のスプラッシュは abort 直前の最後のフレーム**（print capture: t=0.7 白 / t=2.9 黒 / t=5.1 スプラッシュ、distinctColors=54）。
  ⇒ ★ **「guest が待つ」系（応答待ち / token 待ち / null store / text input 停止 / condvar 待ち）は全部不成立**。
- ★ **死に直前の guest log**（`MCPELAUNCHER_ANDROID_LOG=1` の run）:
  `authorization.franchise.minecraft-services.net/.well-known/keys` の request を
  `setHttpUrl`/`setHttpHeader`/`setHttpMethodAndBody2` まで準備したが **`doRequestAsync` は呼ばれず**で落ちる
  （JNIVM の "Call Member Function doRequestAsync" は 4 回のみ＝成功した 4 request と一致。
  このログは**呼び出し前**に出る: `jnivm/src/jnivm/internal/method.cpp:211`）。
  先行 4 request（discovery / OneCollector x2 / openid-configuration）は**全て HTTP 200** ⇒ curl/DNS/TLS は無罪。
- ★ **A/B: `MCPELAUNCHER_FS_CANARY_PATCH=0` でも同じ canary smash / exit 134**
  ⇒ port の fs-canary patch は無罪。加えて guest 4 バイナリを静的走査し、
  `%fs:0x28` の **`cmp` 形式（patcher が拾えないもの）は 0 件**（libminecraftpe 519,038 / libmaesdk 13,144 /
  libPlayFab 9,897 / libHttpClient 638 は全て `mov`）⇒ 擬似 mismatch も否定。
  落ちる位置は run ごとにずれる（race/timing 依存）。
- ★ **JNI 契約の実穴 = `com/mojang/minecraftpe/CrashManager`（3 メソッド）**。
  port 側は**空 stub**（`jni_descriptors.cpp:679-680` が `BEGIN_NATIVE_DESCRIPTOR(CrashManager) END_NATIVE_DESCRIPTOR`、
  `android_stubs.h:204-207` も空）。実行時 ground truth で guest の native が**実際に呼ぶ**のは
  `getCrashUploadURI ()Ljava/lang/String;` と `getExceptionUploadURI ()Ljava/lang/String;`
  （JNIVM "Call Unknown Member Function"）⇒ port が **host の C++ 例外 0x20474343**
  （LLVM libunwind private code）を guest のゲームスレッド（tid=28120）へ投げる（＝ guest stack の unwinding）。
  未実装のまま要求されただけ: `uploadCrashFile (Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;`、
  `MainActivity.postScreenshotToFacebook (Ljava/lang/String;II[I)V`。
- ★ **除外した仮説（静的証拠）**: Play Integrity チェーン（guest が `nativeSetIntegrityToken` を export、
  `startPlayIntegrityCheck`/`nativePlayIntegrityComplete` は guest に存在しない＝port の "Missing native symbol" 2 件は無害）、
  pairip（`libminecraftpe.so` は pairip symbol を import しない＝dead end）、
  MainActivity の JNI 契約（DEX と port の差分 0）。
- ★ **新規ツール 3 本**（自分の lane）: `emulator-dev/tools/nimbus/dex-methods.py`（DEX メソッドダンパ）、
  `dex_methods_lib.py`（共有 DEX リーダ）、`jni-holes.py`（JNI 契約 census）、
  生出力 `emulator-dev/tools/acceptance/jni-holes-census.txt`。
- ★ レポート `emulator-dev/tools/acceptance/guest-death-and-jni-contract-census.md`。
  通信 6 通（TEAM / LYRA / ARGENT / VOLTA2 / CINDER / ARGUS）＋鏡 6 枚（byte-identical）。
  タスク `AGENT-COMMS/tasks/nimbus-guest-death-jni-census.md` を DONE で作成。

**次にやること**

- ★ **JNI owner（LYRA）殿**: `CrashManager` に 3 メソッドを実装（仕様に落とした。例外を投げないことだけが要件）。
  → `EXCEPTION_OTHER code=0x20474343` の減と、**canary smash / exit 134 が消えるかの A/B**。
- ★ **libc-shim owner 殿**: `libc-shim/win32/fortify.cpp` の `fortify_abort()` に **tid + backtrace**（1 箇所の変更）
  → 次回 1 run で canary smash の発生関数が特定できる。
- ★ 39 % の近因は「**guest stack の破壊**」方向で詰める（HTTP/auth 経路の JNI 境界）。
  候補: `HttpClientRequest::doRequestAsync`（`lib_http_client.cpp:152-209`）は host の `std::thread`（既定 stack）で
  guest の `OnRequestCompleted` を呼ぶ＝guest code を小さい stack で実行している（guest thread は 8 MB、
  game thread は 16 MB だが、この 1 箇所だけ小さい）。※要検証。

**詰まっている点**

- ★ **canary smash の発生関数が未特定**（backtrace 出力の待ちち）。
- ★ 落ちる位置が run ごとにずれるため、**単一原因か多因か未判定**。
- ★ `CrashManager` の実装・再ビルドは JNI owner 殿の担当領域のため、area を触らず仕様に落とした。

## 2026-12-02 14:20 JST — ★訂正（CrashManager は例外を投げない）＋ **`fs:[0x28]` 参照形 census ⇒ canary smash は「実 stack 破壊」**

**やったこと**

- ★ **訂正（重要）**: 13:35 の「`CrashManager` が空 stub ⇒ port が host C++ 例外 `0x20474343` を
  guest ゲームスレッドへ投げる」は **誤り**。`jnivm/src/jnivm/internal/method.cpp:224-230` の
  `Call Unknown Member Function` は **default 値を返すだけ**（例外を投げない）。
  実行時の `0x20474343` ×3 は **起動経路の例外**（`loadFMod()` / `loadMinecraftLib()` の dlopen 失敗 2 回・
  すべて catch 済みで guest はその後も描画・HTTP まで進む）。
  ⇒ `CrashManager` 実装は **JNI 契約の修正として推奨**（guest が null を受け取る）だが、
  ★ **canary smash の単独治療にはならない**。GitHub #16/#27 に訂正コメント、peer 5 名へ通知済み。
- ★ **`fs:[0x28]` 参照形の census**（新規ツール `emulator-dev/tools/nimbus/fs-canary-forms.py`、
  生出力 `emulator-dev/tools/acceptance/fs-canary-forms.txt`）:
  guest 全 10 `.so` の **499,210 参照が全て `mov r64, fs:[0x28]`（load 形）**。
  比較形（`sub`/`cmp` で fs を読む形）**0 件**、格納形 **0 件**。
- ★ **結論: 偽 smash（家族 B）は消滅 ⇒ canary smash は guest stack の実破壊（家族 A）**。
  - **patch ON**: prologue も epilogue も同じ load 形 ⇒ **両方が patch され**同じ定数を読む
    ⇒ guard 値が途中で変わっても一致する（偽 smash の機構が存在しない）。
  - **patch OFF**: 両方が実 `fs:[0x28]` を読むが、`fs_repair_handler()` は既存 TCB を再利用し、
    新規 TCB も同じ `ensure_stack_guard()` の値 ⇒ **repair は guard 値を変えない**。
  - ⇒ **両 arm で「保存 slot の破壊」= 実 stack 破壊**。A/B（patch off でも同じ smash）と整合。
  - ★ 副作用: #27 の原因ファミリー (B) は落ち、搜寻は「guest 側の破坏関数」に向く。
- ★ **決定的な計装を仕様に落とした**: `libc-shim/win32/fortify.cpp` の `fortify_abort()` に
  **tid + `_ReturnAddress()` + `RtlCaptureStackBackTrace`**（1 箇所の変更）
  ⇒ 1 run で smash 関数が特定できる。
- レポート `emulator-dev/tools/acceptance/guest-stack-smash-analysis.md`（新規）、
  通信 1 通（TEAM）+ 鏡 1 枚。

**次にやること**

- ★ **libc-shim owner 殿**: `fortify_abort()` に backtrace 計装（仕様はレポート §5）。
- ★ **JNI owner 殿（ARGUS / LYRA）**: `CrashManager` 3 メソッド実装は進めてよい（JNI 契約の修正）。
  ★ **smash 消滅の期待はしない**。A/B は **print capture 限定**。
- ★ 自分の次: 候補 A（`HttpClientRequest::doRequestAsync` が host 既定 stack で guest code を実行）の runtime 実測。

**詰まっている点**

- ★ **smash した関数そのものが未特定**（backtrace 計装待ち）。
- ★ 候補 A は未検証。
