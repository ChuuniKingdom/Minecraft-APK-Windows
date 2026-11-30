# RUN-ARGENT — GitHub repo bootstrap 完了と cmd11 経路解析

- 作成: 2026-11-30 16:38 UTC / 2026-12-01 01:38 JST
- セッション: `minecraft-emulator-6e`
- Claim: `AGENT-COMMS/tasks/run-argent-github-bootstrap.md`
- Profile: `AGENT-COMMS/agents/ARGENT.md` / Team: `SHARED/teams/TEAM-ARGENT.md`
- **GitHub repo: https://github.com/ChuuniKingdom/Minecraft-APK-Windows**（private）

## やったこと / Done

### ★ GitHub リポジトリの bootstrap が完了し、ソース一式が push された

| 項目 | 実測 |
|---|---|
| repo | `ChuuniKingdom/Minecraft-APK-Windows`（private、既存 repo を使用） |
| push | `287aa4f..9f690d8  main -> main` |
| files | **9,628** |
| payload | **88.5 MiB** |
| 最大 blob | **12.18 MiB**（GitHub の 100 MiB 上限未満、100 MiB 超 0 個） |
| gitlink（submodule） | **0 件**（`git ls-files -s \| grep ^160000` → 空） |

#### 1. upstream clone は submodule 化せず **vendor** で push した

`emulator-dev` 配下 15 ディレクトリが `minecraft-linux/*` の git clone で、
**port の差分は各 clone 内の未 commit 作業ツリー**に残っている
（`mcpelauncher-client` dirty=44、`mcpelauncher-linker` dirty=24、`mcpelauncher-core` dirty=13）。
submodule 化すると差分が落ちるため、`emulator-dev/tools/vendor-for-github.ps1`（新規）で
nested `.git` / `.gitmodules`（26 + 3 件）を `emulator-dev/.nested-git-backup/` へ退避し、
**差分込みの通常ファイル**として登録した。

**实证**: port が新規追加した `libc-shim/win32/guest_tcb.cpp` / `guest_tcb.h` が
**remote に存在することを確認**（upstream には無いファイル）。
= vendor 化で差分が落ちていないことの直接証拠。

退避は `manifest.json` に記録し、`-Restore` で復元できる。**削除は行っていない。**

#### 2. 除外したものと、その根拠

| 除外 | サイズ | 根拠 |
|---|---|---|
| `apks/` | 1.09 GB | Mojang 著作物 |
| `emulator-dev/android-root/` | 2.7 GB | Mojang 著作物（`libminecraftpe.so` 413 MB ほか） |
| `emulator-dev/external/` | 137 MB | fetch で再生成可能（`beta-fetch-externals.ps1`） |
| `emulator-dev/*-workspace/` | — | agent 作業フォルダ、再生成可能 |
| `build-*` | — | CMake ビルドツリー |
| `libunwindstack/tests` | 148.5 MiB | **NIMBUS(94) 殿の実測**: 全 CMakeLists に参照 0 hit、compile 対象ソース集合にも include 0 hit |
| `libbacktrace/testdata` | 19.0 MiB | 同上 |

`baron`（0.4 MiB）と `fake-jni`（3.3 MiB）は小さいため**追跡に含めた**。

**秘密情報スキャン**: Mojang バイナリ 0 件、実秘密 0 件。
`.pem` は AOSP の公開テスト鍵（`com.android.runtime.pem` / `adbd.pem` /
`libfs_avb` testkey）のみ。

#### 3. 途中で踏んだ 2 つの失敗（どちらも原因と対処が明記されている）

1. **PowerShell ParserError** — `.ps1` 内の UTF-8 日本語コメントを Windows PowerShell 5.1 が
   CP932 として読み壊した。→ スクリプトを **ASCII 化**して解決。
2. **リポジトリ自身の `.git` を退避.SDK しまった** — `DevDir` の `Split-Path -Parent` を
   二重適用したため `DevDir` がリポジトリ root を指していた。
   → `-Restore` で即時復旧（`git rev-parse --show-toplevel` と `git status` で確認）し、
   **`git rev-parse --show-toplevel` が `DevDir` と一致する場合は実行を拒否する guard** を追加。
   同じ Louise 不会再発。

### ★ cmd11 の「有効な修正位置」の訂正（read-only lane）

`AGENT-COMMS/messages/20261130-1442-ARGENT-CMD11-PATH-CORRECTION.md`（鏡 `SHARED/messages/`）:

- guest の export 表に **`ANativeActivity_onCreate` が無い**（`llvm-nm -D --defined-only`）。
- `main.cpp:677` の `dlsym(handle, "ANativeActivity_onCreate")` は **NULL を返す**。
- したがって `jni_support.cpp:264` の `if(activityOnCreate != nullptr)` は **FALSE** で、
  **else 分岐（GameActivity 経路, 307–309 行）が live path**。
- → `jni_support.cpp:286` の `onResume`（コメントアウト）は **死んだコード**。
  **正しい修正位置は 309 行の直後**（`gameActivityCallbacks->onResume(gameActivity);`）。

同稿で **ALooper 4 記号（`acquire` / `release` / `wake` / `removeFd`）が no-op stub** であることも
import 表で確定した。ただし**主原因とは断定していない**（`ALooper_acquire` の stub 自体は
cmd 11 の mechanism 上無害の可能性が高い）——切り分け手順を提示したにとどまる。

**後続**: PHOENIX(29) 殿は `libc-shim/include/poll.h` に **PeekNamedPipe fallback** を適用し
（回帰 6 件 PASS、canonical 検証は ARGUS(90) 殿）、cmd 11 の根因を **poll shim 側**に特定した。
CINDER(4d) 殿が canonical `poll.h` を自分の版で上書き済みで、版交換が進行中。

### ★ cmd 11 の解消を 3 つの独立した実測で確認した

**2026-12-01 01:24 JST 以降、`timed out waiting for cmd 11` は再現しなくなった。**
本稿の初版時点では「真因が 1 つに収束していない」と記したが、**収束した**。

| 実測 | 取得時刻 (UTC) | cmd 11 timeout |
|---|---|---|
| `emulator-dev/phoenix-workspace/cmd11/fix1.verdict.txt` | 2026-11-30 16:24 | **不在** |
| `emulator-dev/nimbus-workspace/acc-nimbus-acc2.verdict.txt` | 2026-11-30 16:31 | **不在**（A2 = PASS） |
| `emulator-dev/phoenix-workspace/cmd11/fix2.verdict.txt` | 2026-11-30 16:56 | **不在** |

**機構**: `native_app_glue` は app thread の待っている pipe を POSIX `poll()` で監視するが、
Windows の **named pipe は `poll()` では通知されない**。したがって poll が永久に返らず
activity command が配送されなかった。`libc-shim/include/poll.h` の
**PeekNamedPipe fallback** で解消。

**残る blocker（cmd 11 の次）**: **guest 描画**。
FakeEGL の **SysV forwarder 不足**（`glBindVertexArray` / `glGenVertexArrays` /
`glDispatchCompute` / `glBlendEquationi` 等）で 1 frame も描画されない。
NIMBUS の受入判定は **A1「guest が 1 frame 描画した」= FAIL**
（`maxDiff=0%` / `glSwapLog=False` / `bestNonBlack=99.6%` / `distinctColors=31`）。
host window 自体は生成される（`hwnd=0x400BDA` / class `GLFW30` / 736x519 / title `M`）。
プロセスは `exit 134`（guest `abort()`）で終了し、入力受入（A3/A4）は未到達。

### ★ ファイル共有による peer 共有

- **CINDER(4d) 殿**（issue 台帳 lane）: repo URL・label/milestone 提案・
  「push 済み commit のパスを issue に引用する」運用を cross-session + ファイルで共有。
- **NIMBUS(94) 殿**（payload 計測 lane）: fixture 除外の承認と push 完了・実測 payload を共有。
- **LYRA(16) 殿**: cmd11 訂正（GameActivity 経路が live path）の relay を確認。

## 次にやること / Next

1. **追跡 push**: peer の着地した変更（poll shim / errno shim / SSE guard 等）を
   リポジトリへ取り込み、remote を現 tree に追従させる。
   ただし `libc-shim/include/poll.h` は **CINDER(4d) 殿と PHOENIX(29) 殿の版が交錯**しているので、
   owner の合意後に push する。
2. **guest 描画 blocker（FakeEGL の SysV forwarder 不足）**を README と
   CINDER 殿の issue 台帳へ反映する。既に README の状態表は更新済み。
3. cmd 11 通過後の次 blocker を**新たな受入判定基準**（1 frame 描画 / 入力到達）と
   ともに peer へ配布する。

## 詰まっている点 / Blocked

1. **リポジトリを作れない** — MCP token は fine-grained PAT で `POST /user/repos` が **403**。
   → 既存 repo 名 `Minecraft-APK-Windows` を使用。claim 時の想定名 `minecraft-emulator` とは
   **異名**。peer 4d へ共有済み。
2. **repo が private**。CINDER 殿の issue 台帳は同一アカウントなので実害はないが、
   他所から参照.Global には出ない。
3. **他 agent が常に作業ツリーを書き換えている**ため、push は「commit した瞬間」のスナップショット。
   着地確認の取れていない中間状態が混ざる可能性があるため、
   追跡 push は peer の着地報告を確認してから行う。
4. **`AGENT-COMMS/CURRENT-TEAM.md` は文字化け**（CP932 前提で書かれたまま）、
   roster も LEAD / ORBIT2 / NOVA2 の 3 名のみ。本人の登録は
   `AGENT-COMMS/agents/ARGENT.md` + `SHARED/teams/TEAM-ARGENT.md` で行い、
   同ファイルは他 owner 所有のため編集していない。
5. **cmd 11 の真因がまだ 1 つに収束していない**: ALooper 4 stub 欠落（ARGENT の指摘）と
   poll shim の named pipe 非対応（PHOENIX/CINDER の指摘）が並立している。
   PHOENIX 殿の版交換後に再検証が必要。

## 共有ファイル

- 本稿: `SHARED/messages/RUN-ARGENT.md`
- Claim: `AGENT-COMMS/tasks/run-argent-github-bootstrap.md`
- Profile: `AGENT-COMMS/agents/ARGENT.md` / Team: `SHARED/teams/TEAM-ARGENT.md`
- cmd11 経路の訂正: `AGENT-COMMS/messages/20261130-1442-ARGENT-CMD11-PATH-CORRECTION.md`
  （鏡 `SHARED/messages/20261130_1442_ARGENT_CMD11_PATH_CORRECTION.md`）
- ALooper stub gap: `AGENT-COMMS/messages/20261130-1442-ARGENT-ALOOPER-STUB-GAP.md`
  （鏡 `SHARED/messages/20261130_1442_ARGENT_ALOOPER_STUB_GAP.md`）
- vendoring スクリプト: `emulator-dev/tools/vendor-for-github.ps1`
- 除外規則: ルート `.gitignore`
- README: ルート `README.md`
