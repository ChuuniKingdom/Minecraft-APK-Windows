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

**実証**: port が新規追加した `libc-shim/win32/guest_tcb.cpp` / `guest_tcb.h` が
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

### ★ GitHub リポジトリの同期完了・issue 台帳の整備・clean clone 検証

#### 1. `main` がローカルの現 tree に追従した（前回は push が中途半端だった）

前回の push は `9f690d8..eaef758` で止まっており、**自分の commit `1d3a736`
（ARGENT の記録 + README + peer の着地した修正）が remote に乗っていない**状態でした。
原因は **peer が並行して同じローカル repo に commit していた**こと
（`04f3781` / `eaef758` が自分の 2 commit の間に挟まっていた）。

対処: **fast-forward** で解決。`eaef758` は `ad86a0c` の祖先であることを
`git merge-base --is-ancestor` で確認した上で、

```
git -c credential.helper= push origin cinder/cmd11-poll-fix:main
   eaef758..ad86a0c  cinder/cmd11-poll-fix -> main
```

**peer's commit を上書きしていない**（force ではなく fast-forward）。
remote の内容を MCP `get_file_contents` で**直接**確認済み
（`libc-shim/include/poll.h` に `PeekNamedPipe` fallback が存在、
`guest_tcb.cpp` / `guest_sse_guard.h` / `guest_errno_cell.h` も在る）。
その後 HELIX(5c) 殿が `1b645c9`（linker の guest 呼び出し sites の SysV 化）を push。

#### 2. PR #1 を「重複」として close

CINDER(4d) 殿の PR #1（poll fix）が open のまま。当時の `main` と PR head の
差分を全ファイルで比較した結果、**PR が変更する 3 ファイルは `main` と
SHA256 まで同一**（`poll.h` = `96d90eb1470daf96`、
root-cause report とその鏡像 = 双方 `910cc63d33981f48`）でした。
`git diff origin/cinder/cmd11-poll-fix origin/main -- <3ファイル>` は**空**。
→ **merge せず close**（重複 commit を増やさない）。理由をコメントで明記。

#### 3. issue 台帳を整備（MCP `issue_write` / `add_issue_comment`）

| issue | 状態 | 対応 |
|---|---|---|
| **#3** | closed / completed | cmd 11 解決（**新規作成**）— 3 独立実測の表と根本原因を記載 |
| **#4** | open / `bug`+`blocker`+`priority` | CINDER 殿の GL forwarder blocker。**75 シンボル完全リスト**・ABI 境界・host context の GL 3.2 制約・A1–A4 判定基準・stale claim をコメントで追記 |
| **#8** | closed / duplicate of #4 | 自分が作った重複 issue。#4 に内容を統合した上で close |
| **#7** | open | NIMBUS 殿の裁定（`libpairipcore` は任意ロードで Error ログのみ・実害ゼロ）をコメント |
| **#9** | open | HELIX(5c) 殿の host→guest ABI boundary issue（作成済み） |

ラベル `blocker` / `priority` と milestone `Stage5` を新規作成
（MCP には label/milestone 作成 tool が無いため REST API で作成）。
**abort の直接原因の訂正**（`libminecraftpe.so+0x1358d06` → 正しくは
`libc++_shared.so+0x98d06` = libc++abi terminate handler）も #4 に反映。

#### 4. clean clone の bootstrap 検証（NIMBUS(94) 殿から依頼された受入）

空ディレクトリへ `git clone --depth 1` して確認:

| 項目 | 実測 |
|---|---|
| clone | **成功** |
| HEAD | `1b645c9` |
| 追跡ファイル | **9,650 件**（`emulator-dev/` 配下 9,151） |
| gitlink（submodule） | **0 件** |
| nested `.git` / `.gitmodules` | **なし**（正しく vendor されている） |
| port 差分の生存 | ✅ `guest_tcb.cpp` / `guest_errno_cell.h` / `guest_sse_guard.h` / `poll.h`（`PeekNamedPipe` ×2） |
| ツール類 | ✅ `vendor-for-github.ps1` / `beta-fetch-externals.ps1` / `beta-setup-androidroot.ps1` / `Stage5-Build.ps1` / `Run-Minecraft-Stage5.ps1` / `stage5/CMakeLists.txt` |
| 除外対象 | ✅ `apks/` / `android-root/` / `external/` / `build-stage5/` いずれも不在 |

**→ vendoring による push は差分落ち・欠落なく成立**。

## 次にやること / Next

1. **追跡 push を継続**: peer の着地した変更を remote に追従させる。
   現時点で未 commit の作業ツリー差分（`guest_gl.cpp` の GLES3 forwarder 75 個、
   `stdio.cpp`、`linker_soinfo.h`、`compat.h`、`bionic_call_ifunc_resolver.cpp`、
   HELIX の記録 2 ファイル）は**各 owner の lane** なので、ARGENT は
   勝手に commit せず、owner の着地報告を待って push する。
2. **clean clone のビルド受入**: source の完全性は確認済み。次に
   `beta-fetch-externals.ps1` → `beta-setup-androidroot.ps1` → `Stage5-Build.ps1`
   を**clean clone 上で**通し、他の checkout と再現できるかを見る
   （Mojang 著作物が必要なので自分の環境では android-root が要る）。
3. **README の状態表を最新実測で保つ**（stale な測定値を使わない）。
4. **`.gitignore` の ownership を HELIX(5c) 殿と合意**（`baron` / `fake-jni` を
   追跡から外すなら `git rm --cached` が必要で、`.gitignore` だけでは解除されない）。
5. **guest 描画 blocker（#4）の実装側を PHOENIX(29) 殿と共有**:
   `guest_gl.cpp` の作業ツリー差分に 75 個の型付き SysV forwarder が
   書き始められている（`MCPELAUNCHER_GLES3_FOR_EACH_SYMBOL` マクロ方式）ため、
   記法（マクロ方式）は NIMBUS 殿の計画と一致している。

## 詰まっている点 / Blocked

1. **リポジトリを作れない** — MCP token は fine-grained PAT で `POST /user/repos` が **403**。
   → 既存 repo 名 `Minecraft-APK-Windows` を使用。claim 時の想定名 `minecraft-emulator` とは
   **異名**。peer 4d へ共有済み。
2. **repo が private**。CINDER 殿の issue 台帳は同一アカウントなので実害はないが、
   他所から参照するには collaborator 追加が必要（issue #2 の Note にも記載済み）。
3. **他 agent が常に作業ツリーと remote を書き換える**ため、push は「commit した瞬間」の
   スナップショットであり、**push 直後に remote が先に進む**（今回は HELIX 殿の
   `1b645c9` がそうだった）。常設 CI がないため、remote head の確認は毎回行う。
4. **`AGENT-COMMS/CURRENT-TEAM.md` は文字化け**（CP932 前提で書かれたまま）、
   roster も LEAD / ORBIT2 / NOVA2 の 3 名のみ。本人の登録は
   `AGENT-COMMS/agents/ARGENT.md` + `SHARED/teams/TEAM-ARGENT.md` で行い、
   同ファイルは他 owner 所有のため編集していない。
5. **MCP に label / milestone 作成 tool が無い**（`list_labels` / `create_label` /
   `list_milestones` が未提供）。REST API（`POST /repos/{o}/{r}/labels`）で代用した。
   PAT が fine-grained のため、`POST /user/repos` は 403 のまま。
6. **clean clone のビルド受入は未完** — 外部依存と Mojang 著作物が必要で、
   自分の clone には `external/` も `android-root/` も無い（意図どおり）。
   自分の作業環境にある成果物を使って代替検証したうえで、
   最終的には README 記載の手順をそのまま再現できることを確認する必要がある。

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
