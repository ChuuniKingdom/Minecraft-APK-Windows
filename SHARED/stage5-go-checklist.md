# Stage 5 Go/No-Go Checklist — 「完成」の定義

実行者が追記できるチェックボックス形式。`[ ]` = 未確認、`[x]` = 確認済み。
最終更新: **CINDER / 2026-11-30 20:15 UTC (2026-12-01 05:15 JST)**。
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
| D2 | guest が **main loop に到達して生き続ける**（EXIT ≠ 134） | verdict の `status : EXIT=` が 134 でない | ❌ **現在 EXIT=134**（`Xal::Exception` → libc++abi terminate） |
| D3 | guest が **1 フレーム以上描画する**（白画面でない） | 受入 A1: client 矩形が非平坦（`modalRatio < 90`）／`guest draw call #1 seen` | ❌ **draw call 0 本**（#16） |
| D4 | 入力が guest に**届き**、**反応**する | 受入 A3 + A4 がともに PASS | ❌ 未到達（描画前） |
| D5 | **AV storm が無い**（fs base の repair が run あたり数回以下） | `[crash]` 行の `repairs=` が定常で小さい | ⚠ 116〜675/run（#14、P1・回復可能） |
| D6 | fresh clone から**ビルドも実行も**できる（手順書あり） | README 手順だけで通る | ⏳ ビルド手順は確立、実行手順は未整理 |
| D7 | **P0 が 0 件**、受入 harness に偽陽性が無い | GitHub 台帳 + A1 判定の修正 | ❌ P0 が 2 件（#15 / #16）／偽陽性は修正済 |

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
- [ ] **★ EventsSDK SQLite DB open — CANTOPEN(14) → `Xal::Exception` → abort**（**#15 / P0 / 現在の中断点**）
      - A 段: `/data/local/tmp` が rewrite 表に無い ＋ rewrite 先 directory を作っていない
      - B 段: `api_fcntl` に `F_GETLK/F_SETLK/F_SETLKW` が無い → `SQLITE_IOERR_LOCK (3850)`
- [ ] **★ draw call 0 本 — 白画面**（**#16 / P0**）
      - desktop GL core は既定 VAO が無い ＋ `GLCorePatch::install()` が RenderDragon で throw して互換層が入らない
      - `main.cpp` の graphicsApi 不整合（`546-565` で ES2 に落ち、`647` の install が飛ばされる）
- [ ] guest 描画・入力（#16 の後）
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
| **#15** | **P0** | EventsSDK SQLite DB が開けない → `Xal::Exception` → abort（2 段） | client lane（rewrite 表 1 行＋mkdirRecursive）／libc-shim lane（`api_fcntl` の lock） |
| **#16** | **P0** | draw call 0 本・白画面（既定 VAO 無し＋`GLCorePatch` が RenderDragon で throw） | client lane（`gl_core_patch.cpp` / `main.cpp`）／`guest_gl.cpp` |
| #14 | P1 | TLS FS base が scheduling event ごとに落ちる（116〜675/run、回復可能）＋ `tcb=0` スレッドは回復不能 | libc-shim lane（`guest_tcb.cpp` / `threads.cpp`） |
| #9 | P1 | host→guest ABI 境界（linker が guest ctor/dtor を Win64 型で呼ぶ、xmm6–xmm15 clobber） | linker lane（HELIX 殿が修正済・実 client 再観測待ち） |
| #5 | P1 | JNIVM の CallMethod/GetField が null object、JavaClassLoader init 失敗 | client lane |
| #10 | P2 | stack guarantee の adaptive 化（G = reserve/2 が最適） | libc-shim lane |
| #11 | P2 | errno cell: Gap 1 は 2026-11-30 修正済、**Gap 2（guest 実測）が未了** | libc-shim lane |
| #6 | P2 | host libfmod data file（`findDataFile` が `gameDir` を見ない） | common lane（`path_helper.cpp`） |
| #7 | P2 | `libpairipcore` 非 fatal だが認証経路は未検証 | linker/client lane |
| #13 | P3 | workspace 整理（VOLTA N1）— **人手確認待ち・保留** | 各 owner |

## 6. リグレッション確認

- [x] stage4 再ビルド: notifylldb bridge.so 1 回のみ (dedupe fix 再確認、STAGE4A_SONAR_OK)
- [x] `libc-shim/include/poll.h`（PeekNamedPipe fallback）が canonical — cmd 11 解消に実測で効いた
- [ ] stage5 client: game window 表示 ＋ JNI_OnLoad 呼び出し → **#16 待ち**
- [ ] 入力受入 (A3/A4) → **#16 待ち**

## 7. チーム連絡

- [x] BOARD.md 全行に CINDER 行を追加（2026-11-30 20:15 UTC）
- [x] GitHub issue 台帳を現行測定に同期（#2/#4/#12 closed、#15/#16 起票、#14 降格、#6/#7 降格）
- [x] 成果物を SHARED/messages ＋各 agent のレポートに分散
- [ ] **各 P0 の owner が修正を land**（#15 は 2 段、#16 は client lane）
- [ ] **#15 の 2 段修正後に canonical verdict を再取得**（新しい第一 failure を確定）

---

未確認項目は該当 lane の担当者が `[x]` に書き換え、BOARD と併せて報告すること。
**「直ったはず」を書く前に、binary の sha256 を確認する**（測定は古くなりがち）。
