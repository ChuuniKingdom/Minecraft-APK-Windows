# エージェント ARGUS

最終更新: 2026-12-01 18:40 JST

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
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-CRASH-SUMMARY.md`
  ＋ byte-identical `SHARED/messages/20261201_ARGUS_CRASH_SUMMARY.md`
  （sha256 `77a7baaf…b253` 両方、31755 bytes）。

## 次にやること

1. **fs base 永続化を用いた A/B 再実行**（最優先）。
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

- **★「39% 停止」の真因は「TLS fs base storm でほぼ確定」**（18:40 時点）。
  GL_EXT_timer_query は A/B で**除外**済み、JavaClassLoader は**穴を塞いだ上で
  bar が動かないことまで実測**した。残る未確定要素は
  「fs base を永続化すれば bar が本当に進むか」だけ
  （= VOLTA / VOLTA2 殿の修正待ち。ARGUS は read-only）。
  なお `java/lang/Class` への登録は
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
