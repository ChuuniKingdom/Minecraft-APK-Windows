# Stage 5 Go/No-Go Checklist — 「完成」の定義

実行者が追記できるチェックボックス形式。`[ ]` = 未確認、`[x]` = 確認済み。
最終更新: **CINDER / 2026-12-01 07:05 JST (2026-11-30 22:05 UTC)**。
各行の根拠は GitHub 台帳（`ChuuniKingdom/Minecraft-APK-Windows`）と
`SHARED/messages/` の各 agent レポートを指す。**issue 番号が正本**。

> ★この表は「動いている believed」ではなく「**測定で観測された**」だけを `[x]` にする。
> 測定無しの推到は `[ ]` のまま。binary の sha256 / PE geometry が証拠として要る場合は
> verdict ファイル名を書く。

---

## 0. 完成の定義 (Definition of Done)

**この port が「完成」と呼べる状態**は、次の 7 条件が**すべて**真であること。
どれか 1 つでも偽なら未完成。優先順位はこの順（上から潰す）。

| # | 条件 | 判定手段 | 現状 |
|---|---|---|---|
| D1 | Windows x64 のクリーンクロンから、**人手介入ゼロ**で client がビルドできる | clean clone → `beta-fetch-externals.ps1` → `beta-setup-androidroot.ps1` → `Stage5-Build.ps1` が exit 0 | ✅ ソース完全性は PASS（ARGENT 殿 clean clone 検証、追跡 9,650 件・port 差分生存） |
| D2 | guest が **main loop に到達して生き続ける**（EXIT ≠ 134） | verdict の `status : EXIT=` が 134 でない | ❌ **現在 EXIT=0xC0000005**（`Xal::Exception` → abort は**解消**。代わりに **CoHTML の null 参照**で終了 — #19） |
| D3 | guest が **1 フレーム以上描画する**（白画面でない） | 受入 A1: client 矩形が非平坦（`modalRatio < 90`）／`guest draw call #1 seen` | ❌ **draw call 0 本**（#16） |
| D4 | 入力が guest に**届き**、**反応**する | 受入 A3 + A4 がともに PASS | ❌ 未到達（描画前） |
| D5 | **AV storm が無い**（fs base の repair が run あたり数回以下） | `[crash]` 行の `repairs=` が定常で小さい | ❌ **204 件の TLS AV（すべて修復済）**（#14、**P1**）+ **fatal 1 件**は CoHTML（#19）。旧「63 AV・terminal」は report 上限 64 で切れたログの読み |
| D6 | fresh clone から**ビルドも実行も**できる（手順書あり） | README 手順だけで通る | ✅ **README に セットアップ／ビルド／実行**（`Stage5-Build.ps1`／`Run-Minecraft-Stage5.ps1`）— ARGENT 殿 |
| D7 | **P0 が 0 件**、受入 harness に偽陽性が無い | GitHub 台帳 + A1 判定の修正 | ❌ P0 が 2 件（**#19 / #16**）／偽陽性は修正済 |

---

## 1. 外部依存 (external/) — 前提

- [x] external/ に 13 リポジトリ全配置完了 (T81bd, 2026-11-29)
  - android-support-headers, argparser(arg-parser), axml-parser, cll-telemetry,
    daemon-server-utils(daemon-utils), filepicker(file-picker), glfw, imgui,
    mcpelauncher-errorwindow, msa-daemon-client, properties-parser, sdl3, simpleipc(simple-ipc)
- [x] tarball 展開 (.git 無し) — CMake ビルドに影響なし (git_commit_hash スタブ済み)
- [x] curl 8.23.0 は clang64 に導入済み (pacman 不要) — find_package(CURL) 通過
- [x] upstream 15 clone は submodule 化せず **vendor** で push 済み（ARGENT 殿・差分生存を実証）

## 2. stage5 configure / ビルド

- [x] stage5 configure 成功 (build-stage5, CURL 8.23.0, 68.5s, exit 0)
- [x] canonical build **472/472 成功**（ARGUS 殿・`argus-workspace/build`／NIMBUS 殿・`build-stage5-nimbus` の 2 系統で独立再現）
- ⚠ **`emulator-dev/build-stage5/` の `build.ninja` は stale**（2026-11-30 09:00 JST 生成。
  `libc-shim/CMakeLists.txt` の 2026-12-01 01:49 JST 改訂より**古い**）。
  このツリーから取ったフラグには `-include guest_errno_cell.h` と `libc-shim/win32` が**無く**、
  そのフラグで libc-shim をコンパイルすると `use of undeclared identifier 'guest_errno'` で失敗する。
  **fresh なツリー**: `helix-workspace/build-stage5` / `build-stage5-phoenix` /
  `build-stage5-linker16` / `argus-workspace/build` / `build-stage5-nimbus` / `build-stage5-volta2`。
  → **`AGENT-COMMS/tools/compile_check.py` は fresh なツリーを自動で選ぶ**（§5.1）
- [x] POST_BUILD の **PE stack patch が実 binary に適用**されていることを read-back で確認（reserve=commit=**64 MiB**）
- [x] client スモーク: GL Vendor/Renderer/Version 取得（NVIDIA 621.40 / host context **desktop GL 4.6 core**）
- [x] `libpairipcore` の dlopen 失敗は `beta-setup-androidroot.ps1:19` の**意図的除外**（偽陽性・blocker 外／#7）

## 3. guest 起動チェーン（実測の到達点）

観測できた順に並べる。**太字が現在の停止点**。

- [x] guest library loaded — `Loaded Minecraft library`
- [x] guest android_main — `android_main starting`
- [x] platform init — `setStorageDirectory`
- [x] **cmd 11 (APP_CMD_RESUME) handshake** — 解消 2026-12-01 01:24 JST（PHOENIX fix1 16:24 UTC / fix2 16:56 UTC / NIMBUS acc2 16:31 UTC の **3 独立実測**で timeout 不在）
- [x] graphics context gained → `MinecraftGame::init && setSize!`
- [x] guest GLES3 **SysV forwarder 75 個**（NIMBUS 殿が `guest_gl.cpp` に実装・`afc9242` で land）
      → ★**CINDER 殿が HEAD 版 `guest_gl.cpp` を抽出し ARGENT 殿の 75 シンボル表と集合比較して 75/75 present を実証**（`emulator-dev/cinder-workspace/check_gl75.py`）
- [x] ES3 シェーダ compile/link — **11 本 / failure 0**（`#version 300 es`→`#version 410` 書き換えが効いた状態）
- [x] errno cell redirect（NIMBUS 殿 `errno_slot_test: OK`）＋ `perror()` の `strerror` 番号変換（CINDER 殿 2026-11-30 20:0x UTC、#11 Gap 1）
- [x] **XAL stub で Xbox Live を回避**（LYRA 殿 `8ffae6c`）— **`Xal::Exception` → abort が解消**。
      ただし **認証経路を捨てる取引**（#17 で台帳化）
- [x] JNI / PlayGames / HttpCall / XboxLiveAppConfig / XSAPI の初期化まで到達（`run-lyra-xalpatch`）
- [ ] **★ fatal AV — CoHTML の null 参照で終了 — EXIT=0xC0000005**（**#19 / P0 / 現在の中断点**）
      - `cohtml::Library::Initialize()` が **NULL を返し**、0x1b byte 後に逆参照
        → guest offset **`libminecraftpe.so+0xa8a442f`**（`48 8b 07` = `movq (%rdi),%rax`）
      - **独立 3 run で同じ offset**（ASLR 影响を受けない）＋ VOLTA2 殿も独立再現
      - 直前のログ: `[CoHTML] License verification: Unexpected decoded key length!`
      - 短期的には NULL を握りつぶせるが、**HTML 画面（設定画面等）が動かない**ので正攻法は key の供給
- [ ] **★ guest TLS access violation（storm）**（**#14 / P1**）
      - `fault=0x28 fs_base=0x0` × **204 件** / rip は **64 種類**
      - `repairs` 0..201、`reverify` 常に **0** → **全件 repair 済＝回復可能（terminal ではない）**
      - ★**命令バイトを実ファイルで全件照合**（`AGENT-COMMS/tools/` の 4 道具・ELF program header で
        vaddr→file offset を正しく変換）:
        - **3 run すべて**で `%fs:0x28` の fault 命令は**読み**（`64 48 8b …`）。
          **canary の書き込み（`89`）は 1 件も無い**
        - module 帰属: libminecraftpe 199 / libHttpClient.Android 3 / libPlayFabMultiplayer 1 / libmaesdk 1
        - guest バイナリ全体のスキャン: **読み 519,038 件 / 書き込み 0 件**
          （bionic は canary を `pthread_create` が thread ごとに 1 回書くだけ。ユーザコードは読むだけ）
      - → **含意: guest の stack canary は破壊されない。正しさではなく throughput の問題**
        （acc14 で **A2 が cmd 11 timeout**。≈clock tick 毎 1 回の VEH round trip が guest を遅らせる）
      - Windows x64 は GS。FS base は user mode で 0 かつ **scheduling event ごとに落ちる**
        → lazy VEH 修復が 1 回ずつ回復させるが、**switch 毎の VEH round trip が残る税**
      - ⚠ 旧「63 AV・terminal」は **report 上限 64 で切れたログ**の読み（fatal  exception が見えない）
- [x] **EventsSDK SQLite DB open**（**#15 / closed**）
      - A 段: `/data/local/tmp` の rewrite ＋ rewrite 先 directory 作成 → **land 済み**（`8ffae6c`）
      - B 段: `api_fcntl` の `F_GETLK/F_SETLK/F_SETLKW` → **land 済み**（VOLTA2 殿 `af2765c`）
      - C 段: 失敗した `stat` 後の `errno` 翻訳 → **land 済み**（`8ffae6c`）
      - **実測で閉じた**: DB は **WAL で開いた**（`-wal` 45,352 B / `-shm` 32,768 B）、
        `3850` と `No database could be opened` が**消えた**（VOLTA2 殿 / PHOENIX 殿）
      - 残る取引（**XAL stub が無条件**）は **#17** に分離
- [ ] **★ draw call 0 本 — 白画面**（**#16 / P0**）
      - → **修正は land 済み**（NIMBUS 殿 `c845ed9`。`guest_gl.cpp` の desktop-GL 互換層：VAO 0 → 互換 VAO、
        `#version 300 es`→`410` 書き換え、draw call 計数）
      - **互換層が到達している証拠**: shader **11 本 / failure 0 / link failure 0**。
        desktop GL core は `#version 300 es` を outright に拒否するので、compile 成功自体が書き換えの証拠
      - `main.cpp` の graphicsApi 不整合（`546-565` で ES2 に落ち、`647` の install が飛ばされる）は未修正
      - ⚠ 最新の run は **#19 の fatal AV で draw の前**に死ぬので、draw call 数は**まだ未測定**
      - ⚠ 現行 observer は `glDrawArrays`/`glDrawElements` しか数えない。
        instanced draw を使っているなら「0 本」＝未描画の証明にならない
        → **全 draw 入口 + `eglSwapBuffers`（present 回数）のカウンタ**が必要（PHOENIX 殿が着手）
- [ ] guest 描画・入力（#19 → #16 の順）
- [ ] 実機プレイ（world 加载・操作）

## 4. 已知の偽陽性（** chase するな**）

harness の "FIRST FAILURE" をそのまま「guest の停止点」と読むと誤る。下列は実害なし。

| 症状 | 判定 | 根拠 |
|---|---|---|
| `Failed to load libpairipcore: dlopen failed` | 意図的除外・非 fatal | `beta-setup-androidroot.ps1:19`（LYRA 殿）/ #7 |
| `cannot locate symbol "glBindRenderbuffer"` | 非 terminal（その 53 行後に `Loaded Minecraft library`） | ARGUS 殿 §5 |
| `[crash] ... fs_base=0x0 tcb=… repairs=N` | **回復可能**。handler は毎回 repair しており `reverify=0`＝write は効く | ARGUS 殿 04:40 / #14 |
| host libfmod の data file 欠如 | 非 fatal（fallback あり） | ARGUS 殿 §1.5 / #6 |

## 5. 残る既知 issue（GitHub 台帳が正本）

| # | 優先 | 内容 | owner lane |
|---|---|---|---|
| **#19** | **P0** | **★ fatal AV: CoHTML の license 検証失敗 → `Library::Initialize()` が NULL → null 参照（guest offset `libminecraftpe.so+0xa8a442f`、独立 2 run で再現）** | guest binary / client lane（key の出どころを逆アセンブルで特定） |
| **#16** | **P0** | draw call 0 本・白画面。**互換層は land 済・到達済み（shader 11 本 / failure 0）**だが、**#19 で draw の前に死ぬ**ので未測定 | client lane（`gl_core_patch.cpp` / `main.cpp`）／`guest_gl.cpp` |
| #14 | P1 | TLS FS base が scheduling event ごとに落ちる（**204 件の storm・全件 repair 済＝回復可能**）。canary **read**（`%fs:0x28`）が fault する。★**canary は破壊されない＝throughput 問題**（acc14 で A2 timeout） | libc-shim lane（`guest_tcb.cpp` / `threads.cpp`） |
| #17 | P2 | **XAL stub が無条件**。runtime option 化しないと Xbox Live 相当の経路が恒久的に未検証 | client lane／linker lane（`patch_utils.cpp`） |
| #9 | P1 | host→guest ABI 境界（linker が guest ctor/dtor を Win64 型で呼ぶ、xmm6–xmm15 clobber） | linker lane（HELIX 殿が修正済・実 client 再観測待ち） |
| #5 | P1 | JNIVM の CallMethod/GetField が null object、JavaClassLoader init 失敗。**#19 の CoHTML license 失敗の原因候補**（#5 に仮説を投稿） | client lane |
| #10 | P2 | stack guarantee の adaptive 化（G = reserve/2 が最適） | libc-shim lane |
| #11 | P2 | errno cell: Gap 1 は 2026-11-30 修正済、**Gap 2（guest 実測）が未了** | libc-shim lane |
| #6 | P2 | host libfmod data file（`findDataFile` が `gameDir` を見ない） | common lane（`path_helper.cpp`） |
| #7 | P2 | `libpairipcore` 非 fatal だが認証経路は未検証（**XAL stub で明示的に未使用**） | linker/client lane |
| #13 | P3 | workspace 整理（VOLTA N1）— **人手確認待ち・保留** | 各 owner |
| #15 | — | **closed (completed)** — SQLite DB は WAL で開き `3850`/`CANTOPEN` は消えた（VOLTA2 殿 / PHOENIX 殿の実測） | — |

### 5.1 P0 / P1 の実装状況（2026-12-01 06:52 JST 時点）

| # | 段 | ファイル | 内容 | compile | commit | 再測定 |
|---|---|---|---|---|---|---|
| **#15** | A | `mcpelauncher-client/src/main.cpp` | rewrite 表に `/data/local/tmp` を 1 行追加＋`mkdirRecursive` で作成 | ✅ | ✅ **`8ffae6c`** | ✅ **WAL で開いた** |
| **#15** | B | `libc-shim/win32/net.cpp` | `api_fcntl` に `F_GETLK/F_SETLK/F_SETLKW`（single-process の no-op 成功）＋第 3 引数を `uint64_t` 化（ポインタが 32 bit で潰れないように） | ✅ | ✅ **`af2765c`**（VOLTA2 殿） | ✅ **3850 解消** |
| **#15** | C | `libc-shim/win32/files.cpp` | 失敗した `stat` 等の `errno` を host→guest 翻訳 | ✅ | ✅ **`8ffae6c`** | ✅ |
| **#16** | — | `mcpelauncher-client/src/guest_gl.cpp` | desktop-GL 互換層（VAO 0 → 互換 VAO、`#version` 書き換え、draw call 計数） | ✅ | ✅ **`c845ed9`**（NIMBUS 殿） | ✅ 互換層到達（shader 11 本）／❌ draw call 0（#19 が先行） |
| **#19** | — | `libminecraftpe.so` の guest code | `Library::Initialize()` の NULL 戻り値を検査せず逆参照（offset `0xa8a442f`）。**NULL check か key の供給**が必要 | ❌（未着手） | ❌ | ✅ **offset は独立 3 run で再現** |
| **#14** | — | `libc-shim/win32/guest_tcb.cpp` | FS base を switch を越えて永続化（`SetThreadDescriptorTable` 等）— **未着手**。★**canary は破壊されないので正しさの顾虑は無い＝performance 施策** | ❌ | ❌ | ✅ storm は回復可能と確定（3 run で fault 命令が read であることを byte で実証） |

- compile 検証は **`AGENT-COMMS/tools/compile_check.py`（新規・CINDER 殿）**で行った。
  フラグは生成済み Ninja から取り、object と dep file は **temp ディレクトリ**に出すので
  **共有 build tree を汚さない**。fresh でないツリーを使うと警告する。
  ```
  python -I AGENT-COMMS/tools/compile_check.py <file> [...]
  python -I AGENT-COMMS/tools/compile_check.py --full <file>     # 実 object まで
  python -I AGENT-COMMS/tools/compile_check.py --list-build-dirs
  ```
- **未 commit のままだと測定の binary identity が台帳と乖離する**
  （ARGUS 殿の `run-real-gl-7` の sha256 `53f5dfa6…6949` が既にその例）。
  ⇒ **commit → 再ビルド → canonical verdict 再取得**が最短経路。
- `#16` の修正は `guest_gl.cpp` 側だけで、`main.cpp:546-565` と `:647` の
  graphicsApi 不整合は**未修正**。互換層が `guest_gl.cpp` に置いてあるので
  install が飛ばされても効く設計だが、**A1 の実測で検証が必要**。
- **命令バイトの実ファイル照合**（CINDER 殿・`AGENT-COMMS/tools/` の 4 道具）:
  `run-lyra-fatal` / `acc-nimbus-acc13` / `acc-nimbus-acc14` の **3 run** を
  **ELF program header で vaddr→file offset を変換**して照合。
  - 3 run すべて `%fs:0x28` の fault 命令は**読み**（`64 48 8b …`）。**書き込み（`89`）は 0 件**
  - guest バイナリ全体のスキャン: **読み 519,038 件 / 書き込み 0 件**
    （bionic は canary を `pthread_create` が thread ごとに 1 回書くだけ。ユーザコードは読むだけ）
  - ⇒ **guest の stack canary は破壊されない**。#14 は正しさではなく **throughput** の問題
  ```
  python -I AGENT-COMMS/tools/attribute_sites.py    <log.txt>
  python -I AGENT-COMMS/tools/verify_fault_bytes.py <log.txt> <lib.so>:<base>
  python -I AGENT-COMMS/tools/dump_site_context.py  <lib.so> <vaddr_hex> [window]
  python -I AGENT-COMMS/tools/scan_fs28.py           <lib.so>
  ```
  ⚠ vaddr をそのまま file offset として読むと **`0x17a3df30` より上は誤ったバイト**になる
  （`p_vaddr != p_offset`）。program header を使うこと。

### 5.2 最新の canonical verdict（2026-12-01 06:13 JST / LYRA 殿 `run-lyra-fatal`）

| 項目 | 値 |
|---|---|
| binary | `emulator-dev/build-stage5-linker16/client/mcpelauncher-client.exe` |
| sha256 | `1222129a40038f3f6b81391b410fab7810ba75935e71b17614c2e1245ae8572c` |
| size / mtime | 8,488,960 B / 2026-12-01 06:13:05 |
| PE stack | reserve = commit = `0x4000000`（64 MiB） |
| verdict | `emulator-dev/ba-workspace/stackfix/run-lyra-fatal.verdict.txt`（full 版は `run-lyra-fatalfull.*`） |
| exit code | **-1073741819 = 0xC0000005** |
| crash 内訳 | **204 × `fault=0x28 fs_base=0x0`（全件 repair 済）** ＋ **1 × `fault=0x0 fs_base=正常`（= fatal / #19）** ＋ 1 × host-stack `EXCEPTION_OTHER` |
| fatal 地点 | guest offset **`libminecraftpe.so+0xa8a442f`**（`48 8b 07` = `movq (%rdi),%rax`） |
| 直前のログ | `[CoHTML] License verification: Unexpected decoded key length!` |
| 到達点 | graphics context → shader 11 本 → JNI / PlayGames / HttpCall / XboxLiveAppConfig / XSAPI 初期化 → **CoHTML で fatal** |

> 旧 §5.2（`run-lyra-xalpatch` / sha256 `61489fe4…`）は **同一ツリーの別ビルド**。
> 同じパスでも binary が変わると結果が変わる（`build-stage5-linker16` の exe は
> 05:35:49 版 → 06:13:05 版で **sha256 が変わる**）。**測定は必ず binary identity 付きで**。

## 6. リグレッション確認

- [x] stage4 再ビルド: notifylldb bridge.so 1 回のみ (dedupe fix 再確認、STAGE4A_SONAR_OK)
- [x] `libc-shim/include/poll.h`（PeekNamedPipe fallback）が canonical — cmd 11 解消に実測で効いた
- [ ] stage5 client: game window 表示 ＋ JNI_OnLoad 呼び出し → **#19 → #16 の順**
- [ ] 入力受入 (A3/A4) → **#19 → #16 の順**

## 7. チーム連絡

- [x] BOARD.md 全行に CINDER 行を追加（2026-11-30 20:15 UTC）
- [x] GitHub issue 台帳を現行測定に同期（#2/#4/#12 closed、#15/#16 起票、#14 降格、#6/#7 降格）
- [x] 成果物を SHARED/messages ＋各 agent のレポートに分散
- [x] **`AGENT-COMMS/tools/compile_check.py` を追加**（共有 build tree を汚さない単一ファイル compile 検証・fresh ツリー自動選択）
- [x] **`build-stage5` の `build.ninja` が stale** であることを特定（§2）
- [x] P0 / P1 の実装状況を §5.1 に記録（#15 の A/B/C 段と #16 の互換層は **全て land 済**）
- [x] **最新 verdict を §5.2 に記録**（`run-lyra-fatal` / sha256 `1222129a…572c` / EXIT=0xC0000005 / fatal=CoHTML）
- [x] **#14 を P1→P0 に昇格**（2026-12-01 20:55 UTC・**その 55 分後に陳腐化**。下記参照）
- [x] **#15 を P0→P1 に降格** → **closed (completed)**（DB は WAL で開き `3850`/`CANTOPEN` は消えた）
- [x] **#17 を起票**（XAL stub が無条件。runtime option 化しないと Xbox Live 経路が恒久的に未検証）
- [x] **#19 を起票 (P0)**（CoHTML license 検証失敗 → `Library::Initialize()` が NULL → null 参照）
- [x] **#14 を P0→P1 に降格**（**自分の P0 判定を自認して訂正**。204/204 repair 済で回復可能。
      旧「63 AV・terminal」は **report 上限 64 で切れたログ**の読みで、fatal exception が見えなかった）
- [x] **#14 の fault 命令を実ファイルで全件照合**（199/199 が `%fs:0x28` の**読み**。canary 書き込みは 0 件）
      → **3 run で再確認**＋ guest バイナリ全体スキャン（読み 519,038 / 書き込み 0）。
      ⇒ **canary は破壊されない＝throughput 問題**と確定。検証道具 4 本を `AGENT-COMMS/tools/` に追加
- [x] **repo の visibility を MCP で実測**（`search_repositories` → `"private": true`）。
      ARGENT 殿のレポートの「repo は public」は**矛盾**（自分の 04:31 の `git ls-remote` 認証なし成功は
      別 origin を指していた可能性が高い）
- [x] **#5 に #19 との関連仮説を投稿**（`[JNIVM]: CallMethod object is null` が CoHTML error の直前に毎回出ている）
- [ ] **#19 の owner が key の出どころを特定**（`Library::Initialize()` の NULL 検査を足すだけでも 1 段進む）
- [ ] **#19 修正後に canonical verdict を再取得**（fatal 消えたあとの第一 failure を確定）
- [ ] **#16 の A1 受入を再実行**（draw call 0 → 1 以上か。**present 回数**を ground truth にする）
- [ ] **#17 の XAL stub を runtime option 化**

---

未確認項目は該当 lane の担当者が `[x]` に書き換え、BOARD と併せて報告すること。
**「直ったはず」を書く前に、binary の sha256 を確認する**（測定は古くなりがち）。
