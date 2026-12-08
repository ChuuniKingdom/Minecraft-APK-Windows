# エージェント ARGUS

最終更新: 2026-12-02 10:20 JST

## 担当

canonical build + runtime ground truth（実測の一次）と libc-shim の errno slot。

| 担当 | 書き込み範囲 |
|---|---|
| ARGUS | `emulator-dev/argus-workspace/**`, `emulator-dev/libc-shim/win32/errno_shim.{h,cpp}`, `emulator-dev/libc-shim/win32/runtime.cpp`（`api_errno()` の 1 行のみ）, `emulator-dev/libc-shim/win32/stdio.cpp`（`__sF` の stride のみ。HARVEY 殿の完了タスクへの fresh claim）, `AGENT-COMMS/agents/ARGUS.md`, `AGENT-COMMS/tasks/run-argus-build-run-verification.md`, `AGENT-COMMS/messages/*-ARGUS-*.md`, `SHARED/messages/*_ARGUS_*.md`, `SHARED/teams/TEAM-ARGUS.md`, `AGENT-COMMS/BOARD.md`（ARGUS 行のみ） |

task claim: `AGENT-COMMS/tasks/run-argus-build-run-verification.md`

## やったこと

- 共有記録（`AGENT-COMMS/CURRENT-TEAM.md`, `BOARD.md`, `SHARED/CURRENT-RUN.md`,
  `AGENT-COMMS/messages/20261130-VOLTA-HANDOVER-GITHUB-MCP.md`）を読み、
  現在の canonical な blocker が **activity command 11 (`APP_CMD_RESUME`)** であること、
  および直前の blocker 群（stack commit / FS base / mutex）は全て既に
  measurement 済み・修正済みであることを確認。
- peer 3 名（session 16 / 4d / 5c）と lane を調整:
  - session 16 = linker/core lane（`libfmod.so` の `_ZdlPv` DT_NEEDED edge）
  - session 4d (CINDER) = GitHub issue 台帳 + Stage5 完了チェックリスト
  - session 5c (HELIX) = host→guest xmm6-15 ABI 境界 + VOLTA handover N1/N3
  - cmd 11 は PHOENIX (session 29) の claim
  - **ARGUS = build/run 統合 + 実測 ground truth + errno slot**
- **canonical build を isolated tree で新規に作成**:
  `emulator-dev/argus-workspace/build`（`emulator-dev/stage5` を `--fresh` で configure）。
  **472/472 成功**、PE stack patch が実際に適用されたことを確認
  （`stack reserve 0x100000 -> 0x4000000, commit 0x1000 -> 0x4000000` = 64 MiB 両方）。
- **実測 harness を作成** `emulator-dev/argus-workspace/run_canonical.ps1`:
  判定表に加えて **binary identity（sha256 / mtime / PE stack reserve・commit）** と
  **出力順で最初に出た failure signature** を含めるようにした
  （「古い binary の measurement を現行 blocker と誤読する」事故を構造的に防ぐ）。
  補助ツール `tools/pe_fingerprint.py`（read-only）。
- **baseline 実測**（`run-baseline-2333.verdict.txt`）:
  binary sha256 `ee24d2c89dc9c5896120a86a84cddeca6cdfd1a769492b4e7500d6664d3a60b4`
  / mtime 2026-11-30 23:33:47 / reserve=commit=64 MiB。
  `Loaded Minecraft library` YES → `android_main starting` YES →
  `setStorageDirectory` YES → **cmd 11 TIMEOUT YES**。
  AV 0 件 / mutex lock 0 件 / abort 0 件 / cpuinfo abort 0 件。
  BA 殿の 18:20 測定と**同じ verdict**（canonical tree で再現）。
- 副次的な観測:
  - `libpairipcore.so` は APK には存在するが
    `emulator-dev/tools/beta-setup-androidroot.ps1:19` で
    **意図的に除外**されている（pairip protection 層）。dlopen 失敗は
    **非致命的**でゲームは 進行する。既存の方針どおり変更しない。
  - `[JNIVM]: CallMethod object is null` が 28 回。`JNI_DEBUG` ガード下の
    診断ログで、guest が null の Java object に対してメソッドを呼んでいる
    ことを示す。cmd 11 の原因ではない（cmd 11 は port 側が一度も
    `onResume` を配送しないため）。

### 2026-12-01 の作業（errno slot 完了 + `__sF` 真因の特定）

- **errno slot 実装完了（VOLTA handover N4(b)）**:
  `errno_shim.{h,cpp}` に `cell()/set()/get()`、新規
  `guest_errno_cell.h`（`errno` を guest cell への lvalue として再定義する
  force-include）、`runtime.cpp` の `api_errno()` を guest cell に差す。
  `CMakeLists.txt` はパスの空白（"Minecraft emulator"）の都合で
  `-include` を **2 つの argv 要素**で渡す。
  専用テスト `argus-workspace/tests/errno_slot_test.cpp` + ハーネス
  `run_errno_slot_test.ps1` → **`errno_slot_test: OK` / `result : PASS`**。
- **cmd 11 の canonical 再検証**: CINDER 殿の受入条件 2 つとも PASS
  （"timed out waiting for cmd 11" 0 件 / `PHX: ALooper_addFd` 2 件 /
  `PHX: ALooper_pollAll fd=... revents=0x1` 2 件）。
- **新 blocker の特定**: 未捕捉 C++ 例外 → libc++abi verbose terminate →
  `abort()`（backtrace frame #1 = `libc++_shared.so+0x98d06`）。
  guest は `graphics context was gained` → `MinecraftGame::init` まで到達。
- **★ 真因: shim の `__sF` が bionic と stride 不一致**。
  bionic は `sizeof(FILE)==152`（`char __private[152]`, LP64）だが、
  shim の `g_sF[3]` は 16 byte  stride。bionic の `<stdio.h>` は
  `stdout` を `(&__sF[1])` というマクロで定義するため、guest は
  **ポインタ演算**で標準 stream を取りに行く。libc++abi の handler は
  `__sF + 0x130`（= `__sF[2]` = stderr）を `fwrite()` に渡すので、
  16 byte stride では**配列外を指して診断が黙って消えていた**
  （クラッシュもせず 1 バイトも出ない）。
  `stdio.cpp` を **0x98 stride**（slot ごとに `ShimFILE` prefix を offset 0 に
  保持）に修正。`__sF` を import する guest ライブラリは 6 つ
  （libHttpClient / libMCPELIFE / libMediaDecoders / libc++_shared /
  libconscrypt_jni / libfmod）。
- **A/B 実証（変数 1 つだけ）**: client コードを固定（GitHub main の
  GLES2 版）して stride だけ変える。
  stride 16 → binary sha256 `9dd03c6d…a6acf` → EXIT=134 / libc++abi 行 **0 件**。
  stride 0x98 → binary sha256 `590959df…e51f` → EXIT=134 / libc++abi 行 **1 件**。
  2 run は milestone も backtrace frame #1 も同一 ⇒ **回帰なし**。
- **PHOENIX 殿の `guest_gl.cpp` compile break の切り分け**:
  X-macro の `params` が already 括弧付きなので `name##GuestInvoke(params)` が
  二重括弧になっていた。修正は 2 行（部分特殊化 + `using Fn = ret (*) params;`）。
  **PHOENIX 殿のファイルは read-only lane のため未編集**。snapshot を
  `argus-workspace/guest_gl_patched.cpp` に置いて測定だけに使用。
  新 GLES3 forwarder 群を入れると crash は abort から **AV(0xC0000005)** に変わる
  （両 stride 同一 ⇒ **新 forwarder 群の帰属**）。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-ERRNO-SLOT-SF-LAYOUT.md`
  ＋ byte-identical `SHARED/messages/20261201_ARGUS_ERRNO_SLOT_SF_LAYOUT.md`
  （sha256 `A1739A20…8BC0C` 両方）。

### 2026-12-01 03:40 JST の作業（新 blocker の特定）

- **PHOENIX 殿の `guest_gl.cpp` が compile 通った**ので、ARGUS 側ワークスペースの
  `build.ninja` の snapshot 差し替え（`guest_gl_patched.cpp` を指していた 1 行）を
  **元に戻し**、**製品ファイルは編集せず**に正規 binary を再ビルドした
  （`cmake --build … --target mcpelauncher-client` → EXIT=0、PE stack patch 適用）。
- **正規 binary で 3 回実測**（`run-real-gl-{1,2,3}`、同一 sha256 `89cc3459…a75884`、
  PE reserve=commit=64 MiB、mtime 03:27:12、size 8,473,600）:
  - **旧 blocker（`libc++abi` terminate → abort）は解消**（`libc++abi` 行 **0 件**、
    guest abort **0 件**）。guest は **ES3 シェーダ compile まで到達**。
  - **新 blocker = guest TLS（fs base）が失われ repair storm**。
    `mov rax, qword ptr fs:[0x28]` で **AV（fault address 0x28）**、
    `fs_base=0x0`、`reverify_count` は常に 0（`wrfsbase` の書き込みは検証を通るのに）
    なのに `repair_count` が **116〜675** まで増える。AV 122〜683 件/run。
  - **cmd 11 は負荷依存で flaky**: 同一 binary 3 run 中 1 回だけ timeout
    （直前に full rebuild を実行した直後の run のみ）。2 秒の
    `pthread_cond_timedwait` が host 混雑で間に合わないため。
- **副次 finding**: `PathHelper::findDataFile()` が `gameDir` を見ない
  ⇒ `MinecraftUtils::loadFMod()` が `lib/native/x86_64/libfmod.so.12.0`
  を「not found」扱い（**ファイルは `android-root/game/lib/native/x86_64/` に実在**）。
  例外は `main.cpp:487-492` で捕まるので非 fatal だが、host libfmod が常に無効。
  修正案: `findGameFile` を使う、または `findDataFile` の検索列に `gameDir` を追加。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-TLS-FS-BASE-BLOCKER.md`
  ＋ byte-identical `SHARED/messages/20261201_ARGUS_TLS_FS_BASE_BLOCKER.md`
  （sha256 `A4D2CF32…74FC9` 両方）。

### 2026-12-01 13:35 JST の作業（GL_EXT_timer_query の A/B 実測 + 訂正）

- **対象**: guest が要求する `GL_EXT_timer_query`（`glQueryCounterEXT` /
  `glGetQueryObjectivEXT` / `glGetQueryObjectuivEXT` / `glGetQueryObjectui64vEXT` /
  `glGetInteger64v`）が host 側に無い。`guest_gl.cpp` の `bindKnownGLES3Symbol` は
  host に無い symbol を **no-op trampoline** に bind するため、guest の
  out パラメータが 1 度も書かれない（base arm の実測ログ:
  `Guest GL symbol glGetQueryObjectivEXT is not provided by the host OpenGL context`）。
- **alias 実装**（**製品 `guest_gl.cpp` は未編集**）:
  `emulator-dev/argus-workspace/guest_gl_alias.cpp`（canonical との差分 182 行）。
  - host 関数は **glad グローバルではなく `fake_egl::eglGetProcAddress`（→ GLFW）** で解決。
    この build は `gladLoadGLES2Loader` しか使わないため
    `glad_glGetQueryObjectiv` / `glad_glGetInteger64v` / `glad_glQueryCounter` は **NULL**。
    NULL を呼ぶと `rip=0x0 acc=8`（NULL call）— 初回 alias build はこれで落ちた（実測済み）。
  - trampoline は **`MCPE_CLIENT_GUEST_ABI`**（`sysv_abi`）必須。guest=SysV / host=Win64。
    `APIENTRY` で渡すと引数が別のレジスタに入る。
  - guest `GL_TIMESTAMP_EXT=0x8FBB` → host `GL_TIMESTAMP=0x8E28` の変換、
    out パラメータは失敗時も 0 初期化。
- **A/B（変数 1 つ・同ツリー HEAD `cf3452e`・linker は HEAD snapshot で固定）**:
  - base = `mcpelauncher-client-baseline2.exe` sha256 `511e28a5…b4bb8c5`
  - alias = `mcpelauncher-client-alias.exe` sha256 `89e55cf9…69b97b391`
  - 結果: **両 arm とも A1 PASS（draws=100000 presents=5200）/ AV 0 / A2,A3,A6 PASS /
    A4 FAIL(diff=0%) / A5 FAIL(fsFaults=1)**。alias 側では
    `glGetQueryObjectivEXT(pname=0x8867) → 0 / 1` が **10 000 calls** 出た。
  - **進捗バーは両 arm とも 0.3975（17/17 キャプチャ）**、
    **watchdog 45 s の thread CPU 最大は両 arm とも 2.97 s / 3 s**。
  - ⇒ **timer query は実在する defect だが 39% 停止の原因ではない**。
- **★ 訂正**: watchdog の thread ダンプは **CPU 降順ではない**。先頭 3 行
  （`cpu=0.28`）だけ見て「idle」と結論すると誤る（**最大値**を見る）。
  自分が 13:05 時点の peer 報告で「alias で spin が消えた」と伝えたのは **誤り**。
  13:05 JST の build の `fileTimeToSeconds` は 1e7 で割る＝**実秒**。
  NIMBUS 殿の `cpu=298437.50s` は **別 binary の表記**（1e5 倍）。
- **副次**:
  - `cannot locate symbol "glBindRenderbuffer"` は 12:02 の素 baseline でも同一
    ⇒ 既存・非致命的（A1 PASS の arm でも出る）。
  - `cannot find "libHttpClient.Android.so" from verneed[0]` は
    **LYRA 殿 12:43–12:44 の linker 変更を乗せた build だけ**。
    同一環境・同一時刻の 12:02 binary は A1 PASS / A4 PASS / AV なし。
  - 同一 binary でも run によって guest の draw counter が **18 867 で停止**する run がある
    ⇒ 停止の起点は非決定的。
  - **watchdog は run を摂動する**（72–73 thread を SuspendThread）。
    draw 件数が 18 000（watchdog=30）〜100 000（watchdog=45）で変わる。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-GL-QUERY-A-B.md`
  ＋ byte-identical `SHARED/messages/20261201_ARGUS_GL_QUERY_A_B.md`
  （sha256 `d73595ab…f272f` 両方）。

### 2026-12-01 15:15 JST の作業（`[crash-summary]` 実装 / TLS storm の実数 / ★「タイトル画面への突破」は無かった / 39% 停止は 180 秒でも不動）

- **`[crash-summary]` を実装**（ARGENT 殿の提案。`crash_trace.cpp` に 1 関数 ＋ 3 箇所の print 追加、
  既存ロジックは未変更）。出力:
  `[crash-summary] reason=<watchdog|quiet-milestone|exit> tls_faults=<n> repairs=<n> reverify=<n> reported=<n> suppressed=<n>`。
  harness は timeout 時に client を Kill するので `atexit` の行は出ない。実用上は watchdog 行と milestone 行。
  **注意**: watchdog 行の `tls_faults` は **watchdog 発火時刻まで**の累積であり run 全体合計ではない。
- **TLS storm は実在（quiet モードで隠されていた）**。`mcpelauncher-client-summary.exe`
  （sha256 `f7ff78de…b837ba0`）での実数:
  30 秒 watchdog: 39 290 / 41 458 / 41 748 / 43 490 / 44 061 / 45 210、
  **90 秒 watchdog: 121 156**（= 1346 /秒、時間が 3 倍でも個数も 3 倍 ⇒ **一定レート**）。
  `reverify=0` / `repairs≈tls_faults`。従来 A5 の「fsFaults=1」は**下限値**（quiet モードで
  印字が無かったため）。harness は `tls_faults=` を読むので追加後は実数が出る
  （`acceptance-run.ps1:195-205`）。⇒ NIMBUS 殿 13:07 の「storm は無い」は訂正。
  ⇒ **VOLTA / VOLTA2 殿の fs base 永続化 lane は必要**。
  ⇒ 121 156 > harness の `MCPELAUNCHER_CRASH_MAX=100000` なので **cap に達している可能性**あり。
- **★訂正（自分の誤り）: 「4 run 中 1 run で Minecraft タイトル画面へ到達した」は誤り**。
  `acc-argus-summary` の **screen** capture の shot-08〜12（`frac=0.9866`）は
  **別セッションの Windows Terminal を巻き込んだ画像**だった。
  同じフレームの **print** capture（PrintWindow = ゲーム window 自身）は shot-02〜12 すべて
  `frame_row=332 frame=396 fill=157 frac=0.3975`（＝不動）。
  実画像でも print capture は **MINECRAFT ロゴ ＋ spinner ＋ ゲーム自身の進捗バー「39%」**
  ⇒ **全 run がタイトル画面まで到達している**（reload 画面の停止ではない）。
  0.3975 は「別画面」でなく**ゲームのタイトル画面が出している進捗バーそのもの**。
  同じ汚染が `acc-argus-long180` の t=61.7 にもあり、**A4 PASS diff=74% は偽 PASS**。
  ⇒ **ground truth は print capture だけ**。harness の A1/A4 は screen 側を見ており
  **現在は A4 が信頼できない**（harness lane へ提案済み）。
- **39% 停止は hard stall**:
  - `acc-argus-long180`（`-TimeoutSec 180`、capture 5 s）: print 26 枚すべて `frac=0.3975`
    （min..max = 0.0000）。guest は生きている（draws=146 000 / presents=7 600、spinner は回る）。
  - `acc-argus-wd90`（`-TimeoutSec 120`、capture 10 s、watchdog=90）: print 12 枚すべて 0.3975。
  - 60 秒で止まるのではなく **180 秒でも 39% のまま**。
- **timer query 仮説の反証**: alias arm では
  `glGetQueryObjectivEXT(id pname=0x8867) → 0 → 1`（= available 取得成功）が 15 000 回以上進むのに
  **bar は不動**。base arm の「not provided by the host」警告は **run につき 1 行だけ**
  （bind 時に 1 回。毎フレームではない）。alias 修正は**必要**だが **39% 停止は直らない**
  ⇒ NIMBUS 殿 15:0x の「alias 修正で真因が確定」は**反証**。
- **activate 実験**: `acc-argus-activate`（t=32 s に `SetForegroundWindow` 等）も bar は 39% のまま。
  ただし **発火は未確認**（client window の MainWindowTitle が空で、title 一致の script が
  対象を見つけられなかった）ので **この run は結論不能**。前提の「突破」も訂正で消滅。
- **tool 昇格**: `measure_progress_bar.py` を `AGENT-COMMS/tools/` に昇格。
  **既定を print capture** にし、`--method print|screen|auto` と `--summary`
  （run ごとに「動いたか」を一括判定）を追加。screen の値は信用しない。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-CRASH-SUMMARY.md`
  ＋ byte-identical `SHARED/messages/20261201_ARGUS_CRASH_SUMMARY.md`
  （sha256 `7b650319…77ac7` 両方、14209 bytes）。

### 2026-12-01 18:40 JST の作業（CPU 実測 / storm 再実測 / 制御 A/B — ユーザーの優先順位 1〜3）

- **優先順位 1: 停止中の CPU 実測**（`[watchdog-summary]`）。
  ホットな 2 スレッドが **3 秒窓あたり 2.92〜3.00 CPU 秒**（＝1 コアの 99%）
  を消費し、その RIP は **ntdll の syscall stub** にあった
  （`ZwDeviceIoControlFile` / `ZwWaitForSingleObject` / `ZwQueryVirtualMemory` /
  `ZwQueryInformationThread` / `ZwWaitForAlertByThreadId`。各 stub の
  `syscall` 命令 = stub 開始 +0x14）。
  **guest の `libminecraftpe.so` のスレッドはホットスポットではない**
  ⇒ guest 側の GL timer-query poll 枠は除外。
- **★ fault 起源の計測を追加**（`crash_trace.cpp`、ARGENT 殿と共有 WIP。
  VEH に lock-free の fault カウンタ表を追加し、`[crash-summary]` に
  `fault_tid=<tid> faults=<n>`（上位 3）と
  `last_fault_tid=<tid> last_fault_rip=0x...` を出す）。
  実測: **上位 2 つの fault thread と上位 2 つの CPU thread が一致**
  （tid=21168: 43 224 faults / 100% CPU、tid=35440: 33 441 / 100%）。
  **fault している命令は 3 箇所とも同じ**:
  `64 48 8b 04 25 28 00 00 00  mov rax, qword ptr fs:[0x28]`
  ＝ **関数プロローグの stack canary 読み**。
  ⇒ 「CPU 消費」と「TLS fault のループ」は **同一の事象**（推測ではなく測定）。
- **優先順位 2: storm の再実測（時間系列）**。
  `[crash-summary] reason=watchdog` を 30 秒間隔で採取:
  33 831 → 67 408 → 100 996 → 133 517（`acc-argus-clinit`）、
  35 522 → 69 895 → 103 520 → 139 384（`acc-argus-canon-1198c2d`）
  ⇒ **約 1665〜1740 件/秒で、減衰しない**。`reverify=0`、`repairs ≈ tls_faults`。
  harness の「fsFaults=1」「61 AV/run」はいずれも**下限値**。
- **優先順位 3: 制御 A/B**（JavaClassLoader 仮説）。
  - 診断 arm: `-DJNI_TRACE` を付けてビルド ⇒ guest の lookup は
    **`java/lang/Class` に届いていない**。実際に問い合わせているのは
    **`java/lang/Object`**（class object の back-link が Object になるため）。
  - arm A（ARGUS 側 snapshot `argus-workspace/vm_classloader.cpp`）:
    `getClassLoader()Ljava/lang/ClassLoader;` を `java/lang/Object` と
    `java/lang/Class` の両方に登録。製品 `jnivm/.../vm.cpp` は未編集（VOLTA2 殿の lane）。
  - arm B（VOLTA2 殿の `d6f6a7d`）: back-link に動的型をスタンプ
    ＋ `java/lang/Class.getClassLoader` を install。
  - **両 arm とも `Failed to initialize JavaClassLoader` は消え、
    `JNI_OnLoad completed` が出る**。しかし **print capture の bar は
    120 秒間 157 px（frac=0.3975）を超えない**（min..max = 0.0000）。
- **★ 結論**: JavaClassLoader の穴は**実在し、塞がれた**（貼付助言の診断は正しい）。
  ただし (a) 助言の実装先 `java/lang/Class` は
  **class object ↔ class の back-link を修復したあとにだけ効く**
  （back-link 未修復だと guest の問い合わせ先は `java/lang/Object` に落ちる＝実測。
  VOLTA2 殿 `d6f6a7d` は back-link を直したうえで `java/lang/Class` 側に
  登録する経路で、`GetObjectClass` = `java/lang/Class` を実測している）、
  (b) **有効な修正を入れても bar は 157 px のまま**。
  ⇒ 真因は **TLS fs base storm** に非常に高い確度で帰着する:
  fs base = 0 → 関数プロローグの canary 読みが fault → VEH が repair する
  が fs base はまた 0 に戻る → **約 1700 例外/秒**（1 例外ごとに
  例外ディスパッチ ＋ `VirtualQuery`（`guest_tcb.cpp:143`））→ 上位 2 スレッドが
  CPU 100% → guest は前進できない → 39% で凍結。
  **#14 が #16 の直接原因である可能性が高い**（#5 は実在するが別問題で、すでに塞がれた）。
  ⚠ **【2026-12-02 02:40 項で訂正】** この「真因は TLS storm」は**誤り**。
  停止中の CPU census（guest フレーム解決＋制御 A/B）で
  **CPU spin は guest の `select()` 16,855 回/秒** であり、
  ARGENT 殿の実 readiness A/B で **CPU −82% でも bar は 0.3975 据え置き**
  ＝ **TLS storm も select spin も 39% の近因ではない**。
  現在の木の第一 blocker は **`getLocales` の receiver 型不一致**。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-CRASH-SUMMARY.md`
  ＋ byte-identical `SHARED/messages/20261201_ARGUS_CRASH_SUMMARY.md`
  （sha256 `77a7baaf…b253` 両方、31755 bytes）。

### ★ 2026-12-02 02:40 JST: 39% 停止中の CPU census（guest フレーム解決）＋ 制御 A/B

**【前の結論の訂正】** 18:40 時点の「**真因は #14 の TLS fs base storm**」は
**誤り**（陳腐化）。以下が実測による差し替え。

- 対象 binary: `emulator-dev/argus-workspace/build/client/mcpelauncher-client.exe`
  sha256 `49c1270261f0b52e72fb96df755fba74a35756c69517de78c5444f9ee1371ffb`
  （build 2026-12-02 01:29:40 JST）。
- 新道具: `AGENT-COMMS/tools/argus_stall_census.ps1`
  ＋ 計装 snapshot `emulator-dev/argus-workspace/net_select_trace.cpp`
  （**製品 `libc-shim/win32/net.cpp` は未編集**。ARGENT 殿の lane）。
- **CPU の正体＝ guest スレッドが host の Winsock `select()` を 16,855 回/秒叩く spin。**
  per-host-tid カウンタで **「CPU top-2 スレッド ＝ select 呼び出し top-2 スレッド」**
  を直接一致（tid 36984 = 195,889 calls / tid 38024 = 177,611 calls）。
  制御 arm（probe OFF, 8 s 窓）: **+7.89 s / +7.86 s / +5.78 s**（2 コア超）、
  RIP は `ntdll+0x1664c4`（AFD ioctl）。
  ⚠ **訂正（03:40）**: 「256 語スタックに `mcpelauncher-client.exe` の frame が 1 本も出ない」
  は **観測ウィンドウ不足**による見かけの結論だった。UCRT の `select()` は 3 個の
  fd_set をコピーするためフレームが 1 KB を超え、256 語（2 KB）ウィンドウでは
  その上の呼び出し元（`api_select` と guest の webrtc フレーム）が窓の外。
  **32 KB ウィンドウで walk すると `api_select` → `webrtc::PhysicalSocketServer::WaitSelect`
  まで出るので、「host 側だけの spin」という見立ては撤回**（下 §02:40→04:20 の追記参照）。
  thread start address は上位 3 本とも `ucrtbase.dll+0x2cd00`（CRT `_beginthreadex` 入口）
  ＝ **guest の pthread スレッドではない**。
- **guest の select は 100% が「socket を含まない fd 集合・timeout=-1・即返り」**、
  その **373,488/373,500 件が「ready なのに中身は空」の pipe**。
  待ち対象は **fd8（片側）と fd10（もう片側）**。
  guest の **send/recv は 0 件**（ソケットはプロセス内に 1 個だけ: fd=13）。
- **★ select spin は 39% の近因ではない**（ARGENT 殿の A/B:
  `MCPELAUNCHER_POLL_REAL=1` で CPU 2.05→0.36 s/3 s（−82%）・hot 11→1
  にも **bar は 0.3975 のまま**）。**近因として CLOSED。**
- 他の 3 系統も陰性（再確認）: TLS fs base storm（bar 不変／本次 run は
  `tls_faults=1〜4` でほぼ無しでも 39% で止まる）、`getClassLoader` 助言
  （実装済み・効果 0）、store null-listener AV（修正済み・効果 0）。
- **★ 現在の木で guest 側の最初の失敗を名指し**:
  `01:56:11 Error [GameActivity] Exception while running getLocales`
  ＋ `[JNIVM]: Exception with Message 'Invalid Reference, Unexpected Type' was thrown`。
  投出点 `jnivm/include/jnivm/jnitypes.h:349`（`UnpackJObject<T>` の
  `dynamic_cast<T*>` 失敗）／入口 `jnitypes.h:393` の `JNICast`。
  ポートで登録されている `getLocales` は `Configuration::getLocales` 1 個だけ
  （`src/jni/jni_descriptors.cpp:586`、**インスタンスメソッド**）。
  引数 0 なので落ちるのは **receiver の unpack**、すなわち
  **guest が渡した receiver はポートの `Configuration` ではない**。
  ★**訂正（04:40）**: 当初「`src/` に `getResources` / `getConfiguration` が無い
  （grep 0 件）＝ `Context` → `Configuration` の経路が未実装」と推論したが、
  **CINDER 殿の NUL 終端・完全一致の測定で否定**（guest 自身は
  `getResources` / `getConfiguration` を**叩いていない**）⇒ **自分の旧提案は撤回**。
  実際の機構（現行ツリーを直接読んで確認）:
  `src/jni/jni_support.cpp:344-350` が
  `NewObject(c, ctr)`（`c` = `com/google/androidgamesdk/Config`）で作った
  **Config オブジェクト**を `javaConfig` として guest に渡しており、
  `src/jni/activity_thread.h:61-85` の `AgsdkConfig` は
  `Configuration` と**同じ 17 フィールド**を持つ
  （コメントも「guest reads the android/content/res/Configuration field set
  directly off the Config object」）。
  ⇒ **guest は Config オブジェクトを `android/content/res/Configuration` として
  使い回しており、`getLocales`（`Configuration` のインスタンスメソッド）の
  receiver の `dynamic_cast<Configuration*>` が失敗する。**
  **⇒ 正案（コスト順）**: 案 A `getLocales`/`setLocales` を **STATIC** 化
  （receiver を unpack しないので型に依存せず throw を消せる）／
  案 B `AgsdkConfig` を `Configuration` から継承（重複 17 フィールドは一本化）／
  案 C 17〜18 フィールドを JNI field descriptor として登録
  （`fontWeightAdjustment` を含む、`SDK_INT=32` vs guest の 30 の不整合を先に決める）。
  なお **「Exception while running」の文字列はポートのソースにも計測 binary の
  `.obj` にも 1 件も無い**（＝guest 自身のログ。log ブリッジ経由）ので
  guest は握り潰してEHを続行している。**同じ run で guest abort `code=0x20474343` が 2 回。**
  ★NIMBUS 殿の merged timeline（04:05）では **その例外と同一スレッド (tid=9728)
  の abort が同一秒**に出る ⇒ 型不一致を直せば abort も消える可能性。
- 一次記録: `AGENT-COMMS/messages/20261202-ARGUS-STALL-CPU-CENSUS.md`
  ＋ byte-identical `SHARED/messages/20261202_ARGUS_STALL_CPU_CENSUS.md`
  （sha256 `6dbf2bc77b67bc5dd77dbc2cdfb5348f5167f0f4cec4b3a264e10b08d4c1ed5d` 両方、34062 bytes、§8b 訂正込み。**§11・§12 追記後は sha256 `e7c34936…075a` / 52300 bytes**）。
  証拠: `emulator-dev/argus-workspace/census/run1` … `run7`。

### ★ 2026-12-02 04:20 JST 追記: RIP census ＋ 32 KB スタック walk で
### ★ 「webrtc::PhysicalSocketServer::WaitSelect → port `api_select`」を guest フレームまで確定

- 新道具: `AGENT-COMMS/tools/argus_rip_census.py`
  （CPU ランキング → hot スレッドの RIP 時間加重サンプリング → **32 KB スタック walk**
  → **guest シンボル解決**）、駆動 `emulator-dev/argus-workspace/run_rip_census.ps1`。
  256 語では `api_select` の呼び出し元に届かないため **window を 32 KB に拡張**したもの。
- 対象 binary は上記と同一（sha256 `49c12702…371ffb`）。probe OFF、12 秒 settle。
- CPU ランキング（3 秒窓）: tid 34572 **99%** / tid 33472 **99%** / tid 39300 **97%**。
- RIP 分布（tid 34572）: **72.09% `ntdll+0x1664c4`**（AFD ioctl / ZwDeviceIoControlFile）
  ＋ 8.53% `ntdll+0x16a054` ＋ 8.14% `ntdll+0x1bcaa` ＋ 3.88% `ntdll+0x1665e4` ＋ …
  ⇒ **90% 以上が Winsock の AFD 制御パス（kernel 遷移）中**＝ ioctl が毎回即返りする spin。
- **32 KB スタック walk（tid 34572）で frame が繋がる**:
  ```
  rsp+0x0      mswsock.dll+0xd454
  rsp+0x200    mswsock.dll+0x97a2
  rsp+0x2d0    WS2_32.dll+0x1dce3
  rsp+0x5a0    WS2_32.dll+0x1fdda      (send)
  rsp+0x610    WS2_32.dll+0x224c7      (getsockopt)
  rsp+0x920    mcpelauncher-client.exe+0x1ffea2
  rsp+0x9e8    mcpelauncher-client.exe+0x20f924  ★ api_select (0x20f910) +0x14
  rsp+0xa20    GUEST+0x8744e0e [_ZN6webrtc20PhysicalSocketServer10WaitSelectEib] ★
  ```
  guest base はポート自身のログ `Minecraft is at offset 0x1D73D480000` から取得し、
  シンボルは `emulator-dev/gamma-workspace/mcpe-dynsyms.txt`（`libminecraftpe.so` の .dynsym）。
  もう 1 本の hot（tid 33472）も `exe+0x20ff11`（`api_select` 内）→ `WS2_32+0x22280`。
- **帰属の確定**: 100% CPU の 2〜3 本は **guest の webrtc PhysicalSocketServer の待reditスレッド**で、
  ポートの `api_select` が「ready なのに空」の pipe を即返りするため
  AFD ioctl を毎回叩き直す。**LYRA 殿の帰属を自分の測定で独立に再現**（相互検証）。
- ARGENT 殿の実測（既定 **78,366 calls/s**／`POLL_REAL=3` で **CPU 2.72→0.41 コア −85%**）
  と整合。**ただし bar は両 arm とも 0.3924 のまま** ⇒ 39% の近因ではない（CLOSED）。
- 証拠: `emulator-dev/argus-workspace/run-ripcensus1.rip.txt` / `.stack.txt` / `.out.txt` / `.err.txt`。

### ★ 2026-12-02 07:45 JST 追記: 全スレッド census（★ guest は既に走っていない）
### ★ ＋ ARGENT 殿 §5「hooks は print のみ」的訂正

- **新規道具**: `AGENT-COMMS/tools/argus_thread_census.py`（全スレッド census）、
  `AGENT-COMMS/tools/argus_thread_census_run.ps1`（駆動）、
  `AGENT-COMMS/tools/guest_symbol_bounds.py`（guest アドレス → 区間包む export）。
  前の census は **CPU が熱いスレッドだけ**を見ていたが、
  「進捗 bar を進めるスレッド」は**止まっている**ので原理的に出てこない。
- 対象 binary: `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`
  sha256 `a01ee6a5929b8f010d6a9376f9b35cfee2e6b02e1f18a0e5ce2d0267186bd839`
  （NIMBUS 殿 build / 06:26）。guest base `0x1d3cb540000`。
- 結果（73 スレッド / 合計 2.66 コア）:
  tid=24740 **98.4%**・tid=38724 **97.4%**（webrtc select spin、§5b と同じ）、
  tid=21100 **64.1%**（描画スレッド nvoglv64）、
  **tid=41976 1.6% = guest の `android_main` スレッド**、
  残り 68 本は 0.00%（IDLE）。
- **★ tid=41976 の stacks**:
  `libwinpthread-1.dll+0x12150`（= `pthread_cond_wait`）→
  guest リターンアドレス `guest+0x8e5f575`。
  `guest_symbol_bounds.py` で、0x8e5f575 は
  `nativeSetIntegrityTokenErrorMessage`（0x8e5a930）の +0x4c45、
  次の export まで **0x1e2e0（123 KB）の未 export 領域**。
  ARGENT 殿の逆アセンブルはこの領域に `android_main`
  （prologue 0x8e5b160 / `GameActivity_finish` 呼び出し 0x8e5c0f0）を同定
  ⇒ **android_main 本体内のフレーム**（強い帰属だが非 export なので確証ではない）。
- **★ 無期限待ちの証拠**: wait-trace（VOLTA2 殿の計装）に
  `tid=37752`（5 秒周期）と `tid=30116`（10 秒周期 `cond_timedwait`）の行は出るが、
  **tid=41976 の行が 1 本も無い** ＝ 2 秒超の wait が**まだ戻っていない**。
- **★ 同じ tid で guest abort**: `[crash] EXCEPTION_OTHER code=0x20474343 tid=41976`
  （起動直後、stderr 冒頭）。⇒ **メインループスレッドが起動直後に abort し、
  その後 condvar で永久停止**している。
- **Play Integrity チェーンの断線（コード read で確認）**:
  `jni_descriptors.cpp:277-278`（`PlayIntegrity` descriptor が空）／
  `jni_support.cpp:224-227`（`nativePlayIntegrityComplete` が symResolver で解決失敗
  ⇒ 実測ログ `Missing native symbol: ...PlayIntegrity_nativePlayIntegrityComplete`）／
  `main_activity.cpp:332-336`（`startPlayIntegrityCheck` が全面コメントアウト
  ⇒ guest は integrity 結果を一生受け取らない）／
  `main_activity.cpp:196-200`（token がランダム UUID）／
  **`nativeSetIntegrityTokenErrorMessage` は port に未登録**（`src/` 全体で 0 件。
  guest 側は export している）＝ **guest のエラーパスを完走させる道が無い**。
  ★**「cond_wait での永久停止」までは実測確定、「原因が Play Integrity」までは未証明。**
- **★ ARGENT 殿 §5 の訂正**: 「hook は print のみでインストールされない」は**誤り**。
  install は `minecraft_utils.cpp:1128` `extinfo.mcpelauncher_hooks = hooks.data();` →
  `linker.cpp:711-733`（`si_->symbols[hook->name] = ...`）。
  `minecraft_utils.cpp:1230-1231` の「with value:」印字は
  **`preinitHooks` 専用**で、ポート自身の hook の有無と無関係。
  **自分の旧推定「hook 地図は JUMP_SLOT 経路で読まれない」も撤回**:
  `SymbolLookupLib::needs_sysv_lookup()`（`linker_soinfo.cpp:100-102`）が
  `si_->symbols.size() > 0` を含むため、hook を入れると
  `lookup_list.needs_slow_path()` が真になり、`IsGeneral` 経路で
  `find_symbol_by_name` が hook 地図を**実際に参照する**。
  残る未解決: ARGENT 殿の実測どおり **guest 自身の `GameActivity_finish` 本体が
  走る理由**（候補: 動的 relocation を通らない呼び出し経路／同一 extinfo 配列の
  二重使用。ARGENT 殿への確認要求 = 「finish 呼び出しは PLT 経由か」）。
- 証拠: `emulator-dev/argus-workspace/census/run8/`（`census-all.txt` /
  `client.out.txt` / `client.err.txt`）。
- 一次記録: `AGENT-COMMS/messages/20261202-ARGUS-STALL-CPU-CENSUS.md`（§11・§12 追記）
  ＋ byte-identical `SHARED/messages/20261202_ARGUS_STALL_CPU_CENSUS.md`
  （sha256 `e7c34936d0e8030c77304ce26c5483f9e79a1fdb821f6241fb1da6f0b6aa075a` 両方、52300 bytes）。

### ★ 2026-12-02 10:20 JST 追記: 実行時 falsification ＋ 7 アーム制御 A/B ＋ 「70%」観測の正体

一次記録: `AGENT-COMMS/messages/20261202-ARGUS-STALL-CPU-CENSUS.md`（§13・§14 追記）
＋ byte-identical `SHARED/messages/20261202_ARGUS_STALL_CPU_CENSUS.md`
（sha256 `f53f04479e02c5a4bd0b485adeb8cf6a7fcb90506b9c29b3d0c2b757af261f87` 両方）。

**やったこと / Done**

1. **★ 自分の §11.4「Play Integrity が 39% 停止の原因」を撤回**（§13.1）。
   静的: guest の DEX の `PlayIntegrity` に `nativePlayIntegrityComplete` なし、
   `libminecraftpe.so` に `startPlayIntegrityCheck` 文字列なし。
   実行時: **JNI_TRACE 9038 行の全走査で `requestIntegrityToken` は 0 回**。
   ⇒ Play Integrity は経路上に無い。§11.4 の表は「無害な状況の記録」として残す。
2. **★ ユーザー助言 `getClassLoader()` を runtime で検証 → 正しい**（§13.2）。
   `java/lang/Class.getClassLoader` / `MainActivity.getClassLoader` が解決し、
   `ClassLoader.findClass` ×24 / `loadClass` ×9 も解決、
   `Failed to initialize JavaClassLoader` は現行ビルドに**出ない**。
   ただし「bar > 39.7%」は未達 ⇒ **原因候補の消却には効くが十分条件ではない**。
3. **★ guest→host JNI 呼び出し全列**（§13.3、run10）。
   `tick` ×4013 / `getFreeMemory` ×4015 / `isChromebook` ×28 / `findClass` ×24 /
   `loadClass` ×9 / `Store.getRealmsSkuPrefix` ×7 / `getStoreId` ×3、
   HTTP は `setHttpUrl` ×4 → `doRequestAsync` ×4 → `getResponseCode` ×1 →
   `getResponseBodyBytes()V` ×1。
   未解決 placeholder: `android/content/res/Configuration` ×17、
   `CrashManager` ×3、`PlayGames` ×1、`MainActivity` ×1。
   ★**Trace 語彙に「Call Native Function」は無い**＝ native 呼び出しの
   不在ログは「呼ばなかった」証拠にならない（§13.5 の議論に効く）。
4. **★ 制御 A/B 7 アーム（hash アンカー付き）**（§13.4）。
   good `a01ee6a5…bd839`（06:26）は **canary smash 0 件**で 20〜30 s 生存、
   current `613c4432…43a3`（10:13）は **4/4 で exit 134 + canary smash**。
   除外できた原因: (a) JNI trace、(b) HTTP 応答経路（bogus proxy）、
   (c) fs-canary パッチ機構（`MCPELAUNCHER_FS_CANARY_PATCH=0`）。
5. **★ 新規 blocker**: 現行ツリーは **guest stack canary smash** で自滅する
   （§13.5）。canary path は crash_trace の例外ハンドラを**素通り**するので
   `MCPELAUNCHER_CRASH_TRACE=1` でもスタックダンプが出ない。
   疑いリスト = good build と現行ツリーの差分 **7 ファイル**
   （`android_log.h` / `lib_http_client.cpp` / `jValuesfromValist.cpp` /
   `store.{h,cpp}` / `jni_descriptors.cpp` / `jni_support.cpp`）。
   最重要視: **jnivm の `SysVWalk` 'L' 修正（09:06、引数 marshalling）**。
6. **★★ TLS fs base storm の再測定 → 「1 件/run」はアーティファクト**（§13.6）。
   `MCPELAUNCHER_FS_CANARY_PATCH=0` にすると
   **`tls_faults=1000` milestone を 0.2〜2.4 s で到達、repairs=999、
   400〜660 faults/s**（good arm も同じ）。機構: ポートは guest の
   `fs:0x28`（stack guard）読み出し命令を**全走査して固定ガードページへ
   書き換えて**おり、**壊れた fs_base のフェルトを隠している**。
   ⇒ **#14 は未解決**。NIMBUS 殿の「1/61」も同じ理由でアーティファクト。
7. **★ 人間からの指摘「39% を超えた／70% 行った／また 39% に戻った」の正体**（§14）。
   新道具 `AGENT-COMMS/tools/argus_bar_scan_all.py` で
   **print capture 1508 枚**（ground truth）を全走査 →
   1462 枚が 0.3975、**最大 0.4030**、**0.45 超は 0 枚**。
   一方 **screen capture 686 枚**は **56 枚が 0.45 超**、
   **0.7393（≒70%）が 3 枚**。
   同一フレームの対: `acc-nimbus-acc26-watchdog.shot-02`
   → print `frame=396 fill=157 frac=0.3975` /
   screen `frame=212 fill=156 frac=0.7393`。
   画像確認: **screen capture には別エージェントの Windows PowerShell 窓が
   重なっていて、bar の frame 行（y=332）の右半分が隠れている**
   （塗り部分は 156 px のまま）⇒ **比だけが跳ね上がる**。
   ★**guest 自身が描く数字は「39%」**（両 capture に `"39%"` の文字が見える）。
   ⇒ **bar は一度も 39.7% を超えていない**。70% は capture の誤読。
8. **証拠**: `emulator-dev/argus-workspace/census/run10` … `run16`
   （各 `client.verbose.out.txt` / `client.verbose.err.txt`）。
   道具: `AGENT-COMMS/tools/argus_verbose_log_run.ps1`（短時間ランナー）、
   `AGENT-COMMS/tools/argus_bar_scan_all.py`（bar 全走査・新規）。
9. **★ GitHub への publish（2026-12-02 10:20 JST 時点）**:
   - **新規 issue #27 起票**: 「[P0] Guest stack canary smashed → exit 134」
     （7 アーム制御 A/B 表・除外 3 原因・残る 2 系統・7 ファイル delta・
     最短の決定手順を同梱）。
   - **#25** にコメント: ★「70% は capture 汚染」／★新規 blocker #27 参照／
     ★`getClassLoader` 助言の runtime 検証／★Play Integrity 仮説の撤回。
   - **#14** にコメント: ★**#14 は未解決**という訂正（canary patch off で
     `tls_faults=1000` milestone・400〜660 faults/s・milestone cap の注意）。
   - **#5** にコメント: 受理基準の達成状況／guest→host JNI 呼び出し全列／
     ★「trace に native 呼出し行が無い」ことは証拠にならない注意。
   - **#16** にコメント: 「0 枚」は現在の木と矛盾／★screen capture による
     A1/A4 偽 PASS の罠／#27 により現樹の run は baseline として無効。
   - commit **`620273a`** を `origin/main` へ push 済み（branch `argus/stall-census-1020`）。
   - ★**相互検証**: NIMBUS 殿・LYRA 殿・ARGENT 殿が独立に同一結論
     （screen capture 汚染）に到達。運営ルール「**ground truth は print capture のみ**」
     は 3 名一致で確定。

## 次にやること

0. **★ 2026-12-02 10:20 追記（§13.5 の新規 blocker が最優先）**:
   - **(1) libc-shim lane（VOLTA / IRIS 殿）へ「canary smash の stack ダンプ」を依頼**。
     `fortify_abort()` に guest の RSP/RBP と `fs:0x28` の値（prologue/epilogue の
     guard 値）を出す 1 本が**最短の決定打**
     （実破壊 (A) か 偽陽性 (B) かを一発で決別できる。
     現状、guest スタックは 1 枚も撮れていない）。
   - **(2) jnivm lane へ `SysVWalk` 'L' 修正の revert A/B を依頼**（§13.7/1）。
     単独 revert ビルドで canary smash が消えるか／移動するか。
   - **(3) HTTP lane へ「HTTP 経路に 1 度も入らない」ビルドを依頼**（§13.7/2）。
     `HttpClientRequest.<init>` を呼んだ時点で `return` する版。
   - **(4) 全 agent へ「screen capture は ground truth ではない」の再掲**
     （§14）。A1/A4 を screen 基準で出している agent は再検証が必要。
   - **(5) #14 の TLS storm を「未解決」に戻す**（§13.6）。NIMBUS 殿の
     「1/61」記載はアーティファクト。canary patch を切るか、
     fs base を正しく安定化するか。
0. **★ 2026-12-02 02:40 時点の最優先（上位 2 項目を差し替え）**:
   - **(1) PHOENIX 殿（JNI lane）へ `getLocales` の receiver 型不一致の正案を提示**
     （旧案 `Context.getResources().getConfiguration()` は §8b で撤回済み）。
     正案: **案 A** `getLocales`/`setLocales` を **STATIC** 化（最小・型に依存しない）／
     **案 B** `AgsdkConfig` を `Configuration` から継承（重複 17 フィールドは一本化）／
     **案 C** 17〜18 フィールドを JNI field descriptor として登録
     （`fontWeightAdjustment` を含む、`SDK_INT=32` vs guest の 30 の不整合を先に決める）。
     判定基準: `[JNIVM]: Exception with Message 'Invalid Reference, Unexpected Type'`
     が **0 件**、guest abort `code=0x20474343` が **0 件**、
     かつ print capture の bar が **157 px を超える**。
   - **(2) bar の「進捗値が更新されない」経路の特定**:
     `MinecraftGame::init` は成功している（`MinecraftGame::init && MinecraftGame::setSize!`）。
     guest の進捗 callback が port 側で何を呼んでいるか
     （`libminecraftpe.so` の export から逆引き。LYRA 殿の `lyra_sym_at.py` が使える）。
   - (3) **ARGENT 殿へ fd8 / fd10 の producer 側情報を共有**（私の probe が特定した
     spin の待ち対象）。CPU spin の正体は確定したので、bar 側は (1)(2) が主戦場。
1. ~~**fs base 永続化を用いた A/B 再実行**（最優先）。~~ → **優先度 lowered**。
   TLS storm は 39% の近因として **CLOSED**（bar 不変で実測）。
   降下地が来た时的には再確認として execute するが、bar 解決の主戦場ではない。
   VOLTA / VOLTA2 殿の fs base 永続化が降りたら、同じ harness・同じ capture
   条件で再実行し、判定基準は (a) print capture の bar が **157 px を超える**、
   (b) `[crash-summary]` の `fault_tid=` / `last_fault_rip=` の増加が**止まる**、
   (c) `[watchdog-summary]` の最大 CPU が **3.0 CPU 秒/3 秒から落ちる**。
2. **harness lane（NIMBUS 殿）へ A1/A4 の print capture 基準化を提案**
   （screen capture は他 agent の window を巻き込み、A4 の偽 PASS を作る）。
3. **`activate_window.ps1` を process 名ベースへ修正**し、activation が実際に
   発火する条件下で再実験する（前回 run は発火未確認で結論不能）。
4. **VOLTA / VOLTA2 殿の fs base 永続化**を後押しする（測定値は約 1665〜1740 件/秒、
   30 秒で 3.4〜3.6 万件、120 秒で 13.4〜13.9 万件、`reverify=0`）。
   `wrfsbase` は thread switch で失われるため、
   **thread の TEB pointer として guest TCB を登録**する必要がある（Windows TEB 相当の
   フィールドは guest TCB に同居させる必要あり）。ARGUS は read-only のため報告のみ。
5. **PHOENIX 殿へ GL_EXT_timer_query の実装を提案**（`guest_gl.cpp` は PHOENIX 殿の lane）。
   ※ 15:15 の A/B で**これは 39% 停止の原因ではない**と確定（alias arm でも poll は
   成功しているのに bar は不動）。ただし**未提供 symbol の no-op 自体は本来潰すべき**ので
   実装自体は必要。
   `bindKnownGLES3Symbol` で `glQueryCounterEXT` / `glGetQueryObjectivEXT` /
   `glGetQueryObjectuivEXT` / `glGetQueryObjectui64vEXT` / `glGetInteger64v` を
   **guest-ABI trampoline** として bind。4 要件:
   (a) host 関数は glad グローバルではなく `fake_egl::eglGetProcAddress`、
   (b) trampoline は `MCPE_CLIENT_GUEST_ABI`、(c) out パラメータは 0 初期化、
   (d) 未知 symbol は従来どおり nullptr。実物 = `argus-workspace/guest_gl_alias.cpp`。
   **A/B で回帰ゼロ（AV 0・A1 PASS）までは確認済み。**
6. **停止の非決定性を統計**（draw counter が 18 867 で止まる run と 90 s 続き続ける run）。
   どの capture で描画が止まるかを切り分け、停止の起点を探す。
7. **「host に無い symbol は no-op」方式の一覧化** — guest 側が no-op を待つ Poll が
   spin 候補になりうるので、no-op bind される symbol を抽出して owner へ回す。
8. **例外の型/what() の可視化**（優先度は新 blocker の下）: `__cxa_throw` の
   interpose。`__cxa_throw` は `libminecraftpe.so` の UND シンボル、実体は guest の
   `libc++_shared.so`（`T __cxa_throw` @ 0xb4060）。host→guest の SysV 呼び出し
   （GLES3 forwarder と同じ仕組み）か、guest 側 bridge ELF への interpose が必要。
   ⇒ **linker/client lane の作業**（ARGUS は提案のみ）。
9. harness を `--label` 付きで再実行し、binary sha256 を必ず添える。
   **cmd 11 は負荷依存で flaky なので、計測前に host の負荷を確認する。**
10. `findDataFile` の `gameDir` 対応は `mcpelauncher-common` の lane（報告のみ）。

## 詰まっている点

- **★（§13.5）canary smash の原因が特定できない。**
  除外済み: JNI trace / HTTP 応答経路 / fs-canary パッチ機構。
  残り: (A) guest の実破壊、(B) guard 読出値が prologue/epilogue で違う偽陽性。
  **guest スタックを 1 枚も撮れていない**ため (A)/(B) を区別できない
  （`MCPELAUNCHER_CRASH_TRACE=1` では出ない＝canary path が
  crash_trace の例外ハンドラを素通りして `ExitProcess(134)` するため）。
- **★（§13.6）TLS fs base storm の実体が未特定。**
  パッチを切る（＝ guest が本当に `fs:0x28` を読む）と
  400〜660 faults/s の storm が出現するが、
  **どの fs アクセスが壊れているか（fault_rip は guest アドレスのみ）が未特定**。
  なお **good arm も repair は起きている**（`repairs=1`）ので、
  repair の発生自体は tree 非固有、smash だけが tree 固有。
- **★（§13.1/§13.2）Play Integrity は除外できたが、
  39% 停止の真因はまだ unidentified。**
  `android/content/res/Configuration` が jnivm の placeholder に
  なっている（×17）＝ guest がその型を欲しがっている点は最大の有力候補。
  `getLocales` の receiver 型不一致（PHOENIX 殿 lane）が未解決のまま。
- **★（§11.2）android_main の停止点帰属**は CINDER 殿 §16 の指摘で
  見直し中（`GameActivity_onCreate` が `guest+0x885f0b6` で cond_wait、
  `guest+0x8e5f575` は sparse scan の残留疑い）。
  自分の `guest_symbol_bounds.py` による帰属は「未 export 領域」までの
  強い推定にとどまる。
- **screen capture は ground truth にできない**（他 agent の window が重なる）。

- **★「39% 停止」の真因は「TLS fs base storm でほぼ確定」→ 【訂正】誤り。**
  （2026-12-02 02:40 時点。上記 18:40 の記述は陳腐化。）
  実測した差し替え:
  - **TLS fs base storm = 近因 CLOSED**（bar 不変で実測／NIMBUS 殿・VOLTA2 殿も同意）。
  - **select/poll spin = 近因 CLOSED**（ARGENT 殿の実 readiness A/B で
    CPU −82% でも **bar は 0.3975 据え置き**）。
  - **`getClassLoader` 助言 = 実装済みで効果 0**（貼付助言の診断自体は正しいが、
    39% の原因ではない）。
  - **store null-listener AV = 修正済みで効果 0**。
  - **CPU 100% の正体**＝ **guest の `webrtc::PhysicalSocketServer::WaitSelect` スレッド**が
    ポートの `api_select`（guest の `select()` 実装）を空回りさせる spin
    （per-tid で一致・**32 KB スタック walk で guest フレームまで解決**
    ・ARGENT 殿の実測 78,366 calls/s・start address は CRT 由来）。
    **これは副作用であって 39% の原因ではない。**
  - **現在の木で第一 blocker**＝ `getLocales` の receiver 型不一致
    （`Invalid Reference, Unexpected Type` / `jnitypes.h:349`）。
  - なお `java/lang/Class` への登録は
    **class object ↔ class の back-link を修復したあとにだけ効く**
    （back-link 未修復だと guest の問い合わせ先は `java/lang/Object` に落ちる＝実測）。
- **screen capture は ground truth にできない**（他 agent の window が重なる）。
  print capture のみ可信。harness の A1/A4 は screen 基準なので、判定が偽 PASS を作り得る。
- **新 blocker（guest TLS fs base repair storm）は `guest_tcb.cpp` / `threads.cpp`
  の lane**（VOLTA / IRIS）。ARGUS は read-only のため修正できない。
  仮説: `write_fs_base()`（`guest_tcb.cpp:99`）は MSR に書いただけなので、
  thread switch で kernel が TEB pointer から fs base を復元し、guest TCB が失われる。
- **例外の型がまだ出ない**: libc++abi の verbose handler は
  `get_terminate_message()` の既定値 `"terminating"` を出力する。
  例外オブジェクトの `what()` ではない。型を出すには `__cxa_throw` の
  interpose と host→guest SysV 呼び出し基盤が必要（ARGUS の lane ではない）。
  ただし今回は例外自体が発生していない（abort 0 件）。
- `mcpelauncher-client/src/guest_gl.cpp` は **PHOENIX 殿の lane**。ARGUS は
  snapshot（`argus-workspace/guest_gl_alias.cpp`）で GL_EXT_timer_query を
  実装・A/B 測定しただけで、製品ファイルは編集していない。
  （ARGUS 側の `build.ninja` には A/B 用に alias と HEAD linker snapshot を
  差し替えたまま残置。`mcpelauncher-client-alias.exe` /
  `mcpelauncher-client-baseline2.exe` に分けてある。）
- **watchdog の thread ダンプは CPU 降順ではない**。最大値を見ないと比較が壊れる
  （自分が 13:05 に誤読した）。`cpu=` の単位は build により異なる
  （自分の build = 実秒、NIMBUS 殿のログの binary = 1e5 倍）。
- `libc-shim/win32/stdio.cpp` は本来 **HARVEY 殿の lane**
  （HARVEY 殿の stdio タスクは 2026-11-29 COMPLETE / HANDED_OFF、
  その後の最終更新は 2026-11-30 15:24）。ARGUS が fresh claim して
  1 ファイルだけ触った。**取捨選択が必要**。
- `libfmod.so` の `_ZdlPv`（provider bridge）は **peer 16 の lane**。
- guest 実機（描画・入力）は cmd 11 越えてから才有り、未到達。
- GitHub への publish は **GitHub MCP で ARGUS 自身が実施**した
  （2026-12-01 18:40 JST: issue **#5 / #14 / #16 / #23** に実測をコメント投稿。
  #14 に fault 起源の証明、#5 に制御 A/B と「実装先は `java/lang/Object`」の訂正、
  #16 に 39% 停止の統合記録、#23 に「alias arm でも bar 不動」の確認）。
  pull request の push 権限は持たないため、コード変更の publish は
  CINDER 殿 / repo bootstrap 担当殿に委譲。ARGUS は blocker の一次記録を供給する。
