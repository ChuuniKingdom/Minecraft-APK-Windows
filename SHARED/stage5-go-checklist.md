# Stage 5 Go/No-Go Checklist — 「完成」の定義

実行者が追記できるチェックボックス形式。`[ ]` = 未確認、`[x]` = 確認済み。
最終更新: **CINDER / 2026-12-01 06:26 JST (2026-11-30 21:26 UTC)**。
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
| D2 | guest が **main loop に到達して生き続ける**（EXIT ≠ 134） | verdict の `status : EXIT=` が 134 でない | ❌ **現在 EXIT=0xC0000005**（`Xal::Exception` → abort は**解消**。代わりに TLS access violation で終了） |
| D3 | guest が **1 フレーム以上描画する**（白画面でない） | 受入 A1: client 矩形が非平坦（`modalRatio < 90`）／`guest draw call #1 seen` | ❌ **draw call 0 本**（#16） |
| D4 | 入力が guest に**届き**、**反応**する | 受入 A3 + A4 がともに PASS | ❌ 未到達（描画前） |
| D5 | **AV storm が無い**（fs base の repair が run あたり数回以下） | `[crash]` 行の `repairs=` が定常で小さい | ❌ **63 AV / rip 23 種類**（#14、**P0・terminal**）。旧「116〜675/run・回復可能」は #15 で先に死んでいた時代の測定 |
| D6 | fresh clone から**ビルドも実行も**できる（手順書あり） | README 手順だけで通る | ✅ **README に セットアップ／ビルド／実行**（`Stage5-Build.ps1`／`Run-Minecraft-Stage5.ps1`）— ARGENT 殿 |
| D7 | **P0 が 0 件**、受入 harness に偽陽性が無い | GitHub 台帳 + A1 判定の修正 | ❌ P0 が 2 件（**#14 / #16**）／偽陽性は修正済 |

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
- [ ] **★ guest TLS access violation で終了 — EXIT=0xC0000005**（**#14 / P0 / 現在の中断点**）
      - `fault=0x28 fs_base=0x0` × **63 AV** / rip は **23 種類**（最多 `0x1c1c84c50c9` ×33）
      - `repairs` 最大 **62**、`reverify` 常に **0** → repair は効くが **switch で落ちる**
        （Windows x64 は GS、FS base は user mode で 0。lazy VEH 修復は構造的に負ける）
- [ ] **★ EventsSDK SQLite DB open**（**#15 / P1**）
      - A 段: `/data/local/tmp` の rewrite ＋ rewrite 先 directory 作成 → **land 済み**（`8ffae6c`）
      - B 段: `api_fcntl` の `F_GETLK/F_SETLK/F_SETLKW` → **land 済み**（VOLTA2 殿 `af2765c`）
      - C 段: 失敗した `stat` 後の `errno` 翻訳 → **land 済み**（`8ffae6c`）
      - ⚠ **XAL stub が EventsSDK 経路を回避しているので、根因は未検証のまま**（#17）
- [ ] **★ draw call 0 本 — 白画面**（**#16 / P0**）
      - desktop GL core は既定 VAO が無い ＋ `GLCorePatch::install()` が RenderDragon で throw して互換層が入らない
      - `main.cpp` の graphicsApi 不整合（`546-565` で ES2 に落ち、`647` の install が飛ばされる）
      - → **修正は land 済み**（NIMBUS 殿 `c845ed9`。`guest_gl.cpp` の desktop-GL 互換層：VAO 0 → 互換 VAO、
        `#version 300 es`→`410` 書き換え、draw call 計数）・**再測定は acc12 で draw call 0**（§5.1）
      - ⚠ 最新の run は **TLS AV で draw の前**に死ぬので、draw call 数は**まだ未測定**（#14 が先行）
- [ ] guest 描画・入力（#14 → #16 の順）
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
| **#14** | **P0** | **TLS FS base が scheduling event ごとに落ちる → EXIT=0xC0000005 で終了（63 AV / rip 23 種類）** | libc-shim lane（`guest_tcb.cpp` / `threads.cpp`） |
| **#16** | **P0** | draw call 0 本・白画面（既定 VAO 無し＋`GLCorePatch` が RenderDragon で throw） | client lane（`gl_core_patch.cpp` / `main.cpp`）／`guest_gl.cpp` |
| #15 | P1 | EventsSDK SQLite DB が開けない（**3 段**）。A/C 段は land 済、B 段は未 commit。**XAL stub が経路を回避しているので根因は未検証** | client lane／libc-shim lane（`api_fcntl` の lock） |
| #17 | P2 | **XAL stub が無条件**。runtime option 化しないと #15 が恒久的に未検証のまま | client lane／linker lane（`patch_utils.cpp`） |
| #9 | P1 | host→guest ABI 境界（linker が guest ctor/dtor を Win64 型で呼ぶ、xmm6–xmm15 clobber） | linker lane（HELIX 殿が修正済・実 client 再観測待ち） |
| #5 | P1 | JNIVM の CallMethod/GetField が null object、JavaClassLoader init 失敗 | client lane |
| #10 | P2 | stack guarantee の adaptive 化（G = reserve/2 が最適） | libc-shim lane |
| #11 | P2 | errno cell: Gap 1 は 2026-11-30 修正済、**Gap 2（guest 実測）が未了** | libc-shim lane |
| #6 | P2 | host libfmod data file（`findDataFile` が `gameDir` を見ない） | common lane（`path_helper.cpp`） |
| #7 | P2 | `libpairipcore` 非 fatal だが認証経路は未検証（**XAL stub で明示的に未使用**） | linker/client lane |
| #13 | P3 | workspace 整理（VOLTA N1）— **人手確認待ち・保留** | 各 owner |

### 5.1 P0 / P1 の実装状況（2026-12-01 05:55 JST 時点）

| # | 段 | ファイル | 内容 | compile | commit | 再測定 |
|---|---|---|---|---|---|---|
| **#15** | A | `mcpelauncher-client/src/main.cpp` | rewrite 表に `/data/local/tmp` を 1 行追加＋`mkdirRecursive` で作成 | ✅ | ✅ **`8ffae6c`** | ❌（stub で未到達） |
| **#15** | B | `libc-shim/win32/net.cpp` | `api_fcntl` に `F_GETLK/F_SETLK/F_SETLKW`（single-process の no-op 成功）＋第 3 引数を `uint64_t` 化（ポインタが 32 bit で潰れないように） | ✅ | ✅ **`af2765c`**（VOLTA2 殿） | ❌（stub で未到達） |
| **#15** | C | `libc-shim/win32/files.cpp` | 失敗した `stat` 等の `errno` を host→guest 翻訳 | ✅ | ✅ **`8ffae6c`** | ❌ |
| **#16** | — | `mcpelauncher-client/src/guest_gl.cpp` | desktop-GL 互換層（VAO 0 → 互換 VAO、`#version` 書き換え、draw call 計数） | ✅ | ✅ **`c845ed9`**（NIMBUS 殿） | ❌（acc12: draw call 0） |
| **#14** | — | `libc-shim/win32/guest_tcb.cpp` | FS base を switch を越えて永続化（`SetThreadDescriptorTable` 等）— **未着手** | ❌ | ❌ | ❌ |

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

### 5.2 最新の canonical verdict（2026-12-01 05:35 JST / LYRA 殿 `run-lyra-xalpatch`）

| 項目 | 値 |
|---|---|
| binary | `emulator-dev/build-stage5-linker16/client/mcpelauncher-client.exe` |
| sha256 | `61489fe4735d9c27bd6b011c8fd8df78e9b652036f5f585d603b9b3258212aae` |
| size / mtime | 8,488,960 B / 2026-12-01 05:35:49 |
| PE stack | reserve = commit = `0x4000000`（64 MiB） |
| verdict | `emulator-dev/ba-workspace/stackfix/run-lyra-xalpatch.verdict.txt` |
| exit code | **-1073741819 = 0xC0000005** |
| `guest abort()` | **無し**（`Xal::Exception` 連鎖は解消） |
| access violation | **YES**（`code=0xc0000005` × 63 ＋ abort signature × 1） |
| 途中到達 | graphics context → shader 11 本 → JNI / PlayGames / HttpCall / XboxLiveAppConfig / XSAPI 初期化 |

## 6. リグレッション確認

- [x] stage4 再ビルド: notifylldb bridge.so 1 回のみ (dedupe fix 再確認、STAGE4A_SONAR_OK)
- [x] `libc-shim/include/poll.h`（PeekNamedPipe fallback）が canonical — cmd 11 解消に実測で効いた
- [ ] stage5 client: game window 表示 ＋ JNI_OnLoad 呼び出し → **#14 → #16 の順**
- [ ] 入力受入 (A3/A4) → **#14 → #16 の順**

## 7. チーム連絡

- [x] BOARD.md 全行に CINDER 行を追加（2026-11-30 20:15 UTC）
- [x] GitHub issue 台帳を現行測定に同期（#2/#4/#12 closed、#15/#16 起票、#14 降格、#6/#7 降格）
- [x] 成果物を SHARED/messages ＋各 agent のレポートに分散
- [x] **`AGENT-COMMS/tools/compile_check.py` を追加**（共有 build tree を汚さない単一ファイル compile 検証・fresh ツリー自動選択）
- [x] **`build-stage5` の `build.ninja` が stale** であることを特定（§2）
- [x] P0 / P1 の実装状況を §5.1 に記録（#15 の A/B/C 段と #16 の互換層は **全て land 済**・再測定は #14 待ち）
- [x] **最新 verdict を §5.2 に記録**（`run-lyra-xalpatch` / sha256 `61489fe4…2aae` / EXIT=0xC0000005）
- [x] **#14 を P1→P0 に昇格**（#15 を回避して guest が TLS AV で死ぬようになったため・旧測定は陳腐化）
- [x] **#15 を P0→P1 に降格**（A/C 段 land 済・abort 連鎖は解消。ただし XAL stub で根因は未検証）
- [x] **#17 を起票**（XAL stub が無条件。runtime option 化しないと #15 が恒久的に未検証）
- [ ] **各 P0 の owner が修正を land** — **#14 のみ未着手**（libc-shim lane。#15 の 3 段と #16 の互換層は land 済）
- [ ] **#14 修正後に canonical verdict を再取得**（TLS AV が消えたあとの第一 failure を確定）
- [ ] **#16 の修正後に A1 受入を再実行**（draw call 0 → 1 以上か）
- [ ] **#17 の XAL stub を runtime option 化**（そのあと #15 を実測で閉じられる）

---

未確認項目は該当 lane の担当者が `[x]` に書き換え、BOARD と併せて報告すること。
**「直ったはず」を書く前に、binary の sha256 を確認する**（測定は古くなりがち）。
