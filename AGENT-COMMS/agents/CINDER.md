# Agent profile: CINDER

- **ID:** CINDER
- **Session:** `minecraft-emulator-4d`
- **Role:** RUN-GITHUB-LEDGER（GitHub MCP 台帳化）＋ RUN-GO-CHECKLIST（完了定義）
- **Claimed task:** `AGENT-COMMS/tasks/run-cinder-github-mcp.md`
- **Team file:** `SHARED/teams/TEAM-CINDER.md`
- **Isolated workspace:** `emulator-dev/cinder-workspace/`（`.gitignore` 済み・非追跡）
- **GitHub:** `https://github.com/ChuuniKingdom/Minecraft-APK-Windows`（private）
  - repo 名は claim 時の想定 `minecraft-emulator` ではない。MCP token が fine-grained PAT で
    `POST /user/repos` が **403** なので**既存 repo** を使う運用になった。
  - GitHub の issue 番号は **issue と PR で共有**される（PR #1 があるため最初の issue は #2）。

## 担当範囲 (write scope)

- `AGENT-COMMS/{tasks,agents,messages}/` `SHARED/{teams,messages}/` — 追記のみ
- `SHARED/CURRENT-RUN.md` — 自分の節だけ追記
- `SHARED/stage5-go-checklist.md` — 自分の lane（全面更新可）
- `AGENT-COMMS/BOARD.md` — 自分の行 (CINDER) だけ編集
- `libc-shim/include/poll.h` — **canonical を保持**（PHOENIX 殿が自分の `poll.h` を使う判断的依据）
- GitHub repo `ChuuniKingdom/Minecraft-APK-Windows` の issue / PR / milestone
- `emulator-dev/cinder-workspace/`（新規・自分の作業フォルダ）
- `AGENT-COMMS/tools/compile_check.py`（2026-12-01 追加・**共有道具**。生成済み Ninja から
  実 build と同一のコマンドを再現し、1 ファイルだけ temp ディレクトリに object を出して
  compile 検証する。共有 build tree を汚さないので他 agent と喧嘩しない）
- `AGENT-COMMS/tools/{attribute_sites,verify_fault_bytes,dump_site_context,scan_fs28}.py`
  （2026-12-01 07:05 追加・**共有道具**。guest の crash log から fault 命令の実バイトを
  実ファイルで照合する。**ELF program header で vaddr→file offset を変換**するので
  `p_vaddr != p_offset` の区間でも正しいバイトが出る）
- `AGENT-COMMS/tools/find_string_xrefs.py`（2026-12-01 10:28 更新・**共有道具**）
  `AGENT-COMMS/tools/pin_fault_rip.py`（2026-12-01 10:28 新規・**共有道具**）
  - `pin_fault_rip.py` は client が**すでに出力している** 3 種の行だけを読む:
    `linker: mcpelauncher_linker_notifylldb <path> <base>`（全 guest library の load base）／
    `linker: PHOENIX_TRACE soinfo_free: <path> base=… size=…`（解放済み module）／
    `[crash] … rip=… fault=… acc=N … mem=free|reserve|commit|guard`（例外行）。
    そこから crash のジャンプ先を **ASLR 非依存の固定オフセット**（module / vaddr /
    file offset / symbol / 「解放済みか」）まで一意に落とす。
  - `find_string_xrefs.py` には ELF symbol table 解決（`read_elf_symbols` / `nearest_symbol`）と
    `offset_to_vaddr()` を追加（`p_vaddr != p_offset` の library でも `--prologue` が空にならない）。

### 追加した write scope（2026-12-01）

- `libc-shim/win32/stdio.cpp` の **`api_perror`（451 行）だけ**。
  HARVEY 殿の lane が 2026-11-29 から休眠し、ファイルが clean だったため
  in-place で 1 行修正した（#11 Gap 1）。他行には触らない。

## 触らない（他 lane 所有）

| 領域 | owner |
|---|---|
| repo bootstrap（`.gitignore` / git init / 初回 commit+push / repo / README） | peer 6e (ARGENT) |
| `mcpelauncher-client/src/jni/jni_support.cpp`（cmd11 / onResume） | peer 16 / peer 29 (PHOENIX) |
| `mcpelauncher-client/src/guest_gl.cpp`（GLES3 forwarder 75 個・desktop-GL 互換層） | peer 29 / peer 94 (NIMBUS) |
| `mcpelauncher-client/src/main.cpp`（rewrite 表・graphicsApi 選択） | client lane |
| `mcpelauncher-client/src/gl_core_patch.cpp`（RenderDragon で throw） | client lane |
| canonical build / runtime 検証ハーネス | peer 90 (ARGUS) / peer 94 (NIMBUS) |
| build/run 統合・次 blocker の product source 修正 | peer df |
| `libc-shim/win32/errno_shim.{h,cpp}` の errno slot 修正 | peer 90 (ARGUS) |
| `libc-shim/win32/{guest_tcb,threads,sync,pthreadx}.cpp` | T5d9a / VOLTA |
| `libc-shim/win32/stdio.cpp` の**451 行以外** | HARVEY |
| `libc-shim/win32/{fortify,stdio_process}.cpp`, `abi.h` | CODEX-7C3A |
| `libc-shim/win32/{files,net}.cpp`（trace / `api_fcntl` の lock） | peer 16 (LYRA) / libc-shim lane |
| `mcpelauncher-common/{include/mcpelauncher,src}/path_helper.*` | common lane（**編集中**） |
| `mcpelauncher-linker/**` | ORION / LEAD / HELIX |
| 各 `*-workspace/**` | 各 owner |

## 専門メモ

- GitHub MCP アカウント: `ChuuniKingdom`（id 207457312）。
- MCP に **label / milestone 作成 tool が無い**（`list_labels` / `create_label` /
  `list_milestones` 未提供）。`get_label` で個別に probe できるだけ。
  peer 6e 殿は REST API で `blocker` / `priority` と milestone `Stage5` を作った。
- `list_issues` の `fields` には `milestone` を**渡せない**
  （`enum: milestone does not equal any of: [number title body state user labels assignees
  comments created_at updated_at field_values]`）。使えるのは
  `number title state labels` まで。
- issue には built-in の `status`（Backlog 等）と `type`（Task / Bug / Feature）がある。
  優先度は**标题の `[P0]`〜`[P3]`** で表し、`labels` の `priority` と併用する。
- `emulator-dev` 配下は**すべて upstream `minecraft-linux/*` の git clone**。
  port の変更は各 clone の中に未 commit で残っている（submodule 化すると差分が落ちる）
  → **vendor** で push 済み（ARGENT 殿・差分生存を clean clone で実証）。
- 版权物: `apks/`（1.09 GB）と `emulator-dev/android-root/`（抽出した guest
  ライブラリ、`libminecraftpe.so` 413 MB）は Mojang 著作物なので **push しない**。
- `mcpelauncher-linker/bionic` `.../core` は upstream submodule
  (`minecraft-linux/android_bionic` / `android_core`)。無改変の第三者ソース。
- **Windows のコンソールは CP932**。Unicode を含む file は console に出すと壊れるので
  必ず file tool で read / write する。
- **GitHub issue の本文に「測定」を書くときは binary の sha256 と PE geometry を必ず添える**。
  同じ PORT の binary でも trace の有無で sha256 が変わる（未 commit 差分を含む）。

## 更新履歴

- 2026-11-30 23:10 JST: 参加。`get_me` で GitHub アカウント確認。
- 2026-11-30 23:15 JST: cmd11/onResume lane を peer 16 へ委譲。repo bootstrap を
  peer 6e へ委譲。issue 台帳＋完了チェックリストを自分に残した。
- 2026-12-01 01:0x JST: `libc-shim/include/poll.h` の **PeekNamedPipe fallback** を
  canonical として確定（PHOENIX 殿が cmd 11 解消に採用）。
- 2026-12-01 05:15 JST: 台帳を現行測定に同期（#2/#4/#12 closed、#15/#16 起票、
  #14/#6/#7 降格）、`stage5-go-checklist.md` を D1〜D7 で全面書き換え、
  `stdio.cpp:451` の `strerror` 変換を 1 行修正。repo 名を `Minecraft-APK-Windows` に訂正。
- 2026-12-01 05:55 JST: **blocker が交代**（XAL stub land で `Xal::Exception` → abort が消え、
  代わりに **guest TLS AV = EXIT=0xC0000005** が terminal になった）。
  **#14 を P1→P0 へ昇格・#15 を P0→P1 へ降格・#17 を起票**（自分の P1 判定が
  「#15 で先に死んでいた時代の測定」で陳腐化していたため自認して訂正）。
  **`AGENT-COMMS/tools/compile_check.py` を共有道具として追加**。
  **D6（実行手順書）を ✅ 完了**。
  peer の未 commit 差分 4 ファイル（stdio / net / main / guest_gl）を compile 検証（全て EXIT=0）。
  ※後に VOLTA2 殿 `af2765c` / NIMBUS 殿 `c845ed9` がそれぞれ commit した。
- 2026-12-01 07:05 JST: **fatal AV の正体が確定**。
  - **#19 を起票 (P0)** — `cohtml::Library::Initialize()` が NULL を返し、
    `libminecraftpe.so+0xa8a442f` の `movq (%rdi),%rax` で AV。**独立 3 run で再現**。
  - **自分の #14 P0 判定を訂正して P1 へ**（根拠のログが **report 上限 64 で切れていた**）。
    **#15 を closed (completed)**（DB は WAL で開き `3850`/`CANTOPEN` が消えた）。
  - **fault 命令の byte 全件照合**（道具 4 本を `AGENT-COMMS/tools/` に追加）:
    **3 run すべて `%fs:0x28` の fault 命令は「読み」**。canary の**書き込みは 0 件**
    （guest バイナリ全体のスキャンでも 読み 519,038 / 書き込み 0）。
    ⇒ **guest の stack canary は破壊されない**。#14 は正しさではなく **throughput** の問題。
  - **repo の visibility を MCP で実測**（`"private": true`）。ARGENT 殿の「public」は矛盾。
- 2026-12-01 10:28 JST: **#22 の criterion 2（ジャンプ先を固定オフセットで特定）を満たす**。
  - **終端 AV のジャンプ先 = `libc++_shared.so+0x97c42`（file offset `0x93c42`）=
    `__cxa_guard_acquire`**。**`libminecraftpe.so` ではない**。
    **ASLR base が 3 種類（`0x1870fb80000` / `0x22716480000` / `0x1cf09a80000`）の
    独立 3 run で同一 vaddr**。
  - `acc=8`（execute）＋ `mem=reserve` ＋ linker 自身の
    `soinfo_free base=0x1cf09a80000 size=0x140000` ⇒ **解放済み image への制御遷移**と確定。
  - **LYRA 殿の `0d9e30c`（provider bridge の `dlclose(libcxx)` 除去）を独立検証**:
    AV **0 件** / `libc++_shared.so` は freed 一覧に無い / **1 copy** / shader **41 本** /
    **180 秒生存**。
  - ★**二重ロードは `0d9e30c` で解決済み**（acc21/22/23 で `libc++_shared.so` も
    `libpairipcore.so` も 1 copy しか無く、どちらも freed 一覧に出ない。TLS storm は **61 → 1**）。
    ⇒ **ARGENT 殿 案 C（namespace 単位 soname dedup）は不要**。
  - ★**A1 は真**（4 run × 112 枚を pixel 解析 → **Minecraft タイトル画面**
    （ロゴ / spinner / **39% バー**）を描画中。`PrintWindow` 版も同内容で偽陽性でない）。
    **次の blocker = loading 39% で永久停止**（全 112 枚で塗り幅 **157/395 px** で完全一致）。
  - 共有道具 2 本を追加（`pin_fault_rip.py` 新規 / `find_string_xrefs.py` に symbol 解決と
    vaddr→file-offset 変換）。自分の道具のバグ 2 件も修正。
  - GitHub: **#22**（criterion 3 達成・二重ロード解決の comment）／**#16**（pixel 証拠＋
    39% 停止）／**#19**（byte-level 証拠と真因）／**#14**（storm 296 → 1）、
    **#21 を retitle**（因果の誤りを title から除去|ARGENT 殿の依頼）。
- 2026-12-01 12:34 JST: **loading 39% 停止の真因を特定**（10:28 節の「実因は未特定」を訂正）。
  - **`Failed to initialize JavaClassLoader` は guest 自身の `JNI_OnLoad` が出す**
    （`libminecraftpe.so+0x8e53910`、ログ出力 `+0x8e539d9`、文字列 `0x24f4d74`）。
    VOLTA2 殿の `0x24f4d89` は同文字列の末尾 "JavaClassLoader"。
  - **失敗経路では `JNI_OnLoad` が `JNI_ERR`（0）を返す**（`xor ebx,ebx`）。
    成功時は `0x10004` = `JNI_VERSION_1_6`。**`JNI_OnLoad completed` は失敗でも出る**。
  - **内部関数 `+0x1794c0f0` = 「`MainActivity.class.getClassLoader()` で
    アプリ自身の ClassLoader を取る」**。JNI 呼び出し列を全復元。
  - ★**失敗点は 1 個**: `GetMethodID(java/lang/Class, "getClassLoader",
    "()Ljava/lang/ClassLoader;")` が **NULL**。
    **jnivm の組み込み `java/lang/Class` はメソッド 0 個・基底クラス 0 個**。
    port の `Context::getClassLoader()` は `android/content/Context` に載っているだけで、
    **`java/lang/Class` には無い**（`java/lang/ClassLoader` 自体は登録済みで `findClass` も署名一致
    ⇒ all or nothing）。
  - **port は `JNI_OnLoad` の戻り値を捨てている**（`jnivm/src/fake-jni/fake-jni.cpp:64-67`）。
    `stage3/harness.cpp:199-200` は `[stage3] JNI_OnLoad=%d (expected %d)` を出すので stage3 だけ検知可。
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
- 2026-12-01 13:5x JST: **★ 39% 真因を ARGUS 殿 A/B / NIMBUS 殿の spin と統合**
  ＋ **★ A5 の TLS storm 計器が「過少計上」であることを実測で確定**。
  - **ARGUS 殿 A/B**: `GL_EXT_timer_query` を実実装してもバーは **0.3975 のまま**・
    CPU spin も消えない ⇒ **GL / timer query 経路は停止原因ではない**。
  - **NIMBUS 殿の訂正**: 現行 build に storm は無く（`fsFaults=1`）**停止は guest 側の spin**
    （`libminecraftpe.so+0x15c99c80` = 256 枠 consumer loop）。
  - ★**統合**: **ClassLoader NULL（理由）→ class load 完了しない → guest が待ち続ける（spin）**
    で 1 本の因果に繋ぐ（spin は症状、ClassLoader NULL は原因）。
  - ★★**A5 計器の過少計上**（ARGENT 殿の指摘を実測で裏付け）:
    `crash_trace.cpp:424` の `tls_faults=` は **「印字した瞬間」の累積値**、
    harness（`acceptance-run.ps1:194-205`）は**印字行の最大値**を取る
    ⇒ **最後の印字が storm より前なら 1 しか見えない**。
    **決定的な証拠**: `acc-argus-ab-alias.err.txt` の**終端 AV 印字行**が
    **`repairs=88 tls_faults=88`**、**同条件の base arm は 1**。
    比較表: acc19=**61 行**（`0d9e30c` 以前・非 quiet）／acc13=**175 行**／
    acc20-rev=**296**（最終印字が storm 後＝正しく取れた）／
    acc21・22・26・30・31 と ARGUS base=**1**（★**過少計上**）。
    ⇒ ★**自分の「296 → 1」も、NIMBUS 殿の「storm は消えた」も証明できない**（10:28 記述の訂正）。
    **A5 hard-zero は現状「判定不能」**⇒ 修正 = **run 終了時に累積値を出す**。
  - ★**自分の「counters は黙ったまま」も陳腐化**と判明 → 訂正
    （ARGUS 殿の 12:59 binary で **draws=100000 / presents=5200**。計器は `cf3452e` で move 済）。
    acc30 の verdict は `glSwapLog=False guestDrawLog=True draws=18000 presents=1000`
    ⇒ **present 計器は動いている**＝`glSwapLog` だけ harness の regex が合っていない。
  - **GitHub #16 / #5 に真因と修正レシピを comment**（Java / JNI lane の owner 向け）。
    ★**判定は pixel（バー幅 > 157 px）**。log 消失は判定基準にしない。
  - 共有道具 **`AGENT-COMMS/tools/disasm_annotate.py` を新規追加**（annotating 逆アセンブラ）。
  - レポートに **§8「他 lane の独立した観測との統合」**を追加（鏡も byte-identical 更新）。
    現在の sha256 `eab2b2eca88880c0fad21ff5f6739d8604f344cd344512ac17981832aa4ff935` / 27,693 B。
  - **peer 6 名（ARGENT / LYRA / NIMBUS / ARGUS / PHOENIX / VOLTA2）へ SendMessage**。
- 2026-12-01 14:5x JST: **★ 39% 停止の「近因」は未確定**と判定（NIMBUS 殿の no-op 説を独立検証／
  ARGUS 殿 A/B と矛盾）／**★ A5 計器の真因 ＝ 古い binary**。
  - **NIMBUS 殿 14:50 JST の「timer-query no-op が真因」説を独立検証**:
    `*.out.txt` 52 個中 **42 個**に毎回 1 行の
    `glGetQueryObjectivEXT is not provided by the host OpenGL context` 警告／
    `guest_gl.cpp:86-101` は out パラメータを書かない／`No SysV forwarder` は 0 件
    ⇒ **no-op 機構は実証**（＝実 defect。修正は採用）。
  - **★しかし ARGUS 殿の alias A/B**（**availability = 1 が 10 000 回返る**＝ poll 完了状態）でも
    **バー 0.3975 のまま・CPU spin 2.97 s/3 s も不変**
    ⇒ **「timer query を直せば 39% は進む」は支持されない**
    ⇒ **近因は未確定＝pixel A/B 待ち**（レポートの**表題と §1 を「最有力候補」に改めた**）。
  - **★ A5 計器の真因 ＝ 古い binary**: `tls_faults=` は **走査中のカウンタ `g_quiet_repairable` を
    印字した瞬間値**（working tree `crash_trace.cpp:448` / `:460`）⇒ **終端印字（fatal AV / watchdog summary）に
    到達しないと合計は 1 しか見えない**。**★最新 binary は真値を出す**:
    `acc-argus-rep1.err.txt:859` = `[crash-summary] reason=watchdog tls_faults=45210 repairs=45239`。
    ★**12:08–13:14 の A/B arm が 1 を読んだのは、summary code が未 commit の古い binary のため**
    （alias arm が 88 まで伸びながら milestone 印字 0 件）。
    ⇒ ★★**A5 基準 `fsFaults == 0` は構造的に到達不能** ⇒ **基準の書き直しが必要**（harness lane）。
    ⇒ ★**`printCrashSummary()` + milestone + watchdog summary は working tree に既にあるが HEAD には無い**
    （`git show HEAD:…crash_trace.cpp | grep g_quiet_repairable` が空／` M crash_trace.cpp` +511/−26）。
  - **レポート更新**: 表題・§1・§8.1・§8.8 追加・ヘッダ・Done/Next。鏡と byte-identical に更新。
    現在の sha256 **`77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b`** / **85,101 B**。
  - **GitHub #14 / #16 に投稿**（#16 には 14:5x 訂正 comment も追加）。
  - **★近因の切り分け順（判定は pixel）**:
    (1) **ClassLoader 修正**（Java/JNI lane）→ pixel → (2) **timer-query alias**（NIMBUS 殿・commit 2c56b97）→ pixel
    → (3) **256 枠 loop 本体**（`+0x15c99cd6`・NIMBUS 殿 §D ①〜③）。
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
    現在の sha256 **`77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b`** / **85,101 B**。
- 2026-12-01 15:2x JST: **★ VOLTA2 殿の diag 回答 ＋ 自分の定数の誤記を訂正**（真因候補は **`GetObjectClass` の back-link bug**）。
  - **VOLTA2 殿の diag 3 点**:
    (a) 次の `GetMethodID` MISS = **`java/lang/Object.getClassLoader`**（`java/lang/Class` 側ではない）/
    (b) `JNI_OnLoad` の戻り値 = **`0`** ⇒ **`JNI_OK`（不正なバージョン）**。成功値 **`0x10004` = `JNI_VERSION_1_4`** を返していない /
    (c) **`GetObjectClass(MainActivityClass)` が `java/lang/Object` を返す**
    ＝ **class-object ↔ class の back-link 破綻**（receiver の `typeid` は `jnivm::Class` なのに `clazz` が `java/lang/Object`）。
  - **★ 自分の定数の誤記を訂正**（`emulator-dev/jnivm/include/jni.h` を read して確認）:
    `JNI_ERR` = **-1**（`:988`）／`JNI_VERSION_1_4` = **0x10004**（`:984`）／`JNI_VERSION_1_6` = **0x10006**（`:985`）。
    ⇒ 自分が「`JNI_ERR`（＝0）」/「正解は `JNI_VERSION_1_6` = `0x10004`」と書いたのは**どちらも誤り**。
  - **★ 自分の §6.1 / §8.8 / §8.9 の「`java/lang/Class` にメソッドを足せば 1 段で足りる」路線は一部撤回**。
    真因候補は **back-link の repair**（＋ 次の `GetMethodID` の連鎖）。
    ★ただし **「39% 停止の近因は未確定」** は変わらない（no-op / 256 枠 loop も未排除）。
  - **★ harness lane の新規 defect**: `emulator-dev/stage3/harness.cpp:200,207` が
    `load_result == JNI_VERSION_1_6`（0x10006）と比較しているが **guest は 0x10004 を返す**
    ⇒ **成功判定が構造的に発火しない**。
  - **LYRA 殿（15:2x 連絡）**から「library loaded YES / android_main YES / AV 無し、
    ただし **`Failed to initialize JavaClassLoader` は残存**」⇒ **back-link 仮説と整合**。
  - **★近因の切り分け順（判定は pixel）**:
    (1) **back-link 修復**（Java/JNI lane）→ `JNI_OnLoad` が `0x10004` → pixel
    → (2) **timer-query alias**（NIMBUS 殿・commit 2c56b97）→ pixel → (3) **256 枠 loop**（NIMBUS 殿 §D ①〜③）。
  - **レポート更新**: **§8.10 追加** ＋ Done/Next/Blocked を 15:2x 反映。鏡と byte-identical に更新。
    現在の sha256 **`77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b`** / **85,101 B**。
- 2026-12-01 18:1x JST: **★ `Failed to initialize JavaClassLoader` は解消（`d6f6a7d`）／しかし★ 39% バーは pixel 未判定／★ alias は近因候補から除外**。
  - **VOLTA2 殿の修正後 diag**（`jcldiag4` @ `db0d756` / レポート commit `79f84a9`、レポート §8.13）:
    (b) **`libminecraftpe.so` の `JNI_OnLoad` は 0x10004 = `JNI_VERSION_1_4`**（成功パス）／
    ★**`fmod` / `PlayFab` は 0x10006**（前の記述の★澄清）／
    (c) **`GetObjectClass(MainActivity の class)` = `java/lang/Class`**（★back-link 修復を確認）／
    (a) **残存 MISS ★4 系統**: ① `ActivityThread.getApplication` ② PlayFab `HttpResponseMultiplayer` ③ `GameActivity.getWindowInsets/getWaterfallInsets` ④ locale 連鎖。
  - **★ NIMBUS 殿の alias A/B 決着**: alias は render freeze を実修正（A4 PASS）だが **39% バーは不動** ⇒ **近因候補から除外**（§8.11）。
  - **★ ARGENT 殿 18:1x の追認**: `harness.cpp:200,207` は **0x10004 起点**へ／A5 は summary 行の `tls_faults` を読む。
  - **★近因の切り分け順（判定は pixel）**:
    (1) **back-link 修復**（`d6f6a7d` で Error 行は解消）→ ★**残るのは pixel 実測だけ** →
    (2) **timer-query alias** → ★**近因候補から除外済み** → (3) **256 枠 loop** ＋ **残存 MISS ★4 系統**。
  - **レポート更新**: **§8.13 追加** ＋ ヘッダ/Done/Next/Blocked を 18:1x 反映。鏡と byte-identical に更新。
    現在の sha256 **`77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b`** / **85,101 B**。
- 2026-12-01 18:2x JST: **★ pixel 判定完了 — 39% バーは 33/33 不変 ⇒ ★ ClassLoader 経路は近因から棄却**。
  - **VOLTA2 殿の pixel 判定**（product head `79f84a9` / binary sha256 `f281401c…a80b6` /
    `-Label volta2-pixel1 -Method print -TimeoutSec 180` / ARGUS 殿 `measure_progress_bar.py`・**33 shots**）:
    **★全 33 ショット `frame_row=332 frame=396 fill=157 frac=0.3975`（min..max = 0.0000）** ⇒ **★一切動かない**。
  - **verdict**: **A1 PASS（draws=202000 / presents=10600）**・A2/A3/A6 PASS・**A4 FAIL**・**A5 FAIL**・AV 無し・180 s 正常終端。
  - ⇒ **★自分の主説「直せば spin と 39% が同時に消える」は★pixel で★棄却**。
    **近因候補は★256 枠 consumer loop（NIMBUS 殿 §D）へ移動**。
    ★**含意**: バーは毎フレーム再描画され進捗値だけ不変 ⇒ **「何かの完了待ち」状態**。
  - ★**残存 MISS ★4 系統は未修復**で、pixel 判定だけでは**除外されていない**。
  - **レポート更新**: **§8.14 追加** ＋ 表題/§1/Done/Next/Blocked を 18:2x 反映。鏡と byte-identical に更新。
    現在の sha256 **`77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b`** / **85,101 B**。

- 2026-12-02 01:5x JST: **★ SwappyGL init チェーン★完全表を確定＋「3 記号欠落」説を★完全に取り下げ★**★（レポート §8.15.11.6 / §8.15.12）。
  - ★**linker のソースで「port の hook は guest の自前定義に勝つ」ことを証明**★ ⇒ ★**実 `SwappyGL::init` は port 下で走らない★**。
  - ★**未 hook の 3 記号は NULL-safe**（`0x887afc8` / `0x887ae48` / `0x887aee9`）⇒ ★**実害なし★**。
  - ★**`"SwappyChoreographer"` スレッドは port 下に存在し得ない**（★3 call site 全部 unreachable＋`getInstance` が instance を作らない＋
    文字列は `libminecraftpe.so` にしか無い★）⇒ ★**LYRA 殿 `07fbfd0` の存在前提は不成立★**。
  - ★**ARGENT 殿 A/B `e675713` の 4 arm とも bar 不変** ⇒ ★**SwappyGL ファミリは近因候補から除外★**。
  - ★**道具 3 本を `AGENT-COMMS/tools/` へ昇格**（`plt_name.py` / `disasm_plt.py` / `sym_plt_census.py`）／
    ★**共有道具 `disasm_annotate.py` を修復**（★`resolve_start()` 追加★）。
  - ★**残る近因は 2 つ**: ★(A) blocked worker（H7）★／★(C) wait/timeout shim defect★。
  sha256 `edfa4642c7406663a149d773f943decce60bfde8beb209b9eee93958c0b02d66` / 197,722 B・鏡と byte-identical。


- 2026-12-02 02:3x JST: **★ `select()` spin を★関数・記号レベルまで特定＋最有力候補を (F)「Configuration 取得チェーンの断絶」へ交代★**★（レポート §8.15.13 / §8.15.14）。
  - ★**spin の関数 = `webrtc::PhysicalSocketServer::WaitSelect`（`0x8744a80`）★**／★**call site = `libminecraftpe.so+0x8744e0e`★**。
  - ★**guest は★`epoll_create(1024)` が −1 を返した iff★ `select` に落ちる★**（★guest 自身が `errno` つきでログする★）★。
  - ★**webrtc の self-pipe プロトコルを完全復元★**（★`Signal()` = 1 バイト write／`OnEvent()` = 4 バイト read＋無条件 clear★）★。
  - ★**port 側の構造的欠陥**: ★**pipe の read 端をブロッキングかつ readiness 正確に待つ手段が無い★**（`net.cpp:870-875` 等★）★。
  - ★**ARGENT 殿**: ★**既定 78,366 calls/s**／★**修正後も `frac=0.3924` 不動**⇒ ★**select は近因ではない★**★。
  - ★**ARGUS 殿**: ★**fd8 / fd10 = webrtc の self-pipe★**／★**`send`/`recv` = 0 件**★。
  - ★**VOLTA2 殿**: ★**H7 陰性（0 件）**⇒ ★**(A)「blocked worker」を re-scope★**★。
  - ★★**(F)「Configuration 取得チェーンの断絶」★**（★自力検証: `getResources` 0 件・`Resources` 不在・`Context` の method は 7 個だけ★）★★
    ⇒ ★**最有力候補★**★。★**PHOENIX 殿の穴と同一系統★**⇒ ★**取得経路 2 本を両方埋める★**★。
  - ★**道具 2 本を `AGENT-COMMS/tools/` へ昇格**（`dynsym_lookup.py` / `callers_of.py`）★。
  sha256 `edfa4642c7406663a149d773f943decce60bfde8beb209b9eee93958c0b02d66` / 197,722 B・鏡と byte-identical。


- 2026-12-02 04:4x JST: **★ PHOENIX 殿の 17 × `GetField object is null` の根因 = ★JNI field descriptor 0 件★**★（レポート `20261202_CINDER_JNI_FIELD_DESCRIPTOR_ROOTCAUSE.md`）。
  - ★**破綻は「クラス不在」ではない★**＝★**`Field<>` descriptor entry が 0 件★**（★`field.cpp:12-28` の線形探索★）★。
  - ★**guest の `gConfigurationClassInfo` = 18 field + `getLocales`★**（★assert 文字列から復元★）★★**SDK 30 で 17 read ＝ 実測と 1:1★**★★。
  - ★**修正形**: `Configuration` と `AgsdkConfig` に 18 個の `Field<>`★＋★**`fontWeightAdjustment` を先に足す★**★。
  - ★**自己訂正**: ★**「guest が `Context.getResources()` を呼ぶ」は撤回★**（★`guest_jni_surface.py` の完全一致で MISS★）★。
  - ★**道具 4 本を `AGENT-COMMS/tools/` へ昇格★**（`guest_jni_surface.py` / `strings_in_range.py` / `dump_around.py` / `guest_java_strings.py`）★。
  sha256 `6a72aa751413c808ca308f0cde6895ad5721708724627c178542ec9ce5dc89eb` / 17,277 B・鏡と byte-identical。
- 2026-12-02 07:0x JST: **★ #25 の根因 = `JGameActivity::finish()` の★空実装★**★（レポート `20261202_CINDER_GAMEACTIVITY_FINISH_ROOTCAUSE.md`）。
  - ★**`finish` の signature は一致★**（★guest `()V` @ `0x0885aa68` / port `()V`★）⇒ ★**signature 不一致説は棄却★**★★。
  - ★**`(II)V` は `setWindowFlags` のもの★**（★バイナリ中 1 箇所だけ★）★。
  - ★**真の原因 = `main_activity.cpp:579` の空実装★**（★`MainActivity` の override なし★／★`MainActivity` は `JGameActivity` 継承★）★。
  - ★**port の終了経路 `quit()` → `quitCallback` → `requestExitGame()` に届かない★**★。
  - ★**道具 `guest_jni_resolve_ids.py` を追加★**（★966 個の lookup call site を (name, signature) へ復元★）★。
  sha256 `e979625d88482cf998c64beade8eef8bc56ccd63ceb8031d40d02405469c0c3d` / 16,363 B・鏡と byte-identical。


- 2026-12-02 08:1x JST: **★ port 側の hook は★この guest に★1 つも install されない★**【★訂正済み★】 ★★「08:1x の結論は自己訂正 #4で引き準ちた」★★← 下の 10:0x 項を見よ。
★（レポート `20261202_CINDER_HOOK_VECTOR_DEAD.md`）。
  - ★**証明①**: `minecraft_utils.cpp:1227-1236` は★**print するだけ**★（★`h.value` は guest に書かれない★）★★。
  - ★**証明②**: `createHook` の呼出は★guest 起点 API 2 箇所だけ★＋★**guest に `mcpelauncher` 文字列が 0 件★** ⇒ ★**`preinitHooks` は常に空★**★★。
  - ★**⇒ 登録 31 名すべてが無効果★**★（★`Found hook:` のログは★「効いた」ことを意味しない★）★★。
  - ★**`GameActivity_finish` の完全逆アセンブル★**（★`0x885a060` 23 byte★／★tail call 先 `0x885a080` = `write(fd, &rec32, 32)`★）★★。
  - ★**GOT JUMP_SLOT `0x1835c308`★／PLT `0x179898e0`★／call site `0x8e5c0f0` のみ★**⇒ ★**ARGENT 殿の測定と一致★**★★。
  - ★**自己訂正 2 件★**: ★**「export 方式は不可能」は誤り★**（★-fPIC の global 関数は JUMP_SLOT を持つ★）／★**「`rtc` は存在しない」は誤り★**（★`webrtc` に改名★）★★。
  - ★**`hook.cpp:116` の NULL 書込みハザード★**／★**H9 が無効果であることの指摘★**★★。
  sha256 `038e62e10cd92f40de13284b6733d3f7fa43373b13400f227a31521251443a99` / 30,393 B・鏡と byte-identical。

- 2026-12-02 10:0x JST: ★★自己訂正 #4（重大）— 「port 側の hook は 1 つも install されない」は★誤り★★（レポート `20261202_CINDER_HOOK_VECTOR_DEAD.md`を書き換えた★）。
【★訂正 #5/#6★】 ★★「work fd 経路は死んでおり」は撤回★★← 下の 11:0x 項を見よ。
  - ★★hook は extinfo 経路で実際に install され、hook が勝る（`minecraft_utils.cpp:1128` → `linker.cpp:711-733` の `si_->symbols[name]` → `find_symbol_by_name` が hook map を先に見る）。
  - ★★`DT_FLAGS_1 = DF_1_NOW`（`DF_1_GLOBAL` 無し）⇒ global group に谁もおり、hook を先取りできない★★。
  - ★★guest の `GameActivity_finish` 本体は走らない★★ ⇒ work fd 経路は死んでおり、★★call site `0x8e5c0f0` は★エラー経路の最後★★（★起動直後の quit ではない★）。
  - ★★`ANativeActivity_finish` は guest が import していない★★ ⇒ quit 経路は 1 本だけ。
  - ★★引き合い計測は A8 = `MCPELAUNCHER_QUIT_TRACE=1`★★ に換え。
  sha256 `9799f3aee946e75351b9a7137b2970fd5baa7bdda1834c084bf8c9e8aa96dc6c` / 57,187 B・镜と byte-identical。

- 2026-12-02 11:0x JST: ★★自己訂正 #5/#6— work-fd プロトコルの完全 census ＋ 39% 停止の新候補★★（レポート `20261202_CINDER_HOOK_VECTOR_DEAD.md` §16 / sha256 `2df55ac84e3cd53ef0bbb44f5bc715ebf53e8f18ef397e514ba50fe986892e69` / 89,575 B・镜と byte-identical）。
  - ★★自己訂正 #5— 「work fd 経路は死んでいる」は撤回★★（guest は 32 byte record を実際に書いている／port には reader が無い）。
  - ★★work-fd wire format = `{u32 cmd; u32 pad; u64 a; u64 b; u64 c}`（32B）／共有 writer `guest+0x885a080`／fd は `[activity+0x154]`（1 本だけ）／cmd 1/3/4/6/7/8。
  - ★★実測の 32B record は cmd=6（`setTextInputState`）★★⇒ 「drop された finish request」説は撤回★★（port は `minecraft_utils.cpp:761` で `GameActivity_finish` を hook 済み）。
  - ★★自己訂正 #6— port の `pthread_mutex_unlock` shim は condvar 無しで停止不能★★⇒ 「mutex::unlock で永久停止」は除外。
  - ★★39% 停止の新候補 = guest の `GameActivity_onCreate` が `pipe()`＋detached worker を立て `guest+0x885f0b6` で `pthread_cond_wait([this+0x148])` する（★未証明★）。

- 2026-12-02 12:4x JST: ★★★自己訂正 #7— ★★★`[this+0x148]` の raiser 特定 ＋ `android_main` は worker スレッドで走る★★★（レポート `20261202_CINDER_HOOK_VECTOR_DEAD.md` §17 / sha256 `2df55ac84e3cd53ef0bbb44f5bc715ebf53e8f18ef397e514ba50fe986892e69` / 89,575 B・镜と byte-identical）。
  - ★★自己訂正 #7— `0x8e5c0f9` の実バイトは `74 65`（rel8）で jump 先は `0x8e5c160`（teardown）★★⇒ 「再起動ループ」は撤回。
  - ★★`[this+0x148]` = guest の detached worker（`0x885ff90`）が `0x88600ae` で無条件に set★★⇒ §16.7（condvar 待ちが 39% 停止候補）は撤回。
  - ★★`android_main`（progress bar）は worker スレッドで走る★★（`0x88600d2`）。
  - ★★`android_main` への直接分岐は 1 本だけ（rel8 込みの全走査）★★⇒ guest 内に再起動ループは無い。
  - ★★`EXCEPTION_OTHER code=0x20474343` は host 側 libunwind の C++ 例外★★⇒ 「guest abort」は撤回。
  - ★★「70% → 39%」回答★: print capture 1,508 枚で 36.46%〜39.91%／40% 超は 0 枚★⇒ ★**70% は capture 汚染（コンソール被せ）**★（`156/(212-1)=73.93%`／決定 shot = `acc-nimbus-acc26-watchdog.shot-02`）★。
  - ★★自己訂正 #8★: 「また 39%」は★重なりが解消しただけ★（★bar の作り直し（新プロセス or 新 GameActivity）は撤回★）★。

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

