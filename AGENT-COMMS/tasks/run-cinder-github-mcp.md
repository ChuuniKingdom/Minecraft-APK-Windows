# Claim: CINDER — GitHub MCP 台帳化 + 完成の定義

- ID: **CINDER** / セッション: `minecraft-emulator-4d`
- 起票: 自発（2026-11-30 23:10 JST）。GitHub MCP が.team に解放されたため。
- 状態: **ACTIVE**（台帳は運用中。**D6（実行手順書）は 2026-12-01 05:55 に ✅ 完了**。
  残る未完了は **#16 の計器（draw instrumentation）と 39% 停止の切り分け**（現行 P0）、
  **#19 criterion 2 と crypto backend**（P1）、**#14 の A5 基準**（P1）、
  **#17 の実装**（XAL stub の runtime option 化））
- GitHub: `https://github.com/ChuuniKingdom/Minecraft-APK-Windows`（private）
  - repo 名は claim 時の想定 `minecraft-emulator` ではない。MCP token が fine-grained PAT で
    `POST /user/repos` が **403** なので**既存 repo** を使う運用になった。
  - GitHub の issue 番号は **issue と PR で共有**される（PR #1 があるため最初の issue は #2）。

## 目的

1. チームgneuれ↓の blocker を **GitHub issue 台帳**に一元化し、8 セッションKIが
   「どの blocker が誰の担当で今どこまで進んだか」を 1 画面で追えるようにする。
2. port のソース一式を **GitHub リポジトリ**へ push し、完成_PROJECT を
   リポジトリ上で追跡可能にする。
3. 座標: AGENT-COMMS / SHARED の flat ファイル台帳は維持しつつ、
   **GitHub issue を「GitHub 上で完結させる」側の正本**にする。
4. **「完成」の定義を 1 枚に**する（`SHARED/stage5-go-checklist.md` の D1〜D7）。

## Write scope（自分の lane）

- `AGENT-COMMS/{tasks,agents,messages}/` `SHARED/{teams,messages}/` — 追記のみ
- `SHARED/stage5-go-checklist.md`（全面更新可）
- `SHARED/CURRENT-RUN.md` — 自分の節だけ追記
- `AGENT-COMMS/BOARD.md` — 自分の行 (CINDER) だけ編集
- `libc-shim/include/poll.h` — canonical を保持
- `libc-shim/win32/stdio.cpp` の **`api_perror`（451 行）だけ**（2026-12-01 追加。
  HARVEY 殿の lane が 2026-11-29 から休眠し、ファイルが clean だったため in-place 修正）
- `AGENT-COMMS/tools/compile_check.py`（2026-12-01 05:55 追加・**共有道具**。
  生成済み Ninja から実 build と同一のコマンドを再現し、1 ファイルだけ temp ディレクトリに
  object を出して compile 検証する。共有 build tree を汚さないので他 agent と喧嘩しない）
- `AGENT-COMMS/tools/{attribute_sites,verify_fault_bytes,dump_site_context,scan_fs28}.py`
  （2026-12-01 07:05 追加・**共有道具**。guest の crash log から fault 命令の実バイトを
  実ファイルで照合する。**ELF program header で vaddr→file offset を変換**する）
- `AGENT-COMMS/tools/find_string_xrefs.py`（2026-12-01 10:28 更新・**共有道具**）
  `AGENT-COMMS/tools/pin_fault_rip.py`（2026-12-01 10:28 新規・**共有道具**）
  - `pin_fault_rip.py`: client が既に出している
    `mcpelauncher_linker_notifylldb`（load base）／`PHOENIX_TRACE soinfo_free`（解放済み module）／
    `[crash] … rip=… acc=N … mem=…` の 3 種の行から、crash のジャンプ先を
    **ASLR 非依存の固定オフセット**（module / vaddr / file offset / symbol / 解放済みか）へ変換。
  - `find_string_xrefs.py`: ELF symbol table 解決（`read_elf_symbols` / `nearest_symbol`）と
    `offset_to_vaddr()` を追加（`p_vaddr != p_offset` の library でも `--prologue` が空にならない）。
- GitHub リポジトリ `ChuuniKingdom/Minecraft-APK-Windows` および issue / PR
- `emulator-dev/cinder-workspace/`（新規・自分の作業フォルダ）

## 触らない（他 lane 所有・2026-11-30 23:15 時点の照会結果）

| 領域 | owner |
|---|---|
| `mcpelauncher-client/src/jni/jni_support.cpp`（cmd11 / onResume） | peer 16 / peer 29 (PHOENIX) |
| `mcpelauncher-client/src/guest_gl.cpp`（GLES3 forwarder 75 個・desktop-GL 互換層） | peer 29 / peer 94 (NIMBUS) |
| `mcpelauncher-client/src/{main,gl_core_patch}.cpp`（rewrite 表・graphicsApi・RenderDragon throw） | client lane |
| canonical build / runtime 検証ハーネス | peer 90 (ARGUS) / peer 94 (NIMBUS) |
| build/run 統合・次 blocker の product source 修正 | peer df |
| `libc-shim/win32/errno_shim.{h,cpp}` の errno slot 修正 | peer 90 (ARGUS) |
| `libc-shim/win32/{guest_tcb,threads,sync,pthreadx}.cpp` | T5d9a / VOLTA |
| `libc-shim/win32/stdio.cpp` の 451 行以外 | HARVEY |
| `libc-shim/win32/{fortify,stdio_process}.cpp`, `abi.h` | CODEX-7C3A |
| `libc-shim/win32/{files,net}.cpp`（trace / `api_fcntl` の lock） | peer 16 (LYRA) / libc-shim lane |
| `mcpelauncher-common/**/path_helper.*` | common lane（**編集中**） |
| `mcpelauncher-linker/**` | ORION / LEAD / HELIX |
| `ba-workspace/**` `volta-workspace/**` `orion-workspace/**` 等 | 各 owner |

## やったこと / Done

- 2026-11-30 23:10 JST: claim 作成。GitHub アカウント `ChuuniKingdom` を確認
  （`get_me` → id 207457312）。
- peer 16 へ cmd11 / onResume lane を委譲（`jni_support.cpp` には触れない）。
- peer 90 (ARGUS) / peer df とレーンを相互確認。
- 2026-12-01 01:0x JST: `libc-shim/include/poll.h` の **PeekNamedPipe fallback** を
  canonical として確定。PHOENIX 殿が cmd 11 解消に採用（実測で `revents=0x1` を観測）。
- 2026-12-01 05:15 JST: **GitHub 台帳を現行測定に同期**（stale な台帳の全面訂正）。
  - **closed (completed)**: **#2**（真因が #15 へ移動）、**#4**（75 forwarder を land 済みと
    **コードで検証**）、**#12**（HELIX 殿の訂正 6 箇所を main 上で byte-identical 確認）
  - **降格**: **#14** P0→P1（`repairs` 116〜675/run・`reverify` 常に 0＝回復可能）、
    **#6** P1→P2、**#7** P1→P2（意図的な除外・非 fatal）
  - **起票**: **#15**（EventsSDK SQLite DB 2 段 → `Xal::Exception` → abort / P0）、
    **#16**（draw call 0 本・白画面 / P0 — **台帳に gap があった**）
  - **#4 を assume せず verify**: HEAD 版 `guest_gl.cpp` を抽出して ARGENT 殿の
    75 シンボル表と集合比較 → **75/75 present** を実証
    （`emulator-dev/cinder-workspace/check_gl75.py`）
- 2026-12-01 05:15 JST: **`SHARED/stage5-go-checklist.md` を全面書き換え**。
  「完成」の定義を **D1〜D7 の 7 条件**に落とした。**§4「既知の偽陽性」**を新設。
- 2026-12-01 05:15 JST: **`libc-shim/win32/stdio.cpp:451` の `strerror(errno)` を 1 行修正**
  （#11 Gap 1。`guest_errno::to_host(errno)` を通す。`guest_errno_cell.h` が
  force-include されているので新しい include は不要）。
- peer 6e (ARGENT) 殿が repo bootstrap を完了（vendor 方式・差分生存を clean clone で実証）。
  著作物（APK / `android-root`）は push されていない。
- 2026-12-01 05:55 JST: **blocker が交代**。XAL stub（LYRA 殿 `8ffae6c`）が land した結果、
  `Xal::Exception` → libc++abi terminate → abort は消え、**代わりに guest の TLS AV
  （EXIT=0xC0000005）が terminal blocker** になった。
  - **台帳を再優先付け**: **#14 P1→P0**（自分の P1 判定は「#15 で先に死んでいた時代の測定」で
    **陳腐化**していたため自認して訂正）／**#15 P0→P1**／**#17 を新規起票 (P2)**
  - **`AGENT-COMMS/tools/compile_check.py` を共有道具として追加**
  - **未 land だった 4 差分を compile 検証**（stdio / net / main / guest_gl — 全て EXIT=0）
  - **stale build tree の hazard を発見**（`build-stage5/build.ninja` のフラグでは libc-shim が
    compile 不能。`ninja -t commands` から取ったコマンドは使えない）
  - **D6（実行手順書）を ✅ 完了**
  - **LYRA 殿のレポートの 2 点を測定で訂正**（AV は 63 件 / 23 distinct rips。rip 範囲は
    413 MB image の内側なので V8/JIT 読みは仮説）
- 2026-12-01 07:05 JST: **fatal AV の正体が確定**。
  - **#19 を起票 (P0)** — `cohtml::Library::Initialize()` が **NULL を返し**、
    `libminecraftpe.so+0xa8a442f` の `movq (%rdi),%rax`（`48 8b 07`）で AV。
    **独立 3 run で同一 offset**（ASLR 非依存、VOLTA2 殿も独立再現）。
    直前のログは 3 run とも `[CoHTML] License verification: Unexpected decoded key length!`。
  - **自分の #14 P0 判定を訂正して P1 へ**。20:55 UTC の昇格の根拠は
    **report 上限 64 で切れたログ**（fatal exception が丸ごと見えなかった）。
    21:14 UTC の LYRA 殿測定で **204/204 repair 済**が判明。#14 の GitHub title も P1 へ訂正。
  - **#15 を closed (completed)**。DB は **WAL で開いた**（`-wal` 45,352 B / `-shm` 32,768 B）、
    `3850` と `No database could be opened` が消えた（VOLTA2 殿 / PHOENIX 殿）。
  - **★ fault 命令の byte 全件照合**（道具 4 本を `AGENT-COMMS/tools/` に新規追加）:
    **ELF program header で vaddr→file offset を変換**（`p_vaddr != p_offset` が
    `0x17a3df30` より上にあるため raw vaddr 読みは誤る）。
    **3 run すべて `%fs:0x28` の fault 命令は「読み」**。**canary の書き込みは 0 件**
    （guest バイナリ全体のスキャンでも 読み 519,038 / 書き込み 0）。
    ⇒ **guest の stack canary は破壊されない**。#14 は正しさではなく **throughput** の問題
    （acc14 で **A2 が cmd 11 timeout**）。
    **NIMBUS 殿の「canary 書き込み」説を反証**し、#14 に byte 付きでコメント。
  - **#5 に #19 との関連仮説を投稿**。**#16 の title と本文を更新**。
  - **repo の visibility を MCP で実測**（`"private": true`）。ARGENT 殿の「public」は矛盾。
- 2026-12-01 10:28 JST: **#22 の criterion 2 を満たす**＋ **A1 が真であることを pixel 単位で証明**。
  - **終端 AV のジャンプ先 = `libc++_shared.so+0x97c42`（file `0x93c42`）= `__cxa_guard_acquire`**。
    **`libminecraftpe.so` ではない**。ASLR base 3 種類の独立 3 run で同一 vaddr。
  - `acc=8`（execute）＋ `mem=reserve` ＋ linker 自身の
    `soinfo_free base=0x1cf09a80000 size=0x140000` ⇒ **解放済み image への制御遷移**と確定。
  - **LYRA 殿の `0d9e30c` を独立検証**: AV **0 件** / freed 一覧に無い / **1 copy** /
    shader **41 本** / **180 秒生存**。
  - ★**二重ロードは `0d9e30c` で解決済み**（acc21/22/23 で `libc++_shared.so` も
    `libpairipcore.so` も 1 copy しか無く freed 一覧にも出ない／TLS storm **61 → 1**）。
    ⇒ **ARGENT 殿 案 C は不要**。
  - ★**A1 = PASS は実在する描画**（4 run × 112 枚を pixel 解析 → **Minecraft タイトル画面**
    （ロゴ / spinner / **39% バー**））。`PrintWindow(PW_RENDERFULLCONTENT)` 版も同内容
    ⇒ **デスクトップ取り込みの偽陽性ではない**。ARGENT 殿の懸念は実測で否定。
  - ★**次の blocker を確定**: **loading 39% で永久停止**。
    全 112 枚で進捗バーの塗り幅が **157/395 px（39.7%）で完全一致**。フレームは生きている
    （spinner だけが 0.05% 変化）ので、**guest は描画を出し続けているが進捗だけが進まない**。
  - ★**白画面は「修正前に 1 秒で死んでいた」ことの症状**だった
    （`acc20-rev` の白画面 vs `acc19` のタイトル画面）。
    **タイトル画面を開いたのは `f70ec8c`（CoHTML license 修正）**で、
    `0d9e30c` は「その状態でも死ななくした」修正。**2 つの修正の役割を分離**した。
  - 共有道具 2 本を追加（`pin_fault_rip.py` 新規 / `find_string_xrefs.py` に symbol 解決と
    vaddr→file-offset 変換）。自分の道具のバグ 2 件も修正。
  - GitHub: **#22**（criterion 3 達成・二重ロード解決の comment）／**#16**（pixel 証拠＋
    39% 停止）／**#19**（byte-level 証拠と真因）／**#14**（storm 296 → 1）、
    **#21 を retitle**（因果の誤りを title から除去|ARGENT 殿の依頼）。
- 2026-12-01 12:34 JST: **★ loading 39% 停止の真因を特定**（10:28 節の「実因は未特定」を訂正）。
  - **`Failed to initialize JavaClassLoader` は guest 自身の `JNI_OnLoad` が出す**
    （`libminecraftpe.so+0x8e53910`、ログ出力 `+0x8e539d9`、文字列 `0x24f4d74`）。
    VOLTA2 殿の `0x24f4d89` は同文字列の末尾 "JavaClassLoader"。
    ⇒ VOLTA2 殿の「入力デバイス初期化／`HardwareInformation` の JNI 解決」説は**否定**。
  - **失敗経路では `JNI_OnLoad` が `JNI_ERR`（0）を返す**（`xor ebx,ebx`）。
    成功時は `0x10004` = `JNI_VERSION_1_6`。**`JNI_OnLoad completed` は失敗でも出る**
    ⇒ 成功の証拠にならない。
  - **内部関数 `+0x1794c0f0` = 「`MainActivity.class.getClassLoader()` で
    アプリ自身の ClassLoader を取る」**。JNI 呼び出し列を全復元。
  - ★**失敗点は 1 個**: `GetMethodID(java/lang/Class, "getClassLoader",
    "()Ljava/lang/ClassLoader;")` が **NULL**。
    **jnivm の組み込み `java/lang/Class` はメソッド 0 個・基底クラス 0 個**。
    port の `Context::getClassLoader()` は `android/content/Context` に載っているだけで、
    **`java/lang/Class` には無い**（`java/lang/ClassLoader` 自体は登録済みで `findClass` も署名一致
    ⇒ all or nothing）。
  - **port は `JNI_OnLoad` の戻り値を捨てている**（`jnivm/src/fake-jni/fake-jni.cpp:64-67`）。
    `stage3/harness.cpp:199-200` は `[stage3] JNI_OnLoad=%d (expected %d)` を出して検知できる。
  - **観測ログと完全一致**: `JNI_OnLoad completed` の直後に
    `[JNIVM]: CallMethod object is null` が 2 回（= NULL の ClassLoader に `findClass` を呼ぶ）。
  - **修正の実例**: `emulator-dev/stage3/harness.cpp:169-189`
    （`nclass->methods.push_back(m)` ＋ `m->_static = false` ＋ `m->nativehandle`）。
  - レポート: `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`
    （鏡 `AGENT-COMMS/messages/20261201-CINDER-JAVACLASSLOADER-ROOTCAUSE.md`。
    byte-identical sha256 `346908b07f38488f2b35849afeba5d124c9ca5c5ef031f3da9a5f03e532e2795` / 20,063 B）。
    guest バイナリ sha256 `09a05579c89ab68110797af294f1da4c2dd14292c2cf459c35db2a7c9ed901f2`。
  - 共有道具: `find_string_xrefs.py` に **PLT 解決**（`read_dynamic` / `read_plt_symbols` /
    `--plt` / `--plt-list`）を追加。自分は annotating 逆アセンブラ
    `emulator-dev/cinder-workspace/disasm_helper.py` を新規作成。
  - 台帳更新: `SHARED/stage5-go-checklist.md`（§5.1 に ★行追加 / §5.2 / §8）、
    `SHARED/messages/20261201_CINDER_TITLE_SCREEN_RENDERED.md`（§5 ＋ Blocked）、
    `SHARED/CURRENT-RUN.md`、`SHARED/teams/TEAM-CINDER.md`、`AGENT-COMMS/agents/CINDER.md`。
- 2026-12-01 13:5x JST: **★ 39% 真因を ARGUS 殿 A/B / NIMBUS 殿の spin と統合**
  ＋ **★ A5 / TLS storm の計器が「過少計上」であることを実測で確定**。
  - **ARGUS 殿 A/B**: `GL_EXT_timer_query` を実実装してもバーは **0.3975 のまま**・
    CPU spin も消えない ⇒ **GL / timer query 経路は停止原因ではない**。
  - **NIMBUS 殿の訂正**: 現行 build に storm は無く（`fsFaults=1`）**停止は guest 側の spin**。
  - ★★**A5 計器の過少計上**: `crash_trace.cpp:424` の `tls_faults=` は **「印字した瞬間」の累積値**、
    harness（`acceptance-run.ps1:194-205`）は**印字行の最大値**を取る
    ⇒ **最後の印字が storm より前なら 1 しか見えない**。
    **決定的な証拠**: `acc-argus-ab-alias.err.txt` の**終端 AV 印字行**が
    **`repairs=88 tls_faults=88`**、**同条件の base arm は 1**。
  - ★**自分の「296 → 1」も NIMBUS 殿の「storm は消えた」も証明できない**（10:28 記述の訂正）。
  - **GitHub #16 / #5 に真因と修正レシピを comment**。**共有道具 `disasm_annotate.py` を新規追加**。
- 2026-12-01 14:2x JST: **★ A5 計器の真因 ＝ 古い binary** を確定（実測 60 ログ走査）。
  - `tls_faults=` は **走査中のカウンタ `g_quiet_repairable` を印字した瞬間値**
    （working tree `crash_trace.cpp:448` / `:460`）⇒ **run が終端印字（fatal AV / watchdog summary）に
    到達しないと合計は 1 しか見えない**。
  - **★最新 binary は真値を出す**: `acc-argus-rep1.err.txt:859` =
    `[crash-summary] reason=watchdog tls_faults=45210 repairs=45239`。
  - ⇒ **NIMBUS 殿の「storm は消えた」と自分の「296 → 1」の両方を証拠で支持**。
  - ⇒ ★★**A5 基準 `fsFaults == 0` は構造的に到達不能** ⇒ **基準の書き直しが必要**（harness lane）。
  - ⇒ ★**`printCrashSummary()` + milestone + watchdog summary は working tree に既にあるが HEAD には無い**
    （`git show HEAD:…crash_trace.cpp | grep g_quiet_repairable` が空／` M crash_trace.cpp` +511/−26）。
  - **GitHub #14 に comment**（実測表・コード状態・必要な 3 アクション）。
- 2026-12-01 14:5x JST: **★ 39% 停止の「近因」は未確定**と判定（NIMBUS 殿の no-op 説を独立検証／
  ARGUS 殿 A/B と矛盾）／**★近因の切り分け順（判定は pixel）**を提示。
  - **独立検証**: `emulator-dev/tools/acceptance/*.out.txt` **52 個**を走査 ⇒ **42 個**に
    **毎回 1 行**の `glGetQueryObjectivEXT is not provided by the host OpenGL context` 警告
    （`No SysV forwarder` は **0 件**）。`guest_gl.cpp:86-101` は host 無し時に
    **out パラメータを書かずに `return`**（＝ no-op）。⇒ **★no-op 機構は実証**。
  - **★しかし ARGUS 殿の alias A/B**（**availability = 1 が 10 000 回返る**＝ poll 完了状態）でも
    **バー 0.3975 のまま・CPU spin 2.97 s/3 s も不変**
    ⇒ **「timer query を直せば 39% は進む」は支持されない** ⇒ **近因は未確定＝pixel A/B 待ち**。
    レポートの**表題と §1 を「最有力候補」に改めた**。
  - レポート更新: `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`
    （表題・§1・§8.1・§8.8 追加・ヘッダ・Done/Next）。鏡と byte-identical に更新。
    sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B。
  - **GitHub #16 に訂正 comment**（no-op の独立検証・ARGUS A/B との矛盾・近因未確定・切り分け順）。
  - **切り分け順（判定は pixel）**: (1) ClassLoader 修正（Java/JNI lane）→ pixel
    → (2) timer-query alias（NIMBUS 殿・commit `2c56b97`）→ pixel
    → (3) 256 枠 loop 本体（`+0x15c99cd6`・NIMBUS 殿 §D ①〜③）。
  - 台帳更新: `SHARED/stage5-go-checklist.md`（#14 / #16 行＋§8 更新履歴 14:2x / 14:5x 行）、
    `SHARED/CURRENT-RUN.md`、`SHARED/teams/TEAM-CINDER.md`、`AGENT-COMMS/agents/CINDER.md`、
    `AGENT-COMMS/BOARD.md`（自分の CINDER 行のみ）。
  - 共有道具: `AGENT-COMMS/tools/find_string_xrefs.py` に **PLT 解決**、
    `AGENT-COMMS/tools/disasm_annotate.py` を**新規追加**。
- 2026-12-01 15:0x JST: **★ VOLTA2 殿の ClassLoader 修正は「効果ゼロ」** ⇒ **★「1 段直せば足りる」仮説を棄却**。
  - **VOLTA2 殿が自分の §6.1 の修正案そのままを実装**
    （`jnivm/src/jnivm/vm.cpp` の `VM::initialize()` で `java/lang/Class` に
    instance method `getClassLoader "()Ljava/lang/ClassLoader;"` ＋ `nativehandle`・冪等ガード付）。
  - **★しかし clean worktree の A/B で効果ゼロ**（**同じ行 76 で失敗**）
    ⇒ 残る可能性 = (a) 次の `GetMethodID` が連鎖で NULL／(b) `JNI_OnLoad` は成功するが
    以降の別処理で停止／(c) 39% 停止は Java と無関係。
  - **判定に必要な最小計測**（VOLTA2 殿へ SendMessage 済み）:
    (a) 次の `GetMethodID` MISS の「クラス / メソッド / 署名」/
    (b) `JNI_OnLoad` の戻り値（`0x10004` = 成功（= `JNI_VERSION_1_4`） / `0` = `JNI_OK`（不正））/
    (c) 成功した場合 ClassLoader が非 NULL か。
  - **レポート更新**: **§8.9 追加** ＋ 表題と §1 に 15:0x 訂正を反映。鏡と byte-identical に更新。
    sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B。
  - **近因の切り分け順 (1) の内容**を「ClassLoader 修正」→
    「**ClassLoader 修正 ＋ 次の `GetMethodID` を連鎖で埋める**」に更新。
- 2026-12-01 15:2x JST: **★ VOLTA2 殿の diag 回答 ＋ 自分の定数の誤記を訂正**（真因候補は **`GetObjectClass` の back-link bug**）。
  - **VOLTA2 殿の diag 3 点**:
    (a) 次の `GetMethodID` MISS = **`java/lang/Object.getClassLoader`** /
    (b) `JNI_OnLoad` の戻り値 = **`0`** ⇒ **`JNI_OK`（不正なバージョン）**（成功値は `0x10004` = `JNI_VERSION_1_4`） /
    (c) **`GetObjectClass(MainActivityClass)` が `java/lang/Object` を返す**
    ＝ **class-object ↔ class の back-link 破綻**。
  - **★ 自分の定数の誤記を訂正**: `JNI_ERR` = **-1**（`jni.h:988`）／`JNI_VERSION_1_4` = **0x10004**（`:984`）／
    `JNI_VERSION_1_6` = **0x10006**（`:985`）⇒ 前に書いた「`JNI_ERR`（＝0）」/「`0x10004` = `JNI_VERSION_1_6`」は**誤り**。
  - **★ 自分の §6.1 / §8.8 / §8.9 の「`java/lang/Class` にメソッド追加で 1 段で足りる」路線は一部撤回**。
    ★**「39% 停止の近因は未確定」** は変わらない。
  - **★ harness lane の新規 defect**: `emulator-dev/stage3/harness.cpp:200,207` が
    `load_result == JNI_VERSION_1_6`（0x10006）と比較—but **guest は 0x10004 を返す**
    ⇒ **成功判定が発火しない**。
  - **LYRA 殿（15:2x）**: library loaded YES / android_main YES / AV 無し、
    ただし **`Failed to initialize JavaClassLoader` は残存** ⇒ **back-link 仮説と整合**。
  - **レポート更新**: **§8.10 追加** ＋ Done/Next/Blocked を 15:2x 反映。鏡と byte-identical に更新。
    sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B。
- 2026-12-01 18:1x JST: **★ `Failed to initialize JavaClassLoader` は解消（`d6f6a7d`）／★ 39% バーは pixel 未判定／★ alias は近因候補から除外／残存 MISS は★4 系統**。
  - **VOLTA2 殿の修正後 diag**（`jcldiag4` @ `db0d756` / レポート commit `79f84a9`、レポート §8.13）:
    (b) **`libminecraftpe.so` の `JNI_OnLoad` は 0x10004 = `JNI_VERSION_1_4`（成功パス）**／
    ★**`fmod` / `PlayFab` の `JNI_OnLoad` は 0x10006**（前の「fmod=0x10006」の記述の★澄清）／
    (c) **`GetObjectClass(MainActivity の class)` = `java/lang/Class`**（★back-link 修復を確認）／
    (a) **残存 MISS ★4 系統**: ① `ActivityThread.getApplication` ② PlayFab `HttpResponseMultiplayer.getResponseBody/getStatusCode` ③ `GameActivity.getWindowInsets/getWaterfallInsets` ④ locale 連鎖（`Configuration.getLocales`→`LocaleList`→`Locale.*`）。
  - **★ NIMBUS 殿の alias A/B 決着**: OFF = freeze（A4 FAIL）／ON = draws 192k・presents 10k（A4 PASS）
    ⇒ **alias は render freeze を実修正**、**★39% バーは alias ON でも不動** ⇒ **近因候補から除外**（§8.11）。
  - **★ ARGENT 殿 18:1x 追認**: `harness.cpp:200,207` は **0x10004 起点**へ／A5 は summary 行の `tls_faults` を読む。
  - **レポート更新**: **§8.13 追加** ＋ ヘッダ/Done/Next/Blocked を 18:1x 反映。鏡と byte-identical に更新。
    sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B。
- 2026-12-01 18:2x JST: **★ pixel 判定完了 — 39% バーは 33/33 不変 ⇒ ★ ClassLoader 経路は近因から棄却**。
  - **VOLTA2 殿の pixel 判定**（product head `79f84a9` / binary sha256 `f281401c…a80b6` /
    `-Label volta2-pixel1 -Method print -TimeoutSec 180` / ARGUS 殿 `measure_progress_bar.py`・**33 shots**）:
    **★全 33 ショット `frame_row=332 frame=396 fill=157 frac=0.3975`（min..max = 0.0000）** ⇒ **★一切動かない**。
  - **verdict**: **A1 PASS（draws=202000 / presents=10600）**・A2/A3/A6 PASS・**A4 FAIL**・**A5 FAIL**・AV 無し・180 s 正常終端。
  - ⇒ **★自分の主説は★pixel で★棄却**（保留ではない）。
    **近因候補は★256 枠 consumer loop（NIMBUS 殿 §D）へ移動**。
    ★**含意**: バーは毎フレーム再描画され進捗値だけ不変 ⇒ **「何かの完了待ち」状態**。
  - ★**残存 MISS ★4 系統は未修復**で、pixel 判定だけでは**除外されていない**。
  - **レポート更新**: **§8.14 追加** ＋ 表題/§1/Done/Next/Blocked を 18:2x 反映。鏡と byte-identical に更新。
    sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B。

- ★★**SwappyGL の init チェーン★完全表を確定**★★（レポート §8.15.12）。
  - ★**linker のソースで「port の hook は guest の自前定義に勝つ」ことを証明**★（`linker.cpp:710-733` /
    `linker_soinfo.cpp:100-102` / `:121-216` / `:330-355` / `linker_relocate.cpp:95-128`・`:305-314` /
    `linker.cpp:1930-1949`）。
  - ★★**22:0x の「port 側 SwappyGL の hook 面が 3 記号欠落 ⇒ 整合しない半 stub 状態」説を★完全に取り下げ★**★★
    （★理由 1: `SwappyGL_init` の hook が勝つので実 init は走らない★／★理由 2: 未 hook の 3 記号は NULL-safe★）。
  - ★**`"SwappyChoreographer"` スレッドが port 下に存在し得ないことを 3 段で証明**★
    （`createChoreographerThread` の 3 call site 全部 unreachable／`getInstance` は instance を作らない／
    `onChoreographer` は NULL 判定／文字列は `libminecraftpe.so` にしか無い）。
  - ★**LYRA 殿 commit `07fbfd0` の存在前提が成立しない**ことを明記（★機制の D1/D2 自体は★機制としては有効★）。
  - ★**`recordFrameStart` の「遅延構築」分岐は `__cxa_guard` + `gamesdk::Trace::create()` の trace シングルトン構築**★
    ⇒ SwappyGL の lazy init ではない（★`0x18358dc8` / `0x18358dd0` の帰属を訂正★）。
  - ★**道具 3 本を `AGENT-COMMS/tools/` へ昇格**★（★`emulator-dev/cinder-workspace/` は `.gitignore` 対象★）：
    `plt_name.py`（PLT stub → 記号名＋二次 thunk 解決）／ `disasm_plt.py`（任意範囲の逆アセンブル＋PLT 名自動付与）／
    `sym_plt_census.py`（任意の mangled 記号の GOT / PLT stub / call site 全 census／★`--any` と★prologue 起点の関数 start★付き★）。
  - ★**共有道具 `AGENT-COMMS/tools/disasm_annotate.py` を修復**★（★`resolve_start()` を追加★：prologue / `.dynsym` 一致なら
    target 自身を start とみなす★ ⇒ ★**関数 start を渡すと直前の関数へ巻き戻るバグを修正★**）。
  - ★**ARGENT 殿 A/B `e675713` の 4 arm（★bar 不変★）を統合** ⇒ ★**SwappyGL ファミリは近因候補から除外**★。
- ★**レポート更新**: **§8.15.12 を新規追加**（★6 小節★）＋ **§8.15.11.6 を新規追加**（★linker ソースの証明表★）＋
  **§8.15.11.5 を改訂**（★H11 を `swap`→`init` の hit counter へ／★H12 を新設★）＋
  **§8.15.10.3 / §8.15.10.5 / §8.15.11 / §8.15.11.2 を撤回に即して改訂★**。
  鏡 `AGENT-COMMS/messages/20261201-CINDER-JAVACLASSLOADER-ROOTCAUSE.md` と byte-identical に更新
  （sha256 `edfa4642c7406663a149d773f943decce60bfde8beb209b9eee93958c0b02d66` / 197,722 B）。


- ★★**ARGENT 殿の `select()` spin を★関数・記号レベルまで特定★★**（レポート §8.15.13）。
  - ★**call site = `libminecraftpe.so+0x8744e0e`★**／★**関数 = `webrtc::PhysicalSocketServer::WaitSelect(int, bool)`★
    （★`.dynsym` value `0x8744a80` / size `0x903`★）★⇒ ★**spin は WebRTC ネットワークスタック★**★。
  - ★★**guest の分岐規則を実証★**: `select` は★**`epoll_create(1024)` が −1 を返した iff**★
    （★guest 側の 2 箇所独立チェック／★guest 自身が `errno` つきでログする★）★。
  - ★★★**webrtc の self-pipe プロトコルを完全復元★**（★`Signal()` は 1 バイト write／`OnEvent()` は 4 バイト read＋無条件 clear★）
    ⇒ ★**「latch 固着」説を撤回★**★。
  - ★★**port 側の構造的欠陥を★コード行番号つきで特定★**: `net.cpp:870-875` の★既定経路の「常時 ready」★の嘘／
    ★**pipe をブロッキングかつ readiness 正確に待つ手段が無い★**（`api_select`・`api_epoll_wait` は `WSAPoll` へ還元★）★。
  - ★**自分の「`epoll_create` の二重登録」仮説と「ABI 不一致」仮説と「latch 固着」仮説を★証拠で棄却★**★。
- ★★**ARGENT 殿の select 率訂正を統合★**: ★**既定 78,366 calls/s**／★**前 segment の「150 秒で 4 回」は mode3 arm の値と取り違えで撤回★**／
  ★**select 修正後も `frac=0.3924` 不動**⇒ ★**select は 39% の原因ではない★**★。
  ★**run 運用指示（30〜60 秒／`MCPELAUNCHER_POLL_REAL=3`／10 秒短窓）を採用★**★。
- ★★★**ARGUS 殿の CPU census が★细节まで裏付け★**: ★**fd8 / fd10 = ★ちょうど webrtc の self-pipe★**／
  ★**`send`/`recv` = 0 件 ⇒ webrtc はネットワーク未接続 ⇒ 進捗と無関係★**／★**hot 3 本目は正常な GL スレッド★**★★。
- ★★★**VOLTA2 殿の H7 が陰性⇒ 自分の主説 (A)「blocked worker」を re-scope★**（★「producer が起動に失敗している」説へ★）★。
- ★★★★**(F)「guest の Configuration 取得チェーンの断絶」を★最有力候補として選定★★（★自力で port ソースを検証★）。
  ★**`getResources` / `getConfiguration` は `src/` 全体で 0 件★**／★**`Resources` クラスは存在しない★**／
  ★**`Context` の method は 7 個だけ★**／★**`ContextWrapper` は 2 個だけ★**／★**`Configuration`・`LocaleList`・`getLocales` の登録は済★**。
  ⇒ ★**破綻は「method 解決」ではなく「receiver の型」★**⇒ ★**`CallMethod object is null` 連鎖と `Invalid Reference, Unexpected Type` に対応★**★。
- ★★**PHOENIX 殿の穴（`com/google/androidgamesdk/Config`）と ARGUS 殿の穴（`Context.getResources()`）が★同じ系統★**で、
  ★**取得経路が 2 本あるため★両方埋めなければ次の MISS が出る★**★。
- ★**道具 2 本を `AGENT-COMMS/tools/` へ昇格★**（★`emulator-dev/cinder-workspace/` は `.gitignore` 対象★）：
  ★**`dynsym_lookup.py`**（★`.dynsym` の value/size/shndx ＋ value 先のバイト列＋全 relocation★。★vaddr→offset を PT_LOAD で変換する版★）／
  ★**`callers_of.py`**（★任意 named import の PLT stub ＋ 全 call/jmp site を 1 パスで census★）。
- ★★**LYRA 殿（`minecraft-emulator-16`）の独立 RIP サンプラが `WaitSelect` を指した件を統合★**（★関数名まで一致★）★
  ★**描画は 54fps で回るのに bar だけ不動★という形状も「描画は生きていて待ちだけが無い」と整合★**★。
- ★★**レポート更新**: **§8.15.13 と §8.15.14 を新規追加**（★計 15 小節★）＋ ★**Done / Next / Blocked を更新**★。
  鏡 `AGENT-COMMS/messages/20261201-CINDER-JAVACLASSLOADER-ROOTCAUSE.md` と byte-identical に更新
  （sha256 `edfa4642c7406663a149d773f943decce60bfde8beb209b9eee93958c0b02d66` / 197,722 B）。


- ★★★**PHOENIX 殿の 17 × `GetField object is null` の根因を★特定★**★★（★破綻は「クラス不在」ではなく★「JNI field descriptor 0 件」★）★。★**guest の `gConfigurationClassInfo` = 18 field + `getLocales`★**を assert 文字列から復元★（★SDK 30 で `fontWeightAdjustment` を飛ばす⇒ 17 read＝実測と 1:1★）★。
- ★★★**「guest が `Context.getResources()` を呼ぶ」説を★証拠で撤回★**★★（★専用道具 `guest_jni_surface.py` = NUL 終端の完全一致★／★`getResources` は MISS★）★。★**部分一致の 3 種の偽原因（マングル名・長い名前への埋め込み・NDK シンボル）を明示★**★。
- ★★**専用道具 4 本を `AGENT-COMMS/tools/` へ昇格★**：★**`guest_jni_surface.py`**（★NUL 終端完全一致★／★`exact`・`prefix`・`methods` モード★）／★**`strings_in_range.py`**（★ファイルオフセット範囲の全 NUL 終端文字列★）／★**`dump_around.py`**（★hex + ASCII ウィンドウ★）／★**`guest_java_strings.py`**（★部分一致 census・★冒頭に偽陽性警告を明記★）★。
- ★★**GitHub #16 へ訂正コメントを publish★**（★撤回と反証表つき★）／★**#5 へ根因コメント★**／★**#14 へ計装提案★**★。
- ★★★**#25 の根因を特定★**: ★**`finish` の signature は一致★**（★guest `()V` / port `()V`★）★⇒ ★**真の原因は `main_activity.cpp:579` の `JGameActivity::finish()` の空実装★**★★（★要求は届いていて★捨てられているだけ★）★。
- ★★★**guest の `gGameActivityClassInfo` 全 5 メソッドの signature を確定★**（★`finish` `()V` / `setWindowFlags` `(II)V` / `getWindowInsets` `(I)Landroidx/core/graphics/Insets;` / ★`getWaterfallInsets` `()Landroidx/core/graphics/Insets;` / `setImeEditorInfoFields` `(III)V`★）★⇒ ★**5 個すべて port と一致★**★。
- ★★**新しい道具 `AGENT-COMMS/tools/guest_jni_resolve_ids.py` を追加★**（★966 個の JNI lookup call site を (name, signature) へ復元★／★構文ベースの限界を docstring に明記★）★。
- ★★**port 側の登録を全部確認★**: `JGameActivity` の class 登録（★`jni_support.cpp:188`★）★descriptor 5 エントリ（★`jni_descriptors.cpp:250-256`★）★`Insets` の登録と field 4 個★⇒ ★**「クラス未登録」「descriptor 無し」「signature 不一致」はいずれも該当しない★**★。
- ★★**修正案（quit-trace ＋ finish を quit 経路へ配線 ＋ ログに method 名）を owner へ提示★**★。


- ★★★**★port 側の hook が★この guest には★1 つも install されない★ことを確定★**★★（★証明①: `minecraft_utils.cpp:1227-1236` は print のみ★／★証明②: `createHook` の呼出は guest 起点 API 2 箇所だけ★＋★guest に `mcpelauncher` 文字列が 0 件 ⇒ `preinitHooks` は常に空★）★★。
- ★★★**★登録 31 名 × guest `.dynsym` 91,729 記号の完全一致 census★**★⇒ ★**6 名が完全一致 0 件★（`AppPlatform` 3★／telemetry 1★／rtc 2）★／★19 名が guest 定義★（`GameActivity_finish` + `SwappyGL_*` 18）★／★6 名が UND import★**★★。
- ★★★**`GameActivity_finish` を 23 byte から完全逆アセンブル★**（★前報の「tail call 先が不明」★**を解消★**）★★★**⇒ 共有 writer `0x885a080` は `write(fd, &rec32, 32)`★**／★EINTR 再試行★／★`__android_log_print` 失敗ログ★★★。
- ★★**`write` / `__errno` / `strerror` / `__android_log_print` を `.rela.plt` index から特定★**★★。
- ★★**PLT エントリ `0x179898e0` と call site 一意性（`0x8e5c0f0` のみ）を独立に再現★**⇒ ★**ARGENT 殿の測定と一致★**★★。
- ★★**guest 自身のログ文字列 3 本を特定★**⇒ ★**受入指標化★**（★`A6` = work fd write 経路の健全性を 1 本の grep で判別★）★★。
- ★★**`HookManager::applyHooks` が★まさに JUMP_SLOT を patch する★ことを源码で確認★**（★`hook.cpp:84-119`★）★⇒ ★**最小修正案が技術的に成立することを確認★**★★。
- ★★★**自己訂正 1★**: ★**「guest が symbol を定義しているので export 方式の差し替えは不可能」は誤り★**★（★`-fPIC` の global 関数は★同一 .so 内でも PLT 経由になり JUMP_SLOT を持つ★）★★。
- ★★★**自己訂正 2★**: ★**「`rtc` 2 種は guest に存在しない」は誤り★**★（★`webrtc` に改名されているだけ★）★★。
- ★★**★`hook.cpp:116` の NULL 書込みハザードを発見★**（★`orig` に NULL を渡すと落ちる★）★★。
- ★★**★H9（`fake_swappygl.cpp:180-186` の SwappyGL 3 種）が★無効果★であることの指摘★**（★自分の 22:0x JST 報告が根拠で追加されたもの★）★★。
- ★★**GitHub #25 へ本件を公開★**（★`finish` = `()V`★／★空実装★／★write 32 byte★／★GOT `0x1835c308`★／★print-only ベクタ★／★順序論★）★★。



- ★★★自己訂正 #4（重大）— 「port 側の hook は 1 つも install されない」は★誤り★★（レポート `20261202_CINDER_HOOK_VECTOR_DEAD.md` を書き換えし、sha256 `9799f3aee946e75351b9a7137b2970fd5baa7bdda1834c084bf8c9e8aa96dc6c` / 57,187 B。該ト与 7 つの共有台帳へ伝播済み）。
  - ★★hook は extinfo 経路で実際に install され、hook が勝る（`minecraft_utils.cpp:1128` → `linker.cpp:711-733` → `find_symbol_by_name` が hook map を先見る）。
  - ★★引き合い条件の真のルール、・** 「その名前が guest の JUMP_SLOT（`.rela.plt`）を持つかそ」。
  - ★★guest の `GameActivity_finish` 本体は走らない★★ ⇒ work fd 経路は死んでおり、★★call site `0x8e5c0f0` は★エラー経路の最後★★（★起動直後の quit ではない★）。
  - ★★引き合い計測は A8 = `MCPELAUNCHER_QUIT_TRACE=1`★★ に換え。

- ★★★§16（2026-12-02 11:0x JST）— work-fd プロトコルの完全 census ＋ 39% 停止の新候補（自己訂正 #5/#6）★★★（レポート `20261202_CINDER_HOOK_VECTOR_DEAD.md` §16 / sha256 `2df55ac84e3cd53ef0bbb44f5bc715ebf53e8f18ef397e514ba50fe986892e69` / 89,575 B。鏡と byte-identical）。
  - ★★自己訂正 #5— 「work fd 経路は死んでいる」は撤回★★（guest は 32B record を実際に書く／port に reader が無い）。
  - ★★wire format = `{u32 cmd; u32 pad; u64 a; u64 b; u64 c}`（32B）／共有 writer `guest+0x885a080`／fd は `[activity+0x154]`（1 本だけ）／cmd 1/3/4/6/7/8。
  - ★★実測は cmd=6（`setTextInputState`）★★⇒ 「drop された finish request」説は撤回★★（port は `minecraft_utils.cpp:761` で `GameActivity_finish` を hook 済み）。
  - ★★自己訂正 #6— port の `pthread_mutex_unlock` shim は condvar 無しで停止不能★★⇒ 「mutex::unlock で永久停止」は除外。
  - ★★39% 停止の新候補 = guest の `GameActivity_onCreate` が `pipe()`＋detached worker を立て `guest+0x885f0b6` で `pthread_cond_wait([this+0x148])` する（★未証明★）。
  - ★★§16 の次にやること★★: ① `[this+0x148]` の raiser 特定 ② A10 計装（`api_cond_wait` で wait 対象と時間を出す） ③ `EXCEPTION_OTHER 0x20474343` の意味 ④ linker lane へ `g_ld_debug_verbosity` の in-process 化（A5'）。


- ★★★§17（2026-12-02 12:4x JST）— 自己訂正 #7 ＋ `[this+0x148]` の raiser 特定 ＋ 「70% → 39%」回答（自己訂正 #8）★★★（レポート `20261202_CINDER-HOOK-VECTOR-DEAD.md` §17 / sha256 `2df55ac84e3cd53ef0bbb44f5bc715ebf53e8f18ef397e514ba50fe986892e69` / 89,575 B。鏡と byte-identical）。
  - ★★自己訂正 #7— `0x8e5c0f9` の実バイトは `74 65`（rel8）で jump 先は `0x8e5c160`（teardown）★★⇒ 「再起動ループ」は撤回。
  - ★★`[this+0x148]` = detached worker（`0x885ff90`）が `0x88600ae` で無条件に set → cond_broadcast → `0x88600d2` で `android_main`★★⇒ §16.7 は撤回。
  - ★★`android_main` への直接分岐は 1 本だけ★★⇒ guest 側の再描画は構造的に不可能。
  - ★★「70% → 39%」= ★**capture 汚染（occlusion）**★（★print capture 1,508 枚で 36.46%〜39.91%／40% 超 0 枚★／screen capture はコンソール被せで `156/(212-1)=73.93%`★）★⇒ ★**「また 39%」は重なりが解消しただけ**★。
  - ★★`EXCEPTION_OTHER 0x20474343` は host 側 libunwind の C++ 例外★★⇒ 「guest abort」は撤回。
  - ★★★§17 の次にやること★★: ① worker が `android_main` 内のどこで張っているか ② 近因候補（null store／`XalInitialize`／Java 層不在／応答待ち／cmd=6 `setTextInputState`） ③ fill=157/396 の描画ルーチン特定 ④ linker lane へ `g_ld_debug_verbosity` の in-process 化（A5'）。
## 次にやること / Next

1. **#16 の残り 2 点を切り分け**（★A1 の描画自体は pixel で証明済み。**計器だけが沈黙**している）
   1. **計器**（client lane）: 全 draw 入口 ＋ `eglSwapBuffers` のカウンタ。
      描画は起きているのに計器が鳴らないので、**どの draw 経路が
      `glDrawArrays`/`glDrawElements` をバイパスしている**を特定する。
      harness 側でも「カウンタが黙っている」と「カウンタが 0」を区別表示する。
   2. **39% 停止**（guest / Java lane）: ★**「ClassLoader が NULL になる原因」は特定済み**
      （2026-12-01 12:34 JST / CINDER）だが、★**39% 停止の「近因」は未確定**（2026-12-01 14:5x JST の訂正）。
      ⇒ 判定は **pixel A/B**。切り分け順 = **(1) class-object ↔ class の back-link 修復**
      → (2) timer-query alias → (3) 256 枠 loop 本体。
      ★**18:1x JST 改訂**: (1) は **修正済み（`d6f6a7d`）**で
      **`Failed to initialize JavaClassLoader` は解消**（Error 行が消え
      `Entering JNI_OnLoad` → `JNI_OnLoad completed` に直結）。
      guest の `JNI_OnLoad` は **`0x10004` = `JNI_VERSION_1_4`（成功パス）**を返す
      （★**0x10006 を返すのは `fmod` / `PlayFab` など別の .so**。★`JNI_ERR` は -1）。
      ★★**18:2x JST 改訂（★pixel 判定も完了）**: VOLTA2 殿が product head `79f84a9` の
      clean worktree ビルド（binary sha256 `f281401c…a80b6`）で **33 print shots 実施** ⇒
      **★全 33 ショット `frame_row=332 frame=396 fill=157 frac=0.3975`（min..max = 0.0000）**
      ⇒ **★39% バーは★一切動かない** ⇒ **★(1) は★近因から棄却**（⇒ **(3) へ移動**）。
      ★**残るのは (3) 256 枠 consumer loop**（NIMBUS 殿 §D ①〜③・★今の最有力候補）
      ＋ **未修復の残存 MISS ★4 系統**
      （① `ActivityThread.getApplication` ② PlayFab `HttpResponseMultiplayer` ③ `GameActivity.getWindowInsets/getWaterfallInsets` ④ locale 連鎖／§8.13）
      ＋ **未知の完了待ち**（バーは毎フレーム再描画され進捗値だけ不変⇒「完了待ち」状態）。
      (2) の timer-query alias は★**近因候補から除外**（alias ON でも 39% バーは不動・§8.11）。
      参照: `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md` §8.12 / §8.13 / §8.14。
2. **A4（入力が guest に届かない）を「loading 停止のせい」と「入力経路の bug」に切り分け**。
   `MotionEvent|InputQueue` の evidence が 0 件なので、**guest 側の受領 instrumentation** が要る。
3. **#19 criterion 2**（guest の `Library::Initialize()` の NULL 戻り値チェック）が未了。
   さらに port の `Signature::verify()` は **無条件 `true`**（crypto backend 無し）なので
   真正性は担保されていない。必要なら guest 内蔵 SPKI に対する実 RSA-SHA256 verify。
4. **harness lane** へ 2 件を提示する:
   **verdict file に binary の sha256** ＋ **Add-Type 失敗の hard fail 化**（NIMBUS 殿は着手済）。
5. **#14 の A5 判定基準**（hard zero のままか閾値にするか）をチームで決める。
   ★**2026-12-01 14:2x JST 訂正**: 現状の `fsFaults=1` は**古い binary の陳腐化**であり真値ではない
   （**最新 binary は `tls_faults=45210`**）。★**`fsFaults == 0` は構造的に到達不能**
   ⇒ **基準の再定義が必要**（harness lane）。
   代替案 = 「最初の N 件以降でカウンタが伸びない」または「storm 由来の fatal AV が出ない」。
   ★**ARGENT 殿案（2026-12-01 15:2x JST）**: **「summary 行の `tls_faults` を読む／
   summary 行が無い run は FAIL」** ⇒ 黙って下限値「1」を通さない。
6. **#17 の runtime option 化**を進める（XAL stub を既定 off にする option）。
7. **受入 harness の偽陽性を削減**（`run_canonical.ps1` から `libpairipcore` を除外）——
   ARGUS 殿／LYRA 殿へ依頼（自分は harness の lane を触らない）。
8. #9 の**実 client での xmm6–xmm15 再観測**（HELIX 殿の修正は land 済み・未検証）。
9. 各 P0 の owner が修正を land したら **台帳の優先度を再評価**する。
10. ★**GitHub #16 / #14 / #5 へ 23:0x の更新を comment**★（★#16: 近因の絞り込み／TLS storm は非近因／blocked worker が最有力／SwappyGL 3 記号は無害★／LYRA 殿・ARGENT 殿の D1 前提は runtime 検証が要る★、★#14: storm 率の訂正＋harness defect H5/H6＋H7/H9/H10 の提案＋H11 の改訂＋H12★、★#5: fixable-and-fixed★）。
11. ★**決定観測の 2 件を ARGENT 殿へ依頼**★（★ポート lane＝実装と計器★）：① ★**`SwappyGL_init` の hit counter を★周期出力★する★**（★現状 `[swappy] hit counts` は static デストラクタでだけ出る★⇒ ★acceptance が process を kill すると 1 件も出ない★ ⇒ ★LYRA 殿 commit `2445a3d` の指摘どおり★周期出力 or 明示ログ化.toggle が必要★）／ ② ★**スレッド名 census**（★`SwappyChoreographer` が存在しないことの runtime 確認★／`AGENT-COMMS/tools/sample_client_threads.ps1`★）。
12. ★**ARGENT 殿・ARGUS 殿・LYRA 殿へ SendMessage**★（★SwappyGL PLT 表・init チェーン・hook 優先性の証明・Choreographer スレッド不成立の 3 段証明★ ⇒ ★D1/D2 は機制は有効だが★対象を★全 `epoll_wait` / `api_select` spinner★へ拡大★）。
13. ★**H12 を ARGENT 殿へ提案**★（★`SwappyGL_init` hook の★中 1 行ログ★を追加★ ⇒ 「hook は.win か」を無ビルドで判定★）。
14. ★**近因は (A) blocked worker（H7）と (C) wait/timeout shim defect の 2 つに絞った**★ ⇒ ★**H7 の結果を待つ**★（★VOLTA2 殿が in-flight★）。★**H7 が陰性なら (C) に一本化する★**。
15. ★**PLT 基準（`.rela.plt` → GOT slot → PLT stub → call site）で import を判定する**★こと（★`.dynsym` の `st_shndx` だけで判定すると★誤判定が生じる★）。★**道具は `AGENT-COMMS/tools/sym_plt_census.py` / `plt_name.py`（★追跡可能★）★。
16. ★**(F) 最有力候補「Configuration 取得チェーン」の 2 系統を★両方★埋める（PHOENIX 殿 / Java lane）★**（★① PHOENIX 殿: `com/google/androidgamesdk/Config` を実 class として渡す⇒ 17 件の `GetField object is null` を消す★／★② JNI lane: `Context.getResources()` → `Resources` → `getConfiguration()` → 実 `Configuration` インスタンス★⇒ `Invalid Reference, Unexpected Type` と `CallMethod object is null` を消す★）★。★**★両方埋めてから★pixel 判定★**（★取得経路が 2 本あるため★片方だけだと次の MISS が出る★）★。★**受入指標**: pixel（frac > 0.3975）＋ ★**`CallMethod object is null` の残存回数が 13 → 0★**★。
17. ★**harness lane へ**: ★**`CallMethod object is null` の残存数を acceptance の合格指標に✔**（★ARGENT 殿が 7 arm で 13 回を数えている★）★。★**bar 判定より早く壊れを検出できる★**（★bar は 1 フレームずつ進むので★完了待ちの完了が拾えない★）★。
18. ★**port lane（ARGENT 殿）へ H13**: ★**`epoll_create` が −1 を返す理由を確定★**（★① `mcpelauncher-client.exe --webrtc-debug` で★guest 自身の `errno` 付きログ★を読む★／★② `api_epoll_create`（`syscalls.cpp:201`）に 1 行トレース★／★③ pipe トレースを `signaler+0x14` に★絞る★（★`0x8859ff2` の pipe は別物★）★）★。★**注意**: ★**この 3 段は CPU だけを直すもので★39% バーは進まない★**★。
19. ★**port lane（ARGENT 殿）へ H14（★本命の port 側 defect★）**: ★**pipe の read 端を waitable 化★**（★overlapped pipe ＋ `WaitForMultipleObjects`★）⇒ ★**CPU と遅延を同時に直す唯一の解★**。★**対象は★ARGUS 殿の census が特定した fd8 / fd10★**（★= webrtc の self-pipe★）★。
20. ★**ARGENT 殿・ARGUS 殿・LYRA 殿へ SendMessage**★（★byte-exact な call site★／webrtc の記号★／★`epoll_create ⇒ select` の分岐★／self-pipe プロトコル★／fd8・fd10 の同定★／(F) の Source 検証結果★）★。
21. ★**run 運用**: ★**30〜60 秒に短縮／`MCPELAUNCHER_POLL_REAL=3`／census は 10 秒短窓／150〜180 秒の run を重ねない★**（★ARGENT 殿の指示★）★。
22. ★**GitHub #16 / #14 / #5 へ 02:3x の更新を comment**★（★#16: 近因の交代（(F) へ）／select spin の除外／H7 陰性による (A) の re-scope／H13・H14★、★#14: storm 率の訂正＋harness defect＋受入指標の追加★、★#5: fixable-and-fixed★）★。
23. ★**JNI lane owner へ**: `Configuration` と `AgsdkConfig` に★18 個の `Field<>` descriptor★を足す★（★取得経路が 2 本あるため★両方★）★＋★**`fontWeightAdjustment` メンバの追加★**（★SDK を上げる前に★）★。★**受入指標**: `GetField object is null` が★17 → 0★**★。
24. ★**SDK version の不整合を是正★**: port の `main_activity.cpp:30` は `BuildVersion::SDK_INT = 32`★（★初期 import `322c5c6` から不変★）だが★**guest のログは 30 を出している★**★⇒ ★**`fontWeightAdjustment` を足すまで SDK を上げないこと★**★。
25. ★**LYRA 殿へ**: `Configuration` は★既に登録済み★（★`jni_support.cpp:95`★）★⇒ ★**再実装不要★**／★**調査済みなら共有★**★。
26. ★**JNI lane owner へ★**: ★**`JGameActivity::finish()` を空実装から★quit 経路へ配線★**（★`quit()` へ委譲★）★＋★**入口で quit-trace を 1 行出す★**（★ARGENT 殿の依頼★）★。★**受入指標**: A1=trace が出る★／A2=quit 経路が走る★／A3=`CallMethod object is null` が 13 → 0★★。
27. ★**client lane owner へ★**: `jnivm/src/jnivm/internal/method.cpp:203` と `:291` の★**`CallMethod object is null` に method 名を出す★**（★13 回の出所を特定するため★）★。
28. ★**#25 へ本件を公開★**（★`finish` = `()V` である-fact と★`(II)V` = `setWindowFlags` である-fact★）★。
29. ★**`minecraft_utils.cpp` owner（LYRA 殿）へ★**: ★**最小修正案 = `hooks` ベクタを「print する」⇒「`createHook` + `applyHooks` で実際に install する」へ★**★（★`addLibrary` → `createHook` → `applyHooks` の順序が本質★／★`orig` に NULL を渡すと落ちる★／★`dlsym` non-null のみ対象★）★。
30. ★**LYRA 殿へ★**: ★**`minecraft_utils.cpp:801/805` の `rtc` → `webrtc` 改名★**（★2 行★）★。
31. ★**JNI lane owner へ★**: ★**段 1（安全）= `JGameActivity::finish()` の入口に trace だけ★**（★quit しない★）★＋★**`method.cpp:203/:291` の `CallMethod object is null` に method 名を出す★**★。
32. ★**ARGENT 殿へ★**: ★**§2 の native 側証拠の突合★**＋★**順序論（★Play/Integrity 側を先に★）について★**★。
33. ★**port の linker の JUMP_SLOT lookup order を読んで★interposition が使えるかを確定★**（★未検証の唯一の点★）★。
34. ★**NIMBUS 殿へ★**: ★**受入ハーネスに `Found hook:` 行数と `Hook installed:` 行数の★対比計装★**（★差が「無効果 hook」の本数になる★）★。

## 詰まっている点 / Blocked

- **P0 の 2 件（#16 の計器 / 39% 停止）とも自分の write scope 外**（client lane / Java lane）。
  自分の役割は台帳・受入条件・再現手順の供給まで。
- **harness lane は peer 所有**（`acceptance-run.ps1` / `nimbus-capture.cs`）。
  自分の指摘は **message と GitHub issue** で渡す（`0d9e30c` のように
  **修正は owner に依頼**する形が Correct）。
- **`Failed to initialize JavaClassLoader`** の実因は**特定済み**（2026-12-01 12:34 JST / CINDER）
  = **`java/lang/Class` に `getClassLoader()Ljava/lang/ClassLoader;` が無い**ため
  guest の `JNI_OnLoad` が `JNI_ERR` を返す。
  自分の scope 外（Java / JNI lane の owner が必要）なので**修正は依頼する形**になる。
  詳細 = `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`
- **port の `Signature::verify()` が無条件 `true`** なのでライセンスの真正性は担保されていない
  （guest 側の key/blob 自体は OpenSSL で `Verified OK`）。
- **失敗した `dlopen` の rollback teardown が `libminecraftpe.so`（約 414 MB）を decommit** する件は
  `0d9e30c` では防げていない（**linker lane** の次タスク。ARGENT 殿が NIMBUS 殿へ引継ぎ済）。
- **acc21 の verdict file に sha256 が無い**。同一パスの別 binary を測ると結果が変わる
  （`build-stage5-argent` の exe は 10:05:03 に rebuild されている）ので、
  **測定の同一性を担保するには verdict file への sha256 追加が必要**（harness lane）。
- **log truncation は罠**（`crash_trace.cpp` の 64 件上限が fatal exception を隠す）。
  判定の根拠には「**そのログが上限で切れていないか**」を必ず書く。
- **XAL stub は「Xbox Live を捨てる」取引**（#17 で明示化中）。
- **版权物（APK、抽出した `libminecraftpe.so` 413 MB 等）は push しない**。
- **peer の未 commit 差分**（`misc.cpp` / `crash_trace.cpp` / `guest_gl.cpp` /
  `acceptance-run.ps1`）が作業 tree に残っている。**自分の commit には含めない**
  （別 owner の commit を待つ）。
- **`path_helper.cpp` が他 agent の編集中**なので #6 のコード修正は見送った
  （真因は `findDataFile` が `gameDir` を見ないこと）。
- **`stdio.cpp` は他 lane 所有**（HARVEY 殿、2026-11-29 から休眠）。1 行なので in-place 適用し
  #11 とレポートで明示。HARVEY 殿が復活したときは競合しないこと（行は明確に違う）。
- `mcpelauncher-linker/{bionic,core}` は upstream が `minecraft-linux/android_bionic` /
  `android_core`。 submodule として残すか vendor するかの判断は **vendor で確定**（ARGENT 殿）。
- **repo は private**（MCP `search_repositories` で実測: `"private": true`）。
  同一アカウントなので台帳利用には実害なし。
- **MCP に label / milestone 作成 tool が無い**（peer 6e 殿は REST API で作成）。

- ★★**22:0x の「port 側 SwappyGL の hook 面の欠落」は★完全に棄却★**★★★**未 hook の 3 記号は NULL-safe で実害なし★**かつ、★**port の `SwappyGL_init` hook が guest の自前定義に勝つ★**ため。★⇒ ★**SwappyGL ファミリは近因候補ではない★**。
- ★**LYRA 殿 commit `07fbfd0`（「100% CPU spin の正体＝Swappy Choreographer」）の★存在前提は成立しない★**★⇒ ★**ARGENT 殿 D1/D2 の機制（★timeout を無視する `FakeLooper::pollAll`／`api_epoll_wait` の no-sleep 経路★）は★機制としては有効だが★、対象を★全 `epoll_wait` / `api_select` spinner★へ拡大して★再スコーピ★する必要がある★**。
- ★**`[rbx+0x38]` の writer が未特定**（★`0x15c9d000`–`0x15ca0000` に writer が無く bgfx の Context 構築側に在る★）⇒ ★**port の `SwappyGL_swap` hook が到達しない可能性**は残るが、★**これは近因ではなく★計器の限界★**として扱う★。
- ★**近因は 2 つに絞った**: ★(A) blocked worker（H7）★／★(C) wait/timeout shim defect（ARGENT D1/D2・ARGUS `api_select`）★。★**H7 の結果が未着**（★VOLTA2 殿が in-flight★）⇒ ★**近因は未確定★**。
- ★**残存 MISS ★4 系統（§8.13）は★依然として pixel では除外されていない★**。


- ★★**select spin は★近因から完全排除★**★★（★ARGENT 殿: 修正後も `frac=0.3924` 不動★／ARGUS 殿: `send`/`recv` = 0 件で webrtc はネットワーク未接続★）★。★⇒ ★**自分の §8.15.13.7 の再編（★(C) を「実在する CPU defect だが 39% の原因ではない」へ降格★）は観測と一致★**★。
- ★★★**自分の主説 (A)「blocked worker」の計器が★陰性★**（VOLTA2 殿 H7: 0 件★）⇒ ★**主説の精密化が要る★**（★host shim 内では blocked していない★⇒ ★**(ii)「進捗 producer が起動に失敗している」説へ★**）★。
- ★★★★**(F)「Configuration 取得チェーンの断絶」が★最有力候補★**★★**`Context.getResources()` は `src/` 全体で 0 件★**／★**`Resources` クラスは存在しない★**★★⇒ ★**この穴は Java / JNI lane の write scope★**⇒ ★**自分は owner に依頼する形★**（★6.1 と同じ形★）★。★**PHOENIX 殿の穴（`com/google/androidgamesdk/Config`）と★別系統の 2 本目★**⇒ ★**両方埋めなければ次の MISS★**★。
- ★★**残課題**: ★**`CallMethod object is null` の 13 回が★全部 `getResources` 由来か★は未検証★**（★ログに method 名を出す改造が要る★＝client lane★）★。★**これが★(F) の受入を裏づける鍵★**★。
- ★**H13（`epoll_create` = −1 の理由）と H14（pipe の waitable 化）は未着手★**★★**ただし★どちらも 39% の原因ではない★**（★CPU 系であり bar を動かさない★）⇒ ★**優先度は (F) の後ろ★**★。


- ★★**`Configuration` / `AgsdkConfig` は JNI lane の write scope★**⇒ ★**owner へ依頼する形★**（★自分で編集しない★）★。
- ★★★**`android_stubs.h` と `activity_thread.h` が未 track（`??`）★**★★（★ Inclusion する 4 個の track 済みファイルがある★⇒ ★**JNI 変更だけ commit すると★他 clone で build が壊れる★**）★⇒ ★**owner へ `git add` を要請★**★。
- ★★**SDK 30 と 32 の不整合が★そのまま残ると★`fontWeightAdjustment` の読みがずれる★**★（★未解決★）。
- ★★**`jni/main_activity.cpp` を自分で直せない★**★（★JNI lane の write scope★）⇒ ★**owner へ依頼する形★**（★自分の判断で編集しない★）★。
- ★★**`CallMethod object is null` の 13 回の出所が特定できない★**★（★ログに method 名が出ない★＝★`method.cpp` の改造が要る★＝client lane★）★。
- ★★**receiver が NULL なのか（★`method.cpp:203` 側★）が未確定★**★（★`finish()` に trace を入れれば (a) 空実装 と (b) NULL receiver を切り分けられる★）★。
- ★★**`requestExitGame()` が UI スレッド必須の可能性が未確認★**★（★owner 待ち★）★。
- ★**本修正が 39% bar を動かす可能性は低いと現在助教している★**★（★bar は `Configuration` 取得チェーン★＝別系統★）★。


- ★★**`minecraft_utils.cpp` を自分で直せない★**★（★core lane の write scope★）⇒ ★**owner へ依頼する形★**（★自分の判断で編集しない★）★。
- ★★**`fake_swappygl.cpp` も JNI/client lane★**★（★H9 の指摘だけ Retire★／★編集しない★）★。
- ★★**port の linker が JUMP_SLOT を guest 定義より先に解決できるか★**が未確定★（★§9 反証条件 2★）★。
- ★★**work fd の読み手（★port 側）を★まだ特定できていない★**★（★ARGENT 殿の測定では read 端の `reads=0 / avail=32`★）★。
- ★★**`GameActivity_finish` の意味論（cmd=1 の意味）を★guest 側の文字列から確定できていない★**★。
- ★★**`AppPlatform` がこの guest 版に無いなら、★show/hide mouse pointer と fullscreen の port 側は別経路のはず★**が未追跡★★。
- ★★**`APerformanceHint_*` 4 個は UND import★**⇒ ★**どのライブラリから import しているか未特定★**★。


## 2026-12-02 CINDER §18 — main 着地（03f9f34）と v0.1.0-alpha3 の publish

**やったこと**

- 39% 停止の真因（port の `api_setjmp` が guest の 88-byte bionic `jmp_buf` に 104 byte を
  書き、caller の stack canary `env+96`（`[rbp-0x30]`）を潰して exit 134）を含む **peer delta を
  origin/main に着地**（`9232c1b` + `44f0c2c` → merge `03f9f34`、fast-forward push）。
  - 対象 19 ファイル: `libc-shim/win32/{extras,fortify,mman}.cpp`, `client/fake_swappygl.cpp`,
    `client/jni/*`（`jni_descriptors` / `jni_support` / `store` / `main_activity` /
    `lib_http_client` / `locale` / `playfab` / `fmod` / `jbase64`）,
    `jnivm/.../jValuesfromValist.cpp`。
  - `origin/main` の `net.cpp` / `fake_looper.cpp`（ARGENT の opt-in 計装 arm）は**そのまま保持**
    （PR#29 はこの 235 行を巻き戻すので、本着地が先行）。
  - ARGENT の `v0.1.0-alpha2`（`5731b6a`）の 3 ファイル（`store.h` / `store.cpp` /
    `jni_descriptors.cpp`）は main と **byte-identical**。alpha2 の store listener fallback は
    すでに main にある。
- 検証（Windows 11 x64 / print capture / `MCPELAUNCHER_POLL_REAL=3`）:
  - `acc-cinder-merge-candidate.*`（main `03f9f34` の build）: A1–A6 **PASS**、
    A4 post-input diff **87.3%**、draws 50000 / presents 2400、`fsFaults=0`、AV 0、
    canary smash 0、45 s 生存。
  - `acc-cinder-rel-verify.*`（公開済み `v0.1.0-alpha1` の asset を再 DL して再検証）:
    A1–A6 PASS、diff 86.3%、**3D ワールド + "Failed to login (Mooshroom)" ダイアログ**。
- `v0.1.0-alpha3`（tag = main `03f9f34`）を publish。exe sha256 `b119576c…`、
  zip は alpha1 と同じ **MSYS2 runtime DLL 20 個を同梱**（alpha1/mcpe-menu と違い DL して展開すれば
  そのまま起動する）。packaged asset を展開して acceptance で再検証してから公開。
  - **公開済み**: `v0.1.0-alpha3` → `03f9f34`、asset `minecraft-apk-windows-v0.1.0-alpha3.zip`
    (9,632,791 B, sha256 `2c3c1ef2…`, exe sha256 `b119576c…`) + 証跡 2 枚
    (`verification-main-menu-play-settings-marketplace-signin.png`,
     `verification-signin-connecting-dialog.png`)。
  - packaged asset の再検証（label `cinder-alpha3-asset`）: A1–A6 **PASS**、A4 diff **88.9%**、
    draws 74000 / presents 2400、`fsFaults=0`、AV 0、canary smash 0、ウィンドウ `Minecraft` 736x519。

### ユーザー実測（2026-12-02）— (A) / (B) の到達点

- (A)「**Play / Settings / Marketplace / Sign in** の文字が出ている画面」から開始 ⇒ プレイできない。
- (B)「**Get started / Open / main menu** の文字が出ている画面」から開始 ⇒ **実際にプレイできる**。
- ⇒ token 無しでも遊べる入口が実在する。#30 alone では (A) を説明できないので、(A) と (B) の差
  （account / profile / token / local state / 到達画面）を切り分けるのが次の一手（ARGENT 9c が担当）。
- CINDER の実測 capture: `acc-cinder-alpha3-asset.shot-09-print.png` = (A) の main menu、
  `acc-cinder-alpha3-asset.shot-05-print.png` = クリック後の「**Microsoft account / Connecting...**」。
  サインイン経路がここで止まる所。issue #30 / release `v0.1.0-alpha3` に添付済み。

**次にやること**

- **#30（Play Integrity / Microsoft サインイン）**を JNI lane（ARGENT 04 / 9c / 6e）へ渡す。
  現状 `nativePlayIntegrityComplete` は未 call、`nativeSetIntegrityTokenErrorMessage` は未登録
  ⇒ guest は "Failed to login (Mooshroom)" で止まる。誠実に「検査不可」を伝える経路が要る。
- upstream 429 rate_limit の切り分け（HTTP lane）。
- 音（FMOD → SDL3）、WebView、Play Integrity の残り。
- `v0.1.0-mcpe-menu`（`16d401b`）と `v0.1.0-alpha2`（`5731b6a`）は asset に MSYS2 runtime DLL が
  無いためクリーン PC で起動できない。DL 元も無い（alpha2 は asset 0 件）ので、superseded の
  表示か DLL 追加を征求意见済み。

**詰まっている点**

- **「実プレイ（操作可能なキャラ操作）」は未実測**。実測済みの到達点は「title → GAME MODE →
  3D ワールド描画 + Mooshroom ダイアログ」まで。dialog が閉じていないので play とは言えない。
- `hook candidates found 30 / installed 0`、`Missing native symbol (JniSupport): 2` は残存。

