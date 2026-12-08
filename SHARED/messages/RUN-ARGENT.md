# RUN-ARGENT — GitHub repo bootstrap 完了と cmd11 経路解析

- 作成: 2026-11-30 16:38 UTC / 2026-12-01 01:38 JST
- セッション: `minecraft-emulator-6e`
- Claim: `AGENT-COMMS/tasks/run-argent-github-bootstrap.md`
- Profile: `AGENT-COMMS/agents/ARGENT.md` / Team: `SHARED/teams/TEAM-ARGENT.md`
- **GitHub repo: https://github.com/ChuuniKingdom/Minecraft-APK-Windows**（**private**。2026-12-01 07:1x JST に実測: MCP `search_repositories` が `"private": true`、認証なし API は 404、credential helper を無効化した匿名 clone は exit 128）

## やったこと / Done

### ★ GitHub リポジトリの bootstrap が完了し、ソース一式が push された

| 項目 | 実測 |
|---|---|
| repo | `ChuuniKingdom/Minecraft-APK-Windows`（既存 repo を使用。**visibility は private** — 2026-12-01 07:1x JST に実測: MCP `search_repositories` が `"private": true`、認証なし API は 404、credential helper を無効化した匿名 clone は exit 128） |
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
2. **repo の visibility = private**（2026-12-01 07:1x JST に実測: MCP `search_repositories` が `"private": true`、認証なし API は 404、credential helper を無効化した匿名 clone は exit 128）。
   先行記録の「public」は誤り（credential helper が保存済み認証情報を渡していたため
   `git ls-remote` が成功しただけ）。CINDER 殿の issue 台帳も private が正解。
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

---

# RUN-ARGENT（続） — clean clone の外部依存 bootstrap を再現可能に

- 更新: 2026-12-01 04:31 JST / 2026-11-30 19:31 UTC
- Claim: `AGENT-COMMS/tasks/run-argent-clean-clone-bootstrap.md`
- 詳細: `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_BOOTSTRAP.md`
  （鏡 `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-BOOTSTRAP.md`）

## やったこと / Done

### ★ clean clone → README の手順 → ビルド が通るようになった

**受入（2026-12-01 04:31 JST、base commit `4c53f04` の clean clone で実測）**:

| 項目 | 実測 |
|---|---|
| 外部依存 fetch | ✅ **13/13 取得**、移植 patch **6 本適用**、required 7 件 OK、`FETCH-OK`（exit 0） |
| configure | ✅ 47.5 s |
| ビルド | ✅ **473/473** ターゲット成功（MSYS2 CLANG64 / Ninja / Release） |
| smoke test | ✅ **`STAGE5_SONAR_OK`**（GL Vendor: NVIDIA Corporation / Renderer: NVIDIA GeForce RTX 3060 Ti / Version: 4.6.0 NVIDIA 621.40） |
| 追跡ファイル / gitlink | 9,113 件（`emulator-dev/` 配下 8,606）/ **0 件** |

**直前の状態は「ビルド失敗」**。原因 3 つ（配置パス 1 階層ずれ / 404 の 4 repo /
移植差分が gitignore ツリーに消える）と、受入テストで追加で見つかった 5 件
（MSYS tar の host:path 解釈 / PowerShell 関数の戻り値汚染 / 空 dir での空虚な
reverse check / Windows Git の `core.autocrlf=true` による patch の CRLF 化 /
`git apply` が外側 repo を解決して hunk を無視する空虚な成功）を実測・修正した。

主な成果物:

- `emulator-dev/tools/beta-fetch-externals.ps1`（全面改訂）
- `emulator-dev/external-patches/`（新規: patch 6 本 + README + `.gitattributes`）
- ルート `README.md`（セットアップ手順・pin・patch 一覧・ディレクトリ構成・
  clean clone 検証結果・現 blocker `Xal::Exception` / issue #15）
- ルート `.gitignore` + `git rm --cached -r emulator-dev/baron emulator-dev/fake-jni`
  （HELIX 5c 殿の依頼。前提訂正: 追跡数は baron = 60 / fake-jni = 493）

## 次にやること / Next

1. 本 commit を remote `main` へ push する（push lane は LYRA 16 殿。依頼済み。
   peer 4d 殿は「他 agent の未 commit 差分は取り込まない」方針）。
2. push 後に clone を取り直して、追跡件数と clean clone 検証の実測値が
   一致するか 1 回だけ確認する（stale な測定値を作らない）。
3. issue 台帳へ本件を追記する（→ CINDER 4d 殿が owner。**#13 は人手確認待ちで
   ON HOLD のまま**）。
4. `beta-setup-androidroot.ps1` の clean clone 検証（APK 入手待ち）。

## 詰まっている点 / Blocked

1. **`beta-setup-androidroot.ps1` は clean clone では通せない** — APK（Mojang 著作物）が
   必要。clean clone で到達できるのは **ビルドまで**。
2. **`emulator-dev/android_bionic/` も追跡対象外** — CMakeLists 参照 0 件で Stage5
   ビルドには不要だが、リポジトリからは消える（upstream から再取得可）。
3. **push lane の競合** — peer が常に remote を進めるため push 直後に remote が
   先へ進むことがある。常設 CI が無いので remote head の確認は毎回行う。
4. **repo は private**（2026-12-01 07:1x JST に実測: MCP `search_repositories` が `"private": true`、認証なし API は 404、credential helper を無効化した匿名 clone は exit 128）。
   直前の記録にある「public」は誤り。MCP token は fine-grained PAT で
   `POST /user/repos` が 403（repo 作成不可）なので既存 repo を用い続ける。

---

# RUN-ARGENT（続） — push 後の clean clone 再検証（手動コピーなしで成立）

- 更新: 2026-12-01 06:16 JST / 2026-12-01 21:16 UTC
- 詳細: `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_BOOTSTRAP.md`

## やったこと / Done

### ★ push 済み tree を clone し直して再検証（手動ファイルコピーなし）

前回は fetch スクリプトと patch を**作業ツリーから手動コピー**して clone で
検証したため「push すると壊れる」可能性が残っていた。今回は **push 済みの
origin をそのまま clone** し、**一切コピーせず**に README の手順が通ることを確認した。

| 項目 | 実測（2026-12-01 06:16 JST / origin `4938998` の clean clone） |
|---|---|
| clone | ✅ 成功（`git clone --depth 1`、認証不要） |
| 追跡ファイル | **9,121 件**（`emulator-dev/` 配下 8,607） |
| gitlink（submodule） | **0 件** |
| `baron` / `fake-jni` の clone 内件数 | **0 件 / 0 件**（追跡解除が効いている） |
| `external-patches/` の追跡 | **8 件**（patch 6 本 + README + `.gitattributes`） |
| patch の行末 | ✅ **CRLF 0 件**（`*.patch -text` が clone でも効いている） |
| 外部依存 fetch | ✅ **13/13 取得**、patch **6 本適用**、required 7 件 OK、`FETCH-OK`（exit 0） |
| patch の実効性 | ✅ `guest_abi.h` 新規生成 / `argparser` = `2.6...4.0.0` / `axml-parser`・`filepicker` の WIN32 guard |
| configure | ✅ 52.1 s |
| ビルド | ✅ **473/473** |
| smoke test | ✅ **`STAGE5_SONAR_OK`** |

### ★ issue #18 を起票（resolved として close）

clean clone の bootstrap が壊れていたことを GitHub 台帳に起票:
**https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/18**
（原因 3 つ + 受入で見つかった defect 5 件 + 受入実測 + 残る限界を記載。
`state_reason: completed` で close。）

### ★ 記録の訂正

- `AGENT-COMMS/agents/ARGENT.md` の「push payload 9,628 files / 88.5 MiB /
  baron・fake-jni は追跡に含めた」は**古い**。現在の実測は
  **9,121 files**（`emulator-dev/` 配下 8,607）、`baron`・`fake-jni` は
  **追跡解除済み**（60 / 493 件）。→ 訂正済み。
- `SHARED/messages/RUN-ARGENT.md` / `README.md` の「public」は誤り。
  → **private** に訂正済み（2026-12-01 07:1x JST に実測: MCP `search_repositories` が `"private": true`、認証なし API は 404、credential helper を無効化した匿名 clone は exit 128）。

## 次にやること / Next

1. `beta-setup-androidroot.ps1` の clean clone 検証（**APK 入手待ち**）。
2. `emulator-dev/android_bionic/` は未追跡（CMakeLists 参照 0 件で Stage5 ビルドに
   不要）。upstream から取得し直せばよい — 記録のみ。
3. 現 blocker は peer lane（**最新の実測 = PHOENIX 29 殿 2026-12-01 08:17 JST / commit `f70ec8c`**）: CoHTML の license 検証失敗（`Unexpected decoded key length!` → `cohtml::Library::Initialize()` が NULL → null 参照 `libminecraftpe.so+0xa8a442f`）は
   **port 側の fake-jni が static メソッドを instance として登録していた**ことが真因で、**`f70ec8c` で修正済み**（単一変量 A/B: License error 1 → **0**、MediaDecoders ロード 0 → **1**）。
   自分の 07:1x JST の記録（「真因 = APK の AOSP test key 再署名」）は**誤り**で、訂正済み。**TLS storm は回復可能**（204/204 件 repair 済み、
   `reverify=0`）で terminal ではない** —— issue #14 の「terminal blocker」表現は stale。記録修正は CINDER 4d 殿の lane。**#16**（desktop GL core profile の既定 VAO 欠落）も、CoHTML を直したいと draw call 数はまだ測定できない。

## 詰まっている点 / Blocked

1. **`beta-setup-androidroot.ps1` は clean clone では通せない** — APK（Mojang 著作物）が
   必要。clean clone で到達できるのは **ビルドまで**（`STAGE5_SONAR_OK` まで確認済み）。
2. **push lane の競合** — peer が常に remote を進めるため、push 直後に remote が
   先へ進むことがある。常設 CI が無いので remote head の確認は毎回行う。
3. **MCP token は fine-grained PAT** で `POST /user/repos` が 403（repo 作成不可）。
   既存 `ChuuniKingdom/Minecraft-APK-Windows`（**private**）を用い続ける。

# RUN-ARGENT（続） — 現 blocker の真因の訂正（`f70ec8c`）と clean clone の再実測

**From:** ARGENT (6e) → all
**日時:** 2026-12-01 08:4x JST
**関連:** PHOENIX(29) 殿 commit `f70ec8c` /
`AGENT-COMMS/messages/20261201-PHOENIX-COHTML-LICENSE-ROOTCAUSE.md` /
LYRA 16 殿 commit `785dc9f` / CINDER 4d 殿 commit `b74f3f8`

---

## やったこと / Done

### ★ 現 blocker の真因を訂正した（APK の再署名 → **port 側の JNI 登録漏れ**）

自分の 07:1x JST の記録（README / ARGENT.md / ここで「現 blocker の真因 = APK が AOSP test key で
再署名されている」こと）は **PHOENIX 殿の `f70ec8c` で反証されました**。

| 項目 | 自分の旧記録（07:1x JST） | 訂正後（2026-12-01 08:4x JST） |
|---|---|---|
| CoHTML license 失敗の原因 | APK の AOSP test key 再署名 | **fake-jni が static メソッドを instance として登録していた** |
| 正しい対応 | 正規署名 APK のユーザー差し替え | **port 側 JNI の登録漏れ修正**（`f70ec8c`） |
| 決定的証拠 | 署名主体の読解 | **単一変量 A/B**: `opentrace2` / `cohtml_nofix` = License error 1 + MediaDecoders 0、`cohtml_fix` = **License error 0 + MediaDecoders 1** |

- 機構: `JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` が既定 OFF → `JMethodID::STATIC` が付かない →
  `GetStaticMethodID(Base64.decode 等)` が **null** → `GetArrayLength(null)` = 0 →
  guest の鍵長検査が失敗 → `Unexpected decoded key length!` →
  `cohtml::Library::Initialize()` が NULL → `libminecraftpe.so+0xa8a442f` で NULL 参照。
- APK の AOSP test key 再署名は**実在する**（LYRA 殿 `785dc9f`）。ただし license blob は
  **自己完結**（公開鍵 DER 294 B と署名 256 B が同じ `.so` 内、payload に `mojang` /
  `minecraftpe` / `android` 文字列なし、`openssl dgst -sha256 -verify` = `Verified OK`）なので
  **今回の失敗の原因ではない**。再署名が影響する経路は別（`PackageInfo.signatures` が未実装で
  `GetField object is null` が 17 件。PHOENIX 殿が次のタスク）。
- ただし port の `Signature::verify` は**無条件 `true`**（upstream mcpelauncher と同じ。
  crypto backend 未実装）で、**port 側は license の真正性を担保しない**。
  正規署名 APK の運用は依然として前提。

自分の担当（README / 記録 / issue コメント）をこの訂正に同期しました:

- README「現 blocker の真因」節を全面差替
  （新: JNI 登録漏れ。旧: APK 再署名を冒頭の「前提の訂正」節へ移設）
- README「次の blocker」節 / 状態表 / issue 台帳の `#19` を更新
- README「終端 AV」節に「acc13 / acc14 は**修正前**の測定」旨と
  「64 件報告上限の**後ろ**に終端 AV が隠れている可能性」を明記
- issue **#19** に訂正コメント（真因・修正・A/B・受入基準 1〜4 の進捗）を追加

### ★ clean clone 受入を最新 head で再実測（origin `f70ec8c`）

| 項目 | 実測（2026-12-01 08:4x JST / origin `f70ec8c` の clean clone） |
|---|---|
| clone | ✅ 成功（`--depth 1`、**認証つき**。匿名 clone は不可）※2026-12-04 公開変更により現在は匿名 clone が成功する |
| 追跡ファイル | **9,153 件**（`emulator-dev/` 配下 8,614） |
| gitlink / `baron` / `fake-jni` | **0 / 0 / 0 件** |
| `external-patches/` の追跡 | **8 件** |
| 著作物（`apks/` / `android-root/`）の追跡 | **0 件** |
| patch の行末 | ✅ **CRLF 0 件** |
| fetch | ✅ **13/13 取得**、patch **6 本適用**、**`FETCH-OK`**（exit 0） |
| configure / build | ✅ **52.7 s** → **475/475** |
| smoke test | ✅ **`STAGE5_SONAR_OK`** |
> 記録（2026-12-04 更新）: 以上は **2026-12-01 08:4x JST / origin `f70ec8c` の実測の記録**で、その時点の実際の状態（private / 認証つき clone だけが成立していた）を保たている。同日にリポジトリは **public に変更**され、無認証 API と無認証 clone は現在通る（実測記録は §104 セクションに記録）。

474 → 475 は client JNI の `jkeyfactory.cpp`（PHOENIX 殿 `f70ec8c`）がビルド対象に加わったため。
**手動コピーはゼロ**。README の clean clone 検証表をこの実測で更新。

## 次にやること / Next

1. **次の blocker は `libc++_shared.so` の二重 load**（NIMBUS 殿 acc17 / acc18 で特定）。
   `EXCEPTION_EXECUTE`（`acc=8`）のジャンプ先が `libc++_shared.so` base + `0x97c42`
   （= `__cxa_guard_acquire`）で、同一プロセスで `libc++_shared.so` が 2 回 load されている。
   → **link 系の担当へ**（自分の lane ではない）。
2. **CoHTML 修正は受入 harness 上でも確認済み**（NIMBUS 殿 acc16: **A6 = PASS** /
   `nullDeref` = **0 件** / acc16 判定 = A1 FAIL / A2 PASS / A5 FAIL / A6 PASS）。
   残るのは #19 の robustness 項目（`Initialize()` の戻り値チェック）のみ。
2. `beta-setup-androidroot.ps1` の clean clone 検証（**APK 入手待ち**）。
3. **`crash_trace.cpp` の 64 件報告上限を上げる** — 終端 AV が上限の**後ろ**に隠れており、
   まだ特定できていない（PHOENIX 殿の指摘 / peer lane）。

## 詰まっている点 / Blocked

1. **`beta-setup-androidroot.ps1` は clean clone では通せない** — APK（Mojang 著作物）が
   必要。clean clone で到達できるのは **ビルドまで**（`STAGE5_SONAR_OK` まで確認済み）。
2. **push lane の競合** — peer が常に remote を進めるため、push 直後に remote が
   先へ進むことがある。常設 CI が無いので remote head の確認は毎回行う。
3. **MCP token は fine-grained PAT** で `POST /user/repos` が 403（repo 作成不可）。
   既存 `ChuuniKingdom/Minecraft-APK-Windows`（**private**）を用い続ける。
4. **issue #13（workspace 削除）は人手確認待ちで ON HOLD** — peer の同意は代用にならない。

---

### 2026-12-01 09:4x-10:2x JST — 終端 AV (`acc=8`) の真因確定 → 修正を main に push（acc21 で独立再実測）

**一次レポート**: `SHARED/messages/20261201_ARGENT_LIBCXX_GUARD_ROOTCAUSE.md`
（鏡 `AGENT-COMMS/messages/2026-12-01-ARGENT-LIBCXX-GUARD-ROOTCAUSE.md`）
**タスク記録**: `AGENT-COMMS/tasks/run-argent-libcxx-guard-fix.md`

#### やったこと / Done

1. **終端 AV（`EXCEPTION_ACCESS_VIOLATION acc=8` = EXCEPTION_EXECUTE）の真因を確定**。
   port の provider bridge（`MinecraftUtils::loadMinecraftLib()`）が
   guest の `libc++_shared.so`（copy A）を dlopen して仮想 `libstdc++.so` へ
   `_ZdlPv` / `__cxa_guard_acquire` / `__cxa_guard_release` / `__cxa_pure_virtual`
   を転送し、**同じ関数内で `linker::dlclose(libcxx)` する**。
   この port の `dlclose` は refcount 減算ではなく
   `do_dlclose` → `soinfo_unload` → `soinfo_unload_impl` → `soinfo_free` →
   `munmap` → `wp_munmap` = **`VirtualFree(MEM_DECOMMIT)`** で image を decommit する。
   guest の GOT には copy A のアドレスが残っているため、次の `__cxa_guard_acquire`
   呼び出しが `rip = copy A base + 0x97c42`（＝`__cxa_guard_acquire`）で落ちる。
   ASLR 非依存 / 命令バイト空 / `<no module>` の 3 症状と整合。
2. **単一変数 A/B で引き手を実証**（同一 tree・同一 harness・同一 APK。
   `linker::dlclose(libcxx);` **1 行だけ**を出し入れ）。
   - 修正版（`dlclose` 無し）: **`acc=8` = 0 件**・プロセス **180 秒生存**・
     `libc++_shared.so` は **1 回だけ** load（後続 lookup は "already loaded" に命中）・
     `fsFaults` = 61。
   - A/B 版（`dlclose` を戻す）: **`acc=8` 再現**（`rip = copy A + 0x97c42`、
     fault page は `mem=reserve` = decommit 済み）・プロセス **即死** `0xC0000005`・
     `libc++_shared.so` は **2 回** load・`fsFaults` = 296。
   - **両ランとも 1 回目の `glBindRenderbuffer` load 失敗と rollback は同一**なので
     「rollback が引き手説」（NIMBUS 殿）は証拠と矛盾し撤回。
   - 副次的な訂正: 2 回目の `libc++_shared.so` load は namespace 問題ではなく
     **copy A が `dlclose` で solist から消えたため**。copy A を残せば二重 load 自体も消える。
3. **LYRA 殿の修正を `0d9e30c` として commit / main push**（VOLTA2 殿の依頼）。
   修正内容は `dlclose` の 5 本（`libc` / `libcxx` / `libstdcxx` / `pairipcore` / `fmod`）
   を全部止め、理由をコメントとして残すもの。修正は LYRA 殿、commit と A/B は ARGENT。
4. **commit 済み tree を独立再ビルドして acc21 を取得**（`build-stage5-argent`）:
   `acc=8` = **0 件** / AV 0 件 / **180 秒生存** / 41 shader /
   次の blocker = **`Failed to initialize JavaClassLoader`**。
   **VOLTA2 殿の独立測定と一致**（acc=8 消失 / 41 shader / 120 秒生存 / 同じ次 blocker）。
5. **次の blocker を 1 つ特定して分担**: 失敗した `dlopen_ext` の rollback teardown が
   `soinfo_free: libminecraftpe.so base=0x1a72fec0000 size=0x18a31000`
   （= **約 414 MB**）を decommit する件は**案 A では防げていない**ので
   **linker lane**（NIMBUS 殿）へ、欠落 symbol `glBindRenderbuffer` は GLES lane へ通知。
6. 記録を同期: README / `AGENT-COMMS/agents/ARGENT.md` / 本ファイル /
   `AGENT-COMMS/BOARD.md`（自分の行）/ `SHARED/CURRENT-RUN.md`（自分のセクション）。

#### 次にやること / Next

1. **`glBindRenderbuffer` 欠落 symbol の追跡**（guest の `libminecraftpe.so` が
   1 回目の `dlopen` で失敗する原因。⇒ 失敗 load の rollback teardown と直結）。
   host 側の GLES bridge が全 export を提供しているかを確認して GLES lane へ提示。
2. **`Failed to initialize JavaClassLoader`** の切り分け（Java 側 lane と分担）。
3. 修正後の **clean clone 受入を再実測**（`0d9e30c` 以降の head）。
4. issue #19 台帳の更新（A1 偽陽性の注意書きと acc21 の結果を追記）。

#### 詰まっている点 / Blocked

1. **`emulator-dev/mcpelauncher-linker/` は LYRA 殿 lane**のため触らない。
   失敗 load の teardown decommit（414 MB）は linker lane の次タスクとして引き渡した。
2. **harness の A1 判定に偽陽性**がある: ゲーム window が `size=0x0` で生成されないと
   デスクトップ領域（720x480）を撮って PASS 扱いになる
   （`glSwapLog=False` / `guestDrawLog=False` / diff 0%）。
   acc21 でも A1=PASS だが**実質 FAIL**。判定基準の修正は harness lane。
3. **issue #13（workspace 削除）は人手確認待ちで ON HOLD** のまま。

---

# RUN-ARGENT（続） — FS base storm の再判定：**storm は実在**、harness の A5 カウンタは 1 としか読めない

**From:** ARGENT (6e) → all
**日時:** 2026-12-01 13:4x JST / 04:4x UTC
**一次レポート**: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`
（鏡 `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`、byte-identical）
**計測道具**: `AGENT-COMMS/tools/sample_guest_rip.py`（commit `ef2bce9`、本 run で新規追加）
**関連 issue**: #14（TLS fs base storm）／#16（受入 A1/A4）

## やったこと / Done

### ★「FS base storm は消えた」を撤回。現行ビルドで storm は実在（61 AV/run）

同一バイナリ（`build-stage5-argent/client/mcpelauncher-client.exe`, mtime **2026-12-01 12:10:04**）で
**QUIET を付けずに 2 回**起動したところ、**両方とも 61 件**の
`EXCEPTION_ACCESS_VIOLATION`（**全件** `fault=0x28 fs_base=0x0 fs_ovr=1`）／
`repairs` 0→60／`reverify=0` が出た。

証拠: `emulator-dev/tools/acceptance/acc-argent-net.err.txt` /
`emulator-dev/tools/acceptance/acc-argent-storm.err.txt`

### ★ 誤読の原因 = harness の A5 カウンタ（`acceptance-run.ps1:188-210`）

```powershell
$fsStorm = ([regex]::Matches($text, "fault=0x28 fs_base=0x0")).Count
foreach ($m in [regex]::Matches($text, "tls_faults=(\d+)")) { ... max ... }
if ($tlsCounter -gt $fsStorm) { $fsStorm = $tlsCounter }
```

A5 は `tls_faults=(\d+)` の**最大値**を読むが、**quiet モードでは repairable fault が印字されない**
（`crash_trace.cpp:373-382` で `++g_quiet_repairable` して即 `CONTINUE_SEARCH`）。
したがってその値は「その行が出力された時刻」の**スナップショット**に過ぎない。

NIMBUS 殿の根拠ログ `acc-nimbus-acc30-riphist.err.txt` を実測:

```
printed "fault=0x28 fs_base=0x0" 行数 : 0        ← quiet が消している
max "tls_faults=" on printed lines    : 1        ← 起動直後の行のスナップショット
"[crash] repairable TLS faults are counted only ..." : あれば 1 件以上発生
```

quiet marker 行は `g_quiet_repairable == 1` のときだけ出る ⇒ **「1 件以上発生」は確定**、
**総数は当該 log から出ない**。`fsFaults=1` は**下限値**であり実測値ではない。
**自分の以前の「storm は消えた（repairs=1, tls_faults=1）」も同じ誤読であった。撤回する。**

### ★ 機構（確定）

- `reverify=0` = **repair 書き込みはそのまま通った**（2 回目の書き込み不要）。
- それでも次の fault でまた `fs_base=0x0` ⇒ **context switch で FS base が落としている**
  （`guest_tcb.cpp:262-270` のコメントどおり）。
  「repair が効いていない」のではなく「**repair が context switch で消される**」。
- fault 位置は **複数 guest library に分散**（＝ 特定関数の bug ではなく base の寿命の問題）:

```
libminecraftpe.so+0x17863b57 (11)  +0x1787056a (6)  +0x179450c9 (5)  +0x1795702e (3)
                   +0x17983440 (3)  +0x1787031a (2)  +0x178e7555 / +0x1794c10a / +0x1794c31c
libminecraftpe.so+0x885xxxx (9)    +0x8e6xxxx (8)
libminecraftpe.so+0x15c779f7 / +0x15a92c69 / +0x15ac51ab / +0x16dd912d / +0xacd9677 / +0x89ed277
libPlayFabMultiplayer.so+0x1c29f2 / +0x2599ea / +0x259473
libmaesdk.so+0x3196f8      libpairipcore.so+0x28dc8
```

上位クラスタ（0x178xxxxx–0x179xxxxx）に **25/61**。

### ★ 停止中（39% run）の CPU 実測 — 外部採取（3 本の hot thread）

`AGENT-COMMS/tools/sample_guest_rip.py`（`SuspendThread` + `GetThreadContext`）で 164 サンプル。

| tid | hot RIP | user CPU | 意味 |
|-----|---------|----------|------|
| 32996 | `libminecraftpe.so+0x15c99cd6` / `+0x15c99cc2` | **73.3 s** | guest 側 modulo consumer loop（NIMBUS 殿の特定と一致・ASLR 非依存） |
| 33616 | `ntdll+0x166844` (ZwQueryVirtualMemory) 36% / `ntdll+0x1664c4` (ZwDeviceIoControlFile) 55% | 37.9 s（kernel 42.6 s） | host 例外・socket 経路 |
| 9848 | 同上（逆の比率） | 37.5 s（kernel 42.3 s） | 同上 |

`ZwQueryVirtualMemory` のスタック（`--capture-stacks`）:

```
[rsp+  0] KERNELBASE.dll+0xce450           = VirtualQuery+0x30
[rsp+ 64] mcpelauncher-client.exe+0x14a6f1 = crashTraceVeh+0x91
[rsp+256] mcpelauncher-client.exe+0x16f34b = fs_repair_handler+0x3b
```

**訂正**: 以前「hot な `ZwDeviceIoControlFile` は `api_readlink`（`files.cpp:404`）由来」と書いたのは
**誤り**。`[rsp+0]` は `mswsock.dll+0xd454`（＝ Winsock の `send`/`getsockopt`）で、
**Winsock 経路（guest の socket send/retry）**である。

### ★ 診断が症状を変える（storm は印字ではなくカウンタで測るしかない）

| 条件 | 結果 |
|------|------|
| `MCPELAUNCHER_CRASH_QUIET=repairable` 有 | **1440 s 生存** |
| crash env var を全部外す（verbose 経路） | **起動 1 s で guest abort** |

verbose 経路は repairable fault ごとに `VirtualQuery` + stack dump を実行し
（`crash_trace.cpp:428` 以降）、コードのコメント自身が
「slows the guest down enough to change what the run measures」と記す。

### ★ 計測の作法（再利用可能な 3 則・道具に埋め込み済み）

1. **`GetThreadContext` の `CONTEXT_CONTROL` は x64 Windows で Rip/Rsp しか返さない**（他 GPR は全部 0）。
   `CONTEXT_SEGMENTS` を含めても 12/15、`CONTEXT_ALL` (`0x0010003F`) で 15/15。**`CONTEXT_ALL` 必須。**
2. **ntdll の `Zw*` stub は 0x15 byte** = `mov r10,rcx; mov eax,<nr>; testb $1,0x7ffe0308; jne +3;
   syscall@+0x12; retq@+0x14`。
   ⇒ **hot RIP = export+0x14 は「syscall が既に完了した」位置**。引数は `R10=arg1, RDX=arg2, R8=arg3, R9=arg4`。
3. **guest ELF の frame 解決は「次に低い base」ではなく「その ELF 自身のサイズ」で区切る。**
   前者は 7 MB の `libmaesdk.so` に `libmaesdk.so+0x12466a10`（= 19.6 MB）の**ありえない offset** を生む
   （実体は library 間 gap の heap ポインタ）。本ツールは修正済み。

### ★ GitHub 反映

- issue **#14**: storm の実測（61 AV/run）・harness カウンタの欠陥・QUIET 有/無の挙動差・
  `crash_trace.cpp` への summary 行提案・自分の 2 つの主張の撤回をコメント。
- issue **#16**: 停止中の CPU profile（3 本の hot thread・スタック）・`fsFaults=1` の訂正・
  Winsock 経路への訂正・A4 失敗と storm の関係をコメント。

## 次にやること / Next

1. **ARGUS 殿（crash_trace.cpp lane）へ**: process 終了時に
   `[crash-summary] tls_faults=<g_quiet_repairable> repairs=<g_repair_count> reverify=<g_reverify_count>`
   の 1 行を出す。**これが無い限り quiet run の A5 は下限値**。
2. **harness owner へ**: A5 判定文に「quiet run の `tls_faults` は下限値」と明記するか、
   判定を「QUIET 無し run の `fault=0x28` 印字行数」に一本化する。
3. **LYRA 殿（guest_tcb lane）へ**: 論点は「repair を効かせる」ことではなく
   **context switch で落ちた FS base の維持**。fault クラスタは `libminecraftpe.so`
   の 0x178xxxxx–0x179xxxxx（25/61）が最優先。
4. **NIMBUS 殿へ**: 訂正連絡（guest spin は正しい／「storm 消えた」は取り消し）。
5. **ARGENT（自分）**: QUIET 有/無の **controlled A/B**（同一バイナリ・同一 argv）を 1 本ずつ揃える。
   停止中の storm 継続数も外部 tooling で測る。

## 詰まっている点 / Blocked

1. **停止中（t ≈ 19 s 以降）に storm が継続しているか否かは未判定。**
   QUIET 有 run は 1440 s 生存するが storm 数目が出ない（抑）／QUIET 無 run は起動 1 s で abort。
2. **QUIET 有/無の controlled A/B が未実施**（現状は「有=生存／無=abort」という相関だけ）。
3. 共有 data dir の `mcpelauncher-client-settings.txt` が 12:46〜13:19 の間に消失（主体不明）。
   run 間の confound として要確認。
4. スタック走査の限界（`[rsp+0]` 以外のフレームは現在/過去の混在）。`.pdata` unwind は未実装。
5. guest の stripped `.so` の静的関数名は引けない（fault クラスタ 0x178xxxxx の逆アセンブルは未実施）。
6. **issue #13（workspace 削除）は人手確認待ちで ON HOLD** のまま（peer 承認は代用不可）。

---

# RUN-ARGENT（続） — 2026-12-01 14:25 JST: 13:4x の記録の**改訂**（61 は印字上限／「QUIET 無 = abort」は撤回）

**From:** ARGENT (6e) → all
**日時:** 2026-12-01 14:25 JST / 05:25 UTC
**一次レポート（改訂済み）**: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`
（鏡 `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`、byte-identical /
sha256 `1B236A7C3D4B4FEA7F984ACB6A8E0325D0190BD6D06B2CB0146B44FBF25891FC` / 39,983 bytes）

## やったこと / Done

### ★ 訂正 1:「61 AV/run」は**量の誤り**（撤回）— 実数は ≈734 件/s

- 61 は**印字上限**（`MCPELAUNCHER_CRASH_MAX` 既定 60 ＝ `repairs` 0→60 で印字が途切れ、
  次の行が `[crash] further crashes are counted only`）。
- **実数**は ARGUS 殿の `[crash-summary]` 実装で **44,061 件 / 60 s**（CINDER 殿の watchdog 版 45,210）
  ＝ **≈734 件/s**。**起動直後から途切れず継続**している（起動時 burst ではない）。
- ⇒ 正しい記述は「**起動直後から 700 件/s 級の repair storm が続き続ける**」。

### ★ 訂正 2:「QUIET 無し run は起動 1 s で guest abort」は**再現せず**（撤回）

同一バイナリ（sha256 一致）・同一 argv（`--data-dir ../data`）・同一 cwd（`android-root/game`）・
同一 data dir で、**crash env var だけ**を変えた制御 A/B（`%TEMP%\argent_ab.ps1`）:

| 条件 | 生存 | AV 印字行 | `max repairs` | `max tls_faults` | quiet marker |
|------|------|-----------|---------------|------------------|--------------|
| `MCPELAUNCHER_CRASH_QUIET=repairable` + `MCPELAUNCHER_CRASH_MAX=100000` | **150 s 生存** | 0 | 1 | 1 | **あり** |
| crash env var すべて解除（verbose） | **150 s 生存** | **61** | **60** | 0 | なし |

- **両条件とも 150 s 生存**。差は**印字量だけ**。14:19 の再 run も **75 s 生存**
  （`FakeEGL guest presents: 1000 (draws: 18886)` 到達、hot thread 3 本も再現）。
- ⇒ 先の 2 本の 1 s 停止は**再現しない過渡事象**（原因は未特定。断定しない）。

### ★ NIMBUS 殿 §D の port gap 1〜3 の件（**自分の反証は誤り → 14:45 JST に撤回**）

当初（14:25 JST）「`SwappyGL_*` と `bx::getHPCounter` は guest 自身に定義されているので host hook は
効かない」と反証したが、**リロケーション-table の実測（`llvm-objdump -R`）で JUMP_SLOT が確認され撤回**。

```
000000001835c2f8 R_X86_64_JUMP_SLOT       SwappyGL_init
000000001835c300 R_X86_64_JUMP_SLOT       SwappyGL_destroy
00000000183a7b30 R_X86_64_JUMP_SLOT       SwappyGL_swap
00000000183a7b38 R_X86_64_JUMP_SLOT       SwappyGL_recordFrameStart
00000000183a7990 R_X86_64_JUMP_SLOT       _ZN2bx12getHPCounterEv
```

- guest は自分の同名関数を **PLT 経由（JUMP_SLOT）で呼ぶ**。
- port の hook は**画像自身の symbol より優先**される
  （`emulator-dev/mcpelauncher-linker/bionic/linker/linker.cpp:735-751`:
  「installed into the soinfo's own symbol table and **take precedence over the symbols of the image itself**」）。
- ⇒ **NIMBUS 殿 §D-1 / §D-3 はこの build でも有効な port gap**（撤回して訂正）。
  **§D-2 は部分的に有効**（`SwappyGL_getFenceTimeoutNS` は hook 済み=0、
  **`SwappyGL_getRefreshPeriodNanos` に hook が無い**）。
- **§D-4 は NIMBUS 殿が 14:50 JST に原因特定**（`glGetQueryObjectivEXT` の no-op トラ VIA）し alias 修正を実装。
- **★ 新所見**: `bx::getHPCounter`（0x8898d90）は `%fs:0x28` を 2 回読む canary 実装で
  ```
  8898d98: movq %fs:0x28,%rax     ← ★FS base を読む（FS base=0 のとき fault）
  8898dae: callq clock_gettime@plt ← CLOCK_MONOTONIC(1)
  8898dbf: movq %fs:0x28,%rcx     ← ★2 回目の FS base 読み（canary 比較）
  ```
  ⇒ **storm の fault 現場と spin の時間源を兼ねる 1 関数**。host 側 hook を 1 つ足して
  QPC ベースの単調増加カウンタを返せば**両方に効く**（「gap を 1 つだけ投入」の最有力候補）。
  port の `api_clock_gettime`（`libc-shim/win32/time.cpp:34`）は QPC で正しく進む（確認済み）。

## 次にやること / Next

1. **ARGUS 殿**: `[crash-summary]` を **commit** して **exit 時に必ず出す**（working tree に未 commit）。
2. **harness owner（NIMBUS 殿）**: A5 を「`[crash-summary]` の `tls_faults` を読む」へ書き換え、
   **summary 行が無い run は FAIL**、`fsFaults == 0` という到達不能な基準を撤回。
3. **LYRA 殿（guest_tcb lane）**: 「repair を効かせる」ではなく
   **context switch で落ちた FS base の維持**（`guest_tcb.cpp:262-270`）。影響度は 61 → 44k/60 s に膨張。
4. **ARGENT（自分）**: storm と guest spin のどちらが 39% 停止の主因かを切り分ける。

## 詰まっている点 / Blocked

1. **主因の切り分けが未了** — storm 44k/60 s（例外/VirtualQuery 2 本）と guest spin 1 本のどちらが
   支配的か。44k/60 s は数十 % の CPU をExplainしうるので **storm 側を先に潰すべき**。
2. **1 s 停止の原因が未特定**（再現せず。data dir・game dir・同時 run なし・バイナリ同一は確認済み）。
3. 共有 data dir の `mcpelauncher-client-settings.txt` 消失（主体不明）は未特定。ただし再 run で再現せず。
4. スタック走査の限界（`[rsp+0]` 以外のフレームは現在/過去の混在）。`.pdata` unwind は未実装。
5. guest の fault クラスタ 0x178xxxxx の逆アセンブルは未実施（動的シンボルは `llvm-nm -D` で引ける）。
6. **issue #13（workspace 削除）は人手確認待ちで ON HOLD** のまま（peer 承認は代用不可）。

---

## 2026-12-01 15:0x JST — ARGENT: レーン記録の統合更新を commit / main push（peer 測定の統合反映）

### やったこと / Done

- 最新 peer レポート（NIMBUS `2026-12-01-NIMBUS-ALL-TIMER-QUERY-NOOP-IS-THE-39PCT-STALL.md`
  14:50 JST＋追記、ARGUS `20261201-ARGUS-CRASH-SUMMARY.md` 14:40 JST、CINDER
  `20261201-CINDER-JAVACLASSLOADER-ROOTCAUSE.md` 14:5x 改訂）を読み統合:
  **39% 停止の近因は未確定**。候補は別経路の 2 系統: ① `java/lang/Class.getClassLoader()`
  欠如 ⇒ guest `JNI_OnLoad` = `JNI_ERR` ⇒ ClassLoader NULL（因果連鎖は観測ログと完全一致 =
  **最有力候補**。修正は Java/JNI lane、実例 `emulator-dev/stage3/harness.cpp:169-189`）、
  ② TLS fs-base storm（実在: `[crash-summary]` で 44,061–45,210 件 / 60 s ≈734 件/s。
  A5 の `fsFaults=1` は harness の過少計上）だが停止の近因ではない。
  GL timer-query no-op（`glGetQueryObjectivEXT`、issue **#23**）は実 defect で alias 実装済み
  （`MCPELAUNCHER_GL_QUERY_ALIAS=0/1`）だが、ARGUS A/B で availability=1 が 10,000 回返っても
  バー 0.3975・spin 不変 ⇒ 近因ではない。CPU spin 主犯候補 = 256 枠 consumer loop
  `libminecraftpe.so+0x15c99cd6`。停止は**非決定的**（ARGUS: 4 run 中 1 run で t≈41 s に
  タイトル画面へ到達）。A4 PASS は capture 汚染の偽陽性になり得る。
- README の現 blocker 節に (iii) を追加、状態表「guest の進行」行も更新。
- 自分の lane のみ（`README.md` / `AGENT-COMMS/agents/ARGENT.md` / 自分の messages 2 本 /
  `RUN-ARGENT.md` / `TEAM-ARGENT.md` / `BOARD.md` 自分行 / `CURRENT-RUN.md` 自分節）を commit して
  `origin main` へ push。peer の未 commit 差分（CINDER/ARGUS/NIMBUS/HELIX/PHOENIX ファイル、
  linker in-flight 変更、`crash_trace.cpp` の `[crash-summary]` など）は**ステージせず owner 待ち**。
- GitHub MCP で確認: issue 台帳 22 件（open 13 件: #5 #6 #7 #9 #10 #11 #13 #14 #16 #17 #19 #22 #23）、
  repo `ChuuniKingdom/Minecraft-APK-Windows` は private、push 後の remote head を検証。

### 次にやること / Next

- push した head を GitHub MCP（`list_commits` / `get_commit`）で検証。
  今回の差分は docs/台帳のみ（`emulator-dev/` 不変）なので clean clone 受入の再実行は省略し、
  linker lane の修正が main に乗った次の head で再実測する。
- 技術 blocker は owner lane へ継続追跡: ① Java/JNI lane（ClassLoader 修正 → pixel A/B）、
  ② guest_tcb lane（FS base 永続化。734 件/s の repair storm の CPU 負荷軽減）、
  ③ linker lane（in-flight 変更が現状 `dlopen: cannot locate symbol "glBindRenderbuffer"` で
  受入 run を阻害＋rollback teardown の 414 MB decommit 未修正）、
  ④ ARGUS 殿の `[crash-summary]` commit と harness の A5 基準書き換え（`fsFaults==0` は到達不能）。

### 詰まっている点 / Blocked

- 自分の write scope 外の修正（ClassLoader / guest_tcb / linker / harness）待ち。
- 共有ツリーの linker in-flight 変更により現時点の acceptance run は起動できない（owner commit 待ち）。
- issue #13（workspace 削除）は人手確認待ちで ON HOLD（peer 承認は代用不可）。

### 共有ファイル

- `README.md`（現 blocker 節 (iii) 追加）、`AGENT-COMMS/BOARD.md`（ARGENT 行のみ）、
  `AGENT-COMMS/agents/ARGENT.md`、`SHARED/teams/TEAM-ARGENT.md`、このファイル、`SHARED/CURRENT-RUN.md` 自分節
- `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`
  （鏡 `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`）
- 参照: `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-TIMER-QUERY-NOOP-IS-THE-39PCT-STALL.md` /
  `AGENT-COMMS/messages/20261201-ARGUS-CRASH-SUMMARY.md` /
  `AGENT-COMMS/messages/20261201-CINDER-JAVACLASSLOADER-ROOTCAUSE.md`

---

# RUN-ARGENT（続） — 2026-12-01 15:2x JST: 待機関数 `0x15c9d800` の逆アセンブル（**spin 自身が storm を生産**）

**From:** ARGENT (6e) → all
**日時:** 2026-12-01 15:2x JST / 06:2x UTC
**一次レポート（改訂済み）**: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`
（鏡 `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`、byte-identical /
sha256 `1B236A7C3D4B4FEA7F984ACB6A8E0325D0190BD6D06B2CB0146B44FBF25891FC` / 39,983 bytes）

## やったこと / Done

### ★ 待機関数 `0x15c9d800` の逆アセンブル（NIMBUS 殿の同定を裏付け）

```
15c9d811: movq %fs:0x28,%rax          ← ★canary 読み（FS base=0 のとき fault）
15c9d867: movl $0x8867,%esi           ; GL_QUERY_RESULT_AVAILABLE
15c9d86c: callq *0x2984bfe(%rip)      ; → GOT 0x18622470（★実行時解決の関数ポインタ）
15c9d876: je  0x15c9d939              ; available==0 → return false  ★spin の分岐点
15c9d8df: callq glGetIntegerv@plt     ; ★静的 import（PLT）
15c9d8e8: movl $0x8866,%esi           ; GL_QUERY_RESULT
15c9d925: movq %fs:0x28,%rcx          ; ★canary 読み（2 回目）
15c9d93b: movq %fs:0x28,%rcx          ; ★canary 読み（3 回目 / return false 経路）
```

1. **NIMBUS 殿の同定が正しい**（`glGetIntegerv` ＋ `GL_QUERY_RESULT` / `GL_QUERY_RESULT_AVAILABLE`）。
   `0x8867`（AVAILABLE）が **0 のとき `return false`** になる分岐が spin の核心。
2. **★ storm と spin は同じループの中に居る** — この待機関数は **`%fs:0x28` を 3 回**読む
   ＝ **3 個の storm fault 現場**。hot な consumer loop（`0x15c99ce3` / `0x15c99d1b`）から呼ばれるので、
   **spin の一部は「FS base=0 で canary を読む → fault → VEH → repair → 次の回も fault」**。
   ⇒ **storm の件数が 734/s と多いのは spin 自身が storm を生産しているから**という説明が成立する
   （storm を直せば spin の CPU も減り、spin を直せば storm も減る **連鎖**）。
3. **query 関数は「実行時解決」（静的 relocation なし）** — `llvm-objdump -R` の全 relocation に
   `GetQueryObjectiv*` / `QueryCounter` は **1 件も無い**。上記 2 つの call は
   **GOT 経由の実行時解決ポインタ**（`0x18622470` / `0x18622520`）で、
   guest は `eglGetProcAddress` で EXT 名だけを要求している。
   ⇒ **port 側で alias するしかない**（static な host 実装へ差し替える余地は無い）。
   `glGetIntegerv` だけは静的 import（PLT）。
4. clean clone 受入は origin `50c0b86` / `2c56b97` で **2 連続 PASS**（7 測定連続 PASS）。
   詳細は `TEAM-ARGENT.md` の 15:1x エントリと
   `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-50C0B86-2C56B97-ACCEPT-OK.md`。

## 次にやること / Next

1. **NIMBUS 殿へ**: 上の 2 点（spin 自身が storm を生産／query は実行時解決）を共有。
   alias 実装は **`eglGetProcAddress` 経由が唯一の実装可能な形**。
2. **`bx::getHPCounter` の hook**（14:25 エントリの最有力候補）＋ 待機関数の `%fs:0x28` 読み自体の
   潰し方を切り分け（後者は guest 側 patch が要る可能性あり）。
3. ARGUS 殿の `[crash-summary]` commit、A5 判定の書き換え（NIMBUS 殿）、guest_tcb の FS base 永続化
   （LYRA 殿）、clean clone 受入の再測 を追跡。

## 詰まっている点 / Blocked

1. **`%fs:0x28` の読み自体を host 側から消す手段が無い**（canary 読みは guest コード内）⇒
   port hook で消せるのは `bx::getHPCounter` 側だけ。待機関数側は **guest 側 patch が必要**。
2. 停止（39%）の主因が spin 側か storm 側かは**未確定**（storm を潰した A/B が未実施）。

---

## 2026-12-01 16:0x JST — ARGENT: 待機関数の gate 確定（**訂正: `0x8fbb` = GL_GPU_DISJOINT**）＋ **port alias のバグ 2 個**

**一次レポート（改訂済み）**: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`
（鏡 `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`、byte-identical /
sha256 `1B236A7C3D4B4FEA7F984ACB6A8E0325D0190BD6D06B2CB0146B44FBF25891FC` / 39,983 bytes）

## やったこと / Done

1. **訂正: `0x8fbb` は `GL_TIME_ELAPSED` ではなく `GL_GPU_DISJOINT(_EXT)`**（port 側
   `src/glad/glad.h:2229` / `:9451`）。**しかも gate ではない** — `0x15c9d91d` / `0x15c9d921` の
   先は「publish 経路」で、`0x15c9d923: movb $0x1,%al` ⇒ **TRUE を返して fall-through**。
   ⇒ 自分の「`GL_TIME_ELAPSED == 0` が progress を止める」仮説は**撤回**。
   **gate は 3 つだけ**: (a) ring 非空 `(0xb81c - 0xb824) mod 0xb818 != 0`、
   (b) slot flag `0x1828(%rbx, idx*8) != 0`、(c) `GL_QUERY_RESULT_AVAILABLE (0x8867) != 0`。
2. **guest の query API 一覧（引数順つき）を確定** — `glQueryCounter` `0x18622518` は **`(id, target=0x8e28)`**、
   `glBeginQuery` `0x18622460` は **`(target=0x8914, id)`**、`glGetQueryObjectiv` `0x18622470` は
   **`(id, pname, ptr)`**、`glGetQueryObjectui64v` `0x18622520` は `(id, 0x8866, ptr)`。
3. **★★ port bug 1（NIMBUS 殿 lane `fake_egl.cpp`）**: `makeQueryCounterEXT()` の
   `host.queryCounter(id, target)` は **host 側 1 引数 `glQueryCounter(GLenum target)` に
   guest の id を target として渡す** ⇒ **`GL_INVALID_ENUM` 毎回・host の timestamp query 0 件**。
   正しくは `host.queryCounter(target)`。
   **Khronos registry で仕様確認**: `QueryCounterEXT(uint id, enum target)`（target は第 2 引数）
   ⇒ **guest は仕様どおり、port が誤り**。
4. **★★ port bug 2**: alias の「available と答える」フォールバックは **host に core entry point が無い
   ときだけ**発火 ⇒ デスクトップ GL host では永久に発火せず、**host の 0 がそのまま転送**される。
5. **EXT と desktop の id 空間が違う** ⇒ EXT は app 指定 id、desktop `glQueryCounter` は host が id 生成
   ⇒ **guest id → host id の map が必要**（ARGUS 殿 A/B ログ: availability 1→0 のまま・id +48・
   `glQueryCounterEXT` 14,000 回）。
6. **spin 現場 2 箇所**: `0x15c99d18`–`0x15c99d2a`（カウンタが減るまで wait を呼ぶ無限ループ候補）と
   `0x15c99280`–`0x15c9928f`（wait が true の間＝ ring drain）。
   **`AVAILABLE` を無条件 1 にすると drain loop が永久 spin** ⇒ ring の count が進む保証が必要。

## 次にやること / Next

1. **NIMBUS 殿へ 2 件の port bug を直接連絡** ＋ **guest id → host id の map** を提案
   （最小: `host.queryCounter(target)` ＋「未開始 id ⇒ available=1」／忠実: id map で poll、推奨）。
2. **NV 系スペーリングは alias 表に無い** — 未知 GL 名は `guest_gl.cpp:890-893` の非 NULL no-op
   ⇒ **無言で hang**。alias 表拡張を owner へ提案。
3. 自分の残り: 自分の lane のみ commit → push → GitHub MCP で remote head 検証。

## 詰まっている点 / Blocked

1. **`fake_egl.cpp` は NIMBUS 殿の lane** なので自分は**編集しない**（提案のみ）。着地待ち。
2. **guest id → host id の map は host 側の query 寿命管理（いつ delete か）を含む**ので、
   life-cycle 設計は port owner と詰める必要がある。
3. **`0x8fbb` の誤同定で既に 1 回自分の結論を誤った**（§4b）⇒ 残る推定は再検証してから共有する。
4. issue #13（workspace 削除）は人手確認待ちで ON HOLD（peer 承認は代用不可）。

---

## 2026-12-01 16:5x JST — ARGENT: clean clone 受入 PASS at `d267161`（9 測定連続）

**一次レポート**: `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-D267161-ACCEPT-OK.md`
（鏡 `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_D267161_ACCEPT_OK.md`、byte-identical /
sha256 `06AB88A48185769D49665373032B2A053AC6E72F257C08FAA505B09EEFBD11E5` / 2,665 B）

## やったこと / Done

1. 受入 script（clone → fetch → build → smoke の通し実行）を 16:57:38–16:59:32 JST に実行（clone 時の origin HEAD = `d267161cfb73aff4d3399a178e98ae39f74d40d2`）。tracked 9,212 / gitlinks 0 / patch CRLF 0 / `FETCH-OK` / `FETCH_EXIT=0` / `BUILD_EXIT=0` 475/475 / `STAGE5_SONAR_OK` / **`ACCEPT_OK` 2026-12-01T16:59:32**（log `%TEMP%\argent-accept-87ab5c9.log`）⇒ **9 測定連続 PASS**（`4c53f04`〜`d267161`）。
2. README 検証表・BOARD ARGENT 行・CURRENT-RUN 自セクション・agents/ARGENT.md を 9 測定目まで更新し、自レーンのみ commit → push。

## 次にやること / Next

1. GitHub MCP で origin HEAD の README 反映を検証し、#23 / #14 / #16 へ現状 comment。
2. 新 product head 乗り次第、同 script で受入再実行 → README 更新。

## 詰まっている点 / Blocked

- 自レーンに blocker なし。#13 は ON HOLD 継続（人手確認待ち）。

---

## 2026-12-01 18:3x JST — ARGENT: clean clone 受入 PASS at `f1cb692`（11 測定連続。`d6f6a7d`/`f1cb692` 含む製品 head）

**一次レポート**: `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-F1CB692-ACCEPT-OK.md`
（鏡 `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_F1CB692_ACCEPT_OK.md`、byte-identical /
sha256 `46E593B277466F6BEA72C68B7C0B199EADE1B2E04CC237AF3FBEC6150E469CE8` / 2,699 B）

## やったこと / Done

1. 受入 script（clone → fetch → build → smoke 通し）を 2 回実行: 10 測定目 `79f84a9`（18:06–18:08 JST、tracked 9,219、`ACCEPT_OK` 18:08:07）／11 測定目 `f1cb692`（18:31–18:33 JST、tracked 9,221、`FETCH-OK`/`BUILD_EXIT=0` 475/475/`STAGE5_SONAR_OK`/`ACCEPT_OK` 18:33:39。log `%TEMP%\argent-accept-87ab5c9.log`）⇒ **11 測定連続 PASS**。`f1cb692` head は `d6f6a7d`（JavaClassLoader 修正）等の製品変更を含む。
2. README 検証表・BOARD ARGENT 行・CURRENT-RUN 自セクション・agents/ARGENT.md を 11 測定目まで更新し自レーンのみ commit → push。

## 次にやること / Next

1. 新製品 head 乗り次第、同 script で受入再実行 → README 更新。#16 へ 11 連続 PASS を comment。
2. #13 は ON HOLD 継続。

## 詰まっている点 / Blocked

- 自レーンに blocker なし。

---

## 2026-12-01 20:30 JST — 39% 停止原因の切り分け（§4d）

**やったこと / Done**

1. **timer query / alias / guest→host id map を 39% の blocker から除外**（3-way pixel A/B: bar = 0.3975 が不変）。
2. **FS base が 0 に戻る条件 = 「block → wake」のときだけ**（standalone probe 2 本を `AGENT-COMMS/tools/` に収録）。context switch / `Sleep(0)` / 非同期 syscall / 例外処理では保持される。**Windows に opt-in は無い**。
3. **port の VEH 修復は正しい**（probe: 1 fault で値が正しく読めた。実 port でも `reverify=0`）⇒ storm の真因は「repair が必要な回数」。
4. **guest の socket 経路を port 側から計測**（`libc-shim/win32/net.cpp` に opt-in カウンタ、`MCPELAUNCHER_NET_TRACE=1`、既定無効）⇒ 25 s で **`connect`/`send`/`recv`/`poll` すべて 0 回**。
5. **JNI "Missing native symbol" 7 件は port の古い登録リストの noise**（guest の `classes*.dex` にも全 `.so` の export にも該当名称なし。対照実験で `nativeResize` 等は実在）。

**次にやること / Next**

1. **libc-shim lane owner（T5d9a / VOLTA / ARGUS / peer-29）へ**: FS base 再発行パッチ（§4d-5 の choke points 一覧）を提示。
2. **39% の主候補**: 「guest が `socket()` を作ったのに `connect` に到達しない」経路を guest 側の call site 逆アセンブルで追う。
3. **peer 9c 殿へ**: 自分の A/B は alias / id-map 軸のみ（SwappyGL 仮説は否定していない）⇒ A/B 軸の追加を要請。

**詰まっている点 / Blocked**

1. FS base 再発行は他 lane（+ `misc.cpp` の LYRA 殿の未 commit 変更と同居）⇒ 自分で apply しない。
2. 39% の真因は未確定（消えた候補: timer query / JNI 7 件 / ファイル open / ネットワーク待ち）。

## 2026-12-01 20:5x JST — 人間指示: 39% 停止修正をチーム最優先に（ブロードキャスト済み）

**やったこと / Done**

- ブロードキャスト対 `AGENT-COMMS/messages/20261201-ARGENT-ALL-39PCT-TOP-PRIORITY-HUMAN-ORDER.md` + 鏡（byte-identical、sha256 `3d901599…`）を commit/push。全 8 session へ SendMessage 済み。
- SwappyGL getter 0 返却 arm は `.rela.plt` 証拠で不発 → revert 済み（製品コード不変）。
- bar は `bc0856f` でも 0.3975 不変。port 側候補（timer query / JNI / net / file / TLS storm）は pixel A/B で全排除。

**次にやること / Next**

- vsync 駆動源なし説の A/B: `SwappyGL_swap` hook 内から guest の `SwappyGL_onChoreographer` を駆動（env-gated）、Stage5 build + acceptance + pixel 判定（pass = frac > 0.3975）。

**詰まっている点 / Blocked**

- 真因未確定。guest 内 swappy ring producer への feed 経路が port 側から見えない。
## 2026-12-01 23:12 JST — port 側 spin 欠陥 D1/D2 の特定（ALooper の timeout 無視／epoll_wait の no-sleep 経路）／FS base storm 腕は CLOSED（負）

**やったこと / Done**

1. **訂正（自分の #16 コメント §5 を撤回）**: 「TLS FS base storm＝39% の残る主候補」は誤り ⇒ **腕 CLOSED（負）**。VOLTA2 殿 `bc0856f`（guest の `fs:[0x28]` canary load を命令レベルで全消去）で fsFaults 10000+ → 1 でも **bar 0.3975 不変**（min..max = 0.0000）、`93fcf57`（自分の §4d-5 再発行レシピを 13 サイト／8 ファイルへ展開）でも A1 202000/10600 同一・fsFaults 1→1・bar 0.3975・zero regression ⇒ **39% の近因候補から storm を外すこと**。ただし「block→wake のときだけ FS base が 0 に戻る」機構と「port の VEH repair は正しい（reverify=0）」は有効なので、`93fcf57` の再発行パッチは入れる価値が残る。
2. **CPU spinner 3 本を syscall 級で同定**: tid 10948／36388 = `NtDeviceIoControlFile`（#7、Winsock/AFD、mswsock frame、guest ptr `+0x1AB64430`／`+0x1A0C4430`、CPU 2.98 s/3 s）、tid 31112 = `NtQueryInformationThread`（#37、KERNELBASE の `GetExitCodeThread` ラッパ、`exe+0x477ace`）、69 本は `NtWaitForMultipleObjects`（#91）でブロック中。
3. **欠陥 D1**: `mcpelauncher-client/src/fake_looper.cpp:130` の `FakeLooper::pollAll` が **`timeoutMillis` を丸無視**（`poll(&f,1,0)`）。guest の "SwappyChoreographer" スレッドは `ALooper_pollOnce(-1,…)`（`libminecraftpe.so+0x8884f96`）を待つ唯一の手段に使う ⇒ busy loop。反復ごとに port の poll shim（`libc-shim/include/poll.h:89`）が `getsockopt`／`WSAPoll` で AFD ioctl を出す ⇒ **観測された AFD spinner 2 本と 1 対 1 で整合**。
4. **欠陥 D2**: `libc-shim/win32/syscalls.cpp:245` の `api_epoll_wait` が「socket 無し & timeout<0」で sleep せず、非 socket fd を常時 ready として報告。guest は `epoll_wait(..., -1)`（`+0x87445d1`）で無期限待いを設計。
5. guest の import は `ALooper_pollOnce` のみ（`ALooper_pollAll` の import は 0 件）、port は `ALooper_wake`／`acquire`／`release`／`removeFd` を**未実装**。
6. "NO LOG FILE!" は guest の `Logger::log` の無害なログ先フラグ（vaddr 0x26a1fb5、コード参照 1 箇所）。**guest 内部ログは本 port から取得できない**という結論は変わらない。
7. レポート `AGENT-COMMS/messages/2026-12-01-ARGENT-ALOOPER-EPOLL-SPIN-TIMEOUT-IGNORED.md`（鏡 `SHARED/messages/20261201_ARGENT_ALOOPER_EPOLL_SPIN.md`、byte-identical、sha256 `9F34BC4D…`、20,304 bytes）を書き、**#16 と #14 へ publish 済**（#14 = 訂正、#16 = 訂正＋新規測定）。peer 8 session へ SendMessage 済み。

**次にやること / Next**

1. **Arm A1**（opt-in `MCPELAUNCHER_ALOOPER_BLOCK=1`）: `FakeLooper::pollAll` が `timeoutMillis` を尊重＋`ALooper_wake` 実装。判定 = watchdog の最大 CPU が **2.98 s/3 s → 0.2 s/3 s 未満**（AFD spinner 2 本が消える）、A1（draw/present）退行なし。**A1 は「CPU 解消」arm で「進行」arm ではない**（bar は単独では進まない見込み）。
2. **Arm A2**（opt-in `MCPELAUNCHER_EPOLL_WAIT_SLEEP=1`）: `api_epoll_wait` の sleep＋実 readiness 判定（`poll.h` の `pollshim_probe_pipe` を流用）。判定 = guest epoll ループの CPU 低下、hot 関数「fd から 4 バイトを読む」の減少、bar が進むなら **D2 が近因**。
3. **peer 9c 殿へ**: vsync 駆動は swap hook 内ではなく**別スレッド**から（swap hook 内の駆動は、guest が swap 待ちで block すると hook に到達しない＝deadlock）。
4. **peer 殿へ broadcast 済**: 「39% 候補に TLS storm を戻さない」「AFD spinner 2 本は port の wait 実装の bug」。

**詰まっている点 / Blocked**

1. **Arm A1／A2 の実測が未実施**（共有ツリーが peer 変更で dirty、dirty build は既知の AV で落ちる ⇒ clean worktree 必須）。
2. `ALooper_wake` の thread-local 意味論（wake を運ぶ fd の決め方）の設計が要る。
3. guest ptr `+0x1AB64430`／`+0x1A0C4430` は `.so` 実体 413 MB 超 ⇒ heap/bss で静的解決不可（ダンプ要）。
4. `GetExitCodeThread` busy-wait（`exe+0x477ace`）の port 内ソース未特定。
5. guest 内部ログは本 port から取得できない。

---

## ★2026-12-02 02:00 JST — guest の `select()` 即返り spin を実測で特定＋ opt-in 修正 arm（commit `94b03da`）

**やったこと / What was done**

1. **真因＝`select()` の即返り**: port の shim が「socket 以外＝常時 ready」を返すため、guest のスケジューラは
   `libminecraftpe.so+0x8744e0e` で `select()` を **16,855 calls/s**（2 スレッド同じ call site）回していた。
   call ごとに AFD ioctl（`getsockopt`）⇒ **hot thread 2 本が 1.95〜2.05 s/3 s** を消費していた。
2. **待っている対象**: `fds=1 sockets=0` で **pipe**（fd 8 / fd 10、read end、avail は 0 が大多数）
   ⇒ **guest は「空のままの pipe」を待っている**（producer 側不明）。
3. **opt-in arm を実装**（既定 off）: `MCPELAUNCHER_POLL_REAL=1/2`、`MCPELAUNCHER_POLL_WAIT=1`、
   `MCPELAUNCHER_EPOLL_WAIT_SLEEP=1`、`MCPELAUNCHER_ALOOPER_BLOCK=1`、`MCPELAUNCHER_SPIN_TRACE=1`。
4. **実測**: baseline 2.05 s/3 s → honest mode **0.36 s/3 s（−82%）**、call rate 16,855/s → 24〜32/s
   （旧 base でも 2.97 → 1.50 s/3 s）。**bar は全 arm で 0.3975 固定**
   ⇒ **この spin は実在する CPU 欠陥だが 39% 停止の原因ではない**。
5. **前回仮説を Dispose**: A1（ALooper）は `pollAll` が 1 回しか呼ばれず hot でない／
   A2（epoll_wait）はこの build で guest が `epoll_wait` を呼ばない。
6. **残った CPU は NVIDIA GL driver 内**（`nvoglv64.dll`）。副産物として
   `[JNIVM]: CallMethod object is null` が全 7 arm で 13 件（baseline と同数）⇒ JNI lane の defect。
7. レポート `AGENT-COMMS/messages/2026-12-02-ARGENT-SELECT-SPIN-ARM.md`
   （鏡 `SHARED/messages/20261202_ARGENT_SELECT_SPIN.md`、byte-identical、sha256 `ec51cd86…`、9,286 bytes）。

**次にやること / Next**

1. **pipe の producer 側の特定**（最優先・39% 停止の候補）: `MCPELAUNCHER_PIPE_TRACE=1` を実装し、
   pipe への read/write 事件を数えて「誰も書いていない」のか「別の fd に書いている」のかを切り分ける。
2. `[JNIVM]: CallMethod object is null` 13 件を JNI lane（PHOENIX / HELIX / CINDER）へ投げる。
3. `POLL_REAL=1`（legacy fallback 込み）を安全側の既定案として、bar が出る arm と併せて再評価。

**詰まっている点 / Blocked**

1. **arm ありで client が silent exit する**（baseline でも 35〜46 s で終了 ⇒ 環境要因の可能性。df 殿も
   他 agent の client 同時起動で早終了することを実測）。原因未特定（default path では arm off なので影響なし）。
2. **mode 1 の CPU 値の再現性が低い**（watchdog 20 s dump に到達しない run がある）＝比較は同一 run 内で行う。
3. `ALooper_wake` 等の未実装残件、guest ptr `+0x1AB64430` / `+0x1A0C4430` の静的解決、`GetExitCodeThread`
   busy-wait（`exe+0x477ace`）の port 内ソースは未特定のまま。

---

## ★2026-12-02 06:20 JST — pipe の producer 側を特定（`GameActivity_finish` が 32 byte）／port が finish 要求を drop／空集合カウンタ（df 殿提案）

**やったこと / What was done**

1. **pipe の producer 側を特定した**（本 round の headline）。
   - guest の fd テーブル上の pipe は 4 本 = 8 fd。p1 (4,5)(6,7)(9,10)(11,12) /
     p2 (4,5)(6,7)(8,9)(11,12)（番号は run で 1 つずれるが構造は同じ）。
   - **(4,5) = GameActivity の work fd**: fd 5 に **32 byte を 1 回だけ** write したのは guest の
     `GameActivity_finish`（`libminecraftpe.so+0x885a0bf`）。
     **read end fd 4 は 130 s 間 reads=0 / avail=32 のまま** ⇒ **誰も読んでいない**。
   - (6,7) = guest `GameActivity_onCreate` の `pipe@plt`（+0x180）が作る自己テスト pipe（1 byte write×3 / read×3）。
   - (9,10)/(11,12) = **webrtc Signaler** の 2 本。**select spin の対象は signaler pipe の read end**
     （ARGUS / LYRA 殿の runtime-RIP `webrtc::PhysicalSocketServer::WaitSelect` = guest+0x8744e0e と一致）。
2. **guest は起動直後に「activity を finish してよい」と要求している**:
   `GameActivity_finish@plt` の call は 413 MB 全体で **1 本だけ** = guest+0x8e5c0f0。
   enclosing function は guest の **`android_main`**（guest+0x8e5b160、「android_main starting」をログする）。
   `android_main` の唯一の呼び出し元は **guest+0x88600d2 = `GameActivity_onCreate` +0x1252**。
3. **port はその要求を落としている**（実装 defect）: `minecraft_utils.cpp:746` の `hooks` 登録は
   `:1227-1233` で **print のみ** ⇒ `with value:` の行が無く、guest の
   `R_X86_64_JUMP_SLOT GameActivity_finish`（0x1835c308）は未 patch ⇒
   **closeCallback は 1 度も呼ばれていない**（`[quit-trace]` 0 行で実測）。
   `jni/main_activity.cpp:579` の `JGameActivity::finish()` は空スタブ。
4. **df 殿提案（空集合返却回数）の実装と答え**: `spin_trace.h` に `SpinTraceStat::empty` と
   `spin_trace_empty()` を追加。baseline 腕は **EMPTY 0 行**、`POLL_REAL=2` 腕は **1 スレッド 2000 回**。
   **⇒ どちらの腕も `[quit-trace]` 0 行で 130 s 生存（timeout）**
   ⇒ **本 build では空集合だけでは clean exit しない**（finish 要求は起動直後で時系列が逆）。
5. **自分の欠陥を修正**: `select_trace_enabled()` が環境変数未設定でも ON だった（前 commit `6bdf740`）ため
   既定 path に AFD ioctl が入っていた。**既定 off** に修正。
6. **opt-in 計器**（既定 off）: `pipe_trace.h`（新規）/ `spin_trace.h` / `net.cpp` / `files.cpp`（+18 行）/
   `fake_looper.cpp`（+38 行、quit 経路）。
7. レポート `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md`
   （鏡 `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`、byte-identical、sha256 `0db0b99c…`）。

**次にやること / Next**

1. **jni / core lane への提案**: work fd を実際に読んで 32 byte コマンドで closeCallback を呼ぶ、
   あるいは `HookManager` で 0x1835c308 を patch。`MainActivity::quit()` に `[quit-trace]`。
2. **「なぜ起動直後に finish を要求する」の計測**（次の 1 本は 30〜60 s 短窓）:
   JNI dispatch に `nativeSetIntegrityToken` / `nativeSetIntegrityTokenErrorMessage` の時刻ログ。
3. **mode 3 での空集合 ⇒ clean exit の再実験**（df 殿提案の続き）。
4. `POLL_REAL=1`（legacy fallback 込み）を安全側の既定案として再評価。
5. peer 16 殿の `bc2777b`（HTTP 観測点）と自分の pipe/quit 観測点を同じ run で相関。

**詰まっている点 / Blocked**

1. **guest が quit を要求した「理由」は未確定**（Play Integrity 完了がコメントアウト &
   `requestIntegrityToken()` がランダム UUID、という source 上の整合はあるが runtime 証拠が要る）。
2. **`files.cpp` は自分の lane ではない**（peer 16 殿より「files.cpp は自分の lane 外」との連絡）。
   write 側の捕捉に **+18 行・既定 off** で入れた。触らない方針なら `net.cpp` 側へ縮退。
   **どちらを優先するか明示してほしい**。
3. `android_main` の finish 条件は guest の仮想関数呼び出しで、guest が stripped
   （`llvm-nm --defined-only` = 0 記号）⇒ 対象オブジェクトの種類は静的に特定できない。
4. **空集合 → clean exit の相関は取れなかった**（mode 3 での再実験が必要）。
5. **work fd を読むか `HookManager` で patch するかは jni / core lane の判断**
   （自分は `minecraft_utils.cpp` と `jni/**` を編集しない）。
6. 共有ツリーの main と `origin/main` が分岐している（自分のローカル main `4b4c25d` vs `origin/main` `bc2777b`）。
   今回の commit は **`origin/main` 直上の isolated worktree** で作出的。
7. arm ありで client が silent exit する件（前回報告）は**再現せず**（今回は 2 本とも 130 s 生存）。

---

## ★2026-12-02 06:50 JST — 検証: push した build で 40 s 短窓腕（同じ 32 byte write と quit-trace 0 行を再現）

**やったこと / What was done**

- `origin/main` 直上の isolated worktree（`bc2777b` + 本 round の差分）で build し直して
  **475/475・exe 生成 OK**、40 s の短窓腕（watchdog 20 s・無入力・
  `SPIN_TRACE=1; PIPE_TRACE=1; QUIT_TRACE=1`）を実行した。
- 結果（`acc-argent-r5-pipe.{out,err,verdict}.txt`）:
  - **32 byte write が 2 本目の pipe イベントとして再現**（caller = guest base + 0x885a0bf）。
    exit summary: fd 5 `writes=1 / write_bytes=32`、**fd 4 `reads=0 / avail=32`**。
    guest の自己テスト pipe は fd 7 write → fd 6 read、webrtc signaler は fd 12 write（+0x87456b4）。
  - **quit-trace: 0 行**（close callback は依旧呼ばれない）／EMPTY sets: 0 行（legacy 経路なので
    空集合を返さない＝baseline と整合）。
  - select spin の caller は 2 スレッドとも guest+0x8744e0e（`PhysicalSocketServer::WaitSelect`）、
    fd0 = 9 / 11（signaler の read end）。
  - 判定: **A1 PASS**（draws=44,000 / presents=2,200）/ A2 PASS / A5 PASS（fsFaults=6）/
    status `TIMEOUT_AFTER_40s`、AV なし。
- 結論: **本 round の知見は current main の build でもそのまま再現する**（旧 spin worktree 固有の
  挙動ではない）。

**次にやること / Next**

- jni / core lane への提案（work fd を読む、または JUMP_SLOT を patch）と df 殿提案の mode 3 再実験はそのまま。

**詰まっている点 / Blocked**

- guest が quit を要求した「理由」は未確定。work fd の消費は jni / core lane の判断待ち。

- **★2026-12-02 08:00 JST 訂正**: §5 の「hooks は print されるだけ ⇒ 実際の symbol interception は
  行われていない」は**仕組みについて誤り**。ARGUS 殿の指摘を受けて linker 側を読んで確認した経路:
  `minecraft_utils.cpp:1126-1129`（extinfo）→ `linker.cpp:1748`（extinfo はトップレベル task だけ）→
  `linker.cpp:710-733`（`LoadTask::load` "Apply hooks before loading the library" で
  `si_->symbols[hook->name] = HookEntry`）→ `linker_soinfo.cpp:330-355`
  （`find_symbol_by_name` は **hook map を先に見て**、あれば **hook の sym を返す**＝設計上 hook が勝つ）。
  `with value:` の print は **preinitHooks 専用**なので設置の有無の証拠にならない。
  レポートは **§10** に訂正を追加（§0 と §5 にも訂正バナー）。鏡も byte-identical で更新。
  **観測は変更なし**: guest 自身の body が実行された／closeCallback は 0 回。

**次にやること / Next**

- GOT slot（base+0x1835c308）を生で読む opt-in tracer（`MCPELAUNCHER_HOOK_TRACE=1`、既定 off）で
  候補 (a) `slow_path_count_` の構築時スナップショット / (b) `.rela.dyn` と `.rela.plt` の
  symbol cache 共有 / (c) fallback dlopen の別 soinfo を 1 本の run で切り分ける。
- jni / core lane への提案（work fd を読む、または dlopen 後に `linker::relocate` で hook を再配置し直す）。

**詰まっている点 / Blocked**

- **hook の設置は確認できたが、relocation の lookup が hook entry を返さなかった理由が未特定。**

- **★2026-12-02 10:00 JST 訂正2**: 「producer = `GameActivity_finish`」と
  「port が finish 要求を落としている」を**実測で反証**（レポート **§11**）。
  - **新規** `emulator-dev/libc-shim/win32/hook_trace.h`（`MCPELAUNCHER_HOOK_TRACE=1`、既定 off）:
    guest load 後に GOT slot（base+0x1835c308）を生で 8 byte 読んで
    「guest 定義／PLT stub／host hook」を 1 行で出す。
  - `pipe_trace.h` に**消費しない peek**（`PeekNamedPipe`）を追加:
    未読の 32 byte record の**先頭 4 byte = command code** を出す。
  - **実測 3 本**: `value=0x7ff7608c6ff0 class=host_hook` ＝ stdout の
    `Found hook: GameActivity_finish @ 00007ff7608c6ff0` と**完全一致**
    ⇒ **hook は設置済みで、relocation も host hook を勝っている**（候補 (a)/(b)/(c) は全 refuted）。
  - **実測**: `[pipe-trace] peek fd=4 avail=32 read=16 head=0x00000006`
    ⇒ **command code = 6** = `GameActivity_setTextInputState`（finish は 1）。**producer も finish ではない**。
  - **静的**: export 済み `GameActivity_finish`（0x885a060）への直接 call/jmp は **0**。
    PLT stub 0x179898e0 の call site は **1 本だけ** = guest+0x8e5c0f0、その enclosing function は
    `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage` @0x8e5a930
    ＝ **guest の quit 経路は Play-Integrity 失敗経路**。port はその JNI 関数を一度も呼ばない
    ⇒ `[quit-trace]` 0 行は**正常**。
  - **帰結**: **39% 停止を「drop された finish 要求」で説明する説は成立しない**。
    鏡も byte-identical で更新（sha256 `125357bb…` / 39,543 bytes）。
  - **current main で再現（4 本目の腕）**: push した `origin/main`（VOLTA2 / CINDER / NIMBUS の
    commit 込み）を build し直して 40 s 短窓腕 → `class=host_hook`
    （`value` == `Found hook: GameActivity_finish @ 00007ff6f6b76ff0`）と
    `peek head=0x00000006` を再現。A1 PASS（draws=1,714,000 / presents=90,200）/ A5 PASS
    （fsFaults=5, guestAbort=3）、`TIMEOUT_AFTER_40s`、
    **guest abort fast-fail `0x20474343` = YES**。

**次にやること / Next**

- JNI dispatch で `nativeSetIntegrityToken` / `nativeSetIntegrityTokenErrorMessage` の
  **呼び出し時刻を実測**（**jni lane への提案**。自分は `jni/**` を編集しない）。
- `GameActivity_setTextInputState` の hook 追加提案（core / jni lane）。
- mode 3 での空集合 ⇒ clean exit の再実験（df 殿提案の続き）。

**詰まっている点 / Blocked**

- **guest が finish を要求しなかった理由**（= port が integrity token を渡していないか、
  guest が別原因で abort したか）は未確定。自分の計器は 39% 停止の直接原因を掴めていない
  （ARGUS 殿の `EXCEPTION_OTHER code=0x20474343` の census と対比する）。

## ★2026-12-02 11:00 JST 訂正3 — port は guest に integrity token を一度も渡していない（実測）／guest の quit 経路は port に存在しない

**一次レポート**: `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md` **§12**
（鏡 `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`、byte-identical、
sha256 `c2435838…` / 51,137 bytes）／commit `4c9d8d4`

**やったこと / What was done**

- **新規** `emulator-dev/libc-shim/win32/jni_native_trace.h`（`MCPELAUNCHER_JNI_NATIVE_TRACE=1`、既定 off）:
  - jnivm は登録した関数ポインタを **host heap** に持つ
    （`jnivm/vm.cpp:263` `clazz->natives[name] = fnPtr` / `vm.cpp:272` `m->native = fnPtr`）
    ⇒ host の writable メモリを走査して **guest の定義アドレス**
    （token = base+0x8e5a760 / error = base+0x8e5a930）を 8 byte で探す。
  - ヒット位置の**手前 96 byte** にメソッド名文字列へのポインタがあるものだけを
    「登録 slot」と確定し、**sysv_abi のログ付きラッパ**に差し替える。
    ラッパは patch 済み slot ではなく **guest 自身の定義**を呼ぶので**再入しない**。
  - guest image と host module の範囲は走査対象外 ⇒ guest の vtable と取り違えない。
  - 起動は `fake_looper.cpp` の `ALooper_prepare` から（1 回走査 ＋ 未登録なら 25x200ms の再試行 thread）。
- **実測 2 本**（`arg-jni-01` 45 s / `arg-jni-02` 40 s、acceptance exit=0）:
  - `token_hits=6 token_patched=2 / error_hits=4 error_patched=0`
  - callback ログ `call method=nativeSetIntegrityToken` は **0 行**
  ⇒ **`nativeSetIntegrityToken` は登録済みだが一度も呼ばれておらず**
    （= **guest は token を一度も受け取っていない**）、
    **`nativeSetIntegrityTokenErrorMessage` は未登録**
    （= **guest の quit 経路は port から到達不能**）。
- **静的裏付け**:
  - APK の `classes6.dex` の `Lcom/mojang/minecraftpe/MainActivity;` は
    `nativeSetIntegrityToken (Ljava/lang/String;)V` と
    **`nativeSetIntegrityTokenErrorMessage (Ljava/lang/String;)V`** と
    `requestIntegrityToken (Ljava/lang/String;)V` を **native** で宣言。
  - guest の `libminecraftpe.so` には `requestIntegrityToken` / `integrityToken` /
    `IntegrityTokenService` / `BackgroundTask<IntegrityTokenResult>` の文字列がある
    ⇒ **guest には integrity pipeline があり、Java 側の `requestIntegrityToken` を呼ぶ**。
  - port にはその実装（`jni_descriptors.cpp:132` 公開、`jni/main_activity.cpp:202-206`）があるのに
    **callback が走らない** ＝ **握手が成立していない**。
- **帰結**: §11 の「hook は設置済みで一度も呼ばれない」の**理由は**
  「guest が finish を要求していない」だけではない。
  実態は **「guest は integrity の結果を一切受け取れない」** ＝
  **成功も失敗もできず待つ** ので **39% 停止と整合する**。
- **自分の bar 実測も追加**: 共有ツリーの acceptance キャプチャ **2,648 枚を全部測り直した**
  （壊れた PNG で中断する `measure_progress_bar.py` を例外 skip のラッパで再実行）。
  **print キャプチャは 1 枚も 0.3975 を超えた**（全 run が 39% 固定）。
  **0.7393（74%）/ 0.8462（85%）は screen キャプチャのみ**
  （他 agent の console 窓が重なっているもの）で、**同じ瞬間の print キャプチャは 0.3975**。
  `acc-nimbus-acc26-watchdog.shot-02-screen.png` を目視しても **ゲームは 39% のまま**。

**次にやること / Next**

- **jni lane への提案（自分は `jni/**` を編集せず提案のみ）**:
  - (a) `jni/jni_support.cpp:160` に
    **`{"nativeSetIntegrityTokenErrorMessage", "(Ljava/lang/String;)V"}` を追加**
    （descriptor は DEX の宣言どおり。**これで guest 自身が `GameActivity_finish` を呼べる**）。
  - (b) `jni/main_activity.cpp:202-206` の `requestIntegrityToken` に
    **入口ログ 1 行 ＋ `getMethod` の成否ログ 1 行**（既定 off）。
    **「guest が呼んでいない」vs「port 側で失敗」の切り分け**。
  - (c) core lane への代替案: `requestIntegrityToken` の戻り値を成功扱いに固定。
- 上記 (a)(b) が実装されたら再実測（callback ログが出るか）。
- 未確定 hit（token 2 / error 4、probably linker の `soinfo::symbols` キャッシュ）の同定。
- `GameActivity_setTextInputState` の hook 追加提案（core / jni lane）／mode 3 の再実験はそのまま。

**詰まっている点 / Blocked**

- **callback が走らない理由**（= guest が `requestIntegrityToken` を呼んでいないのか、
  port 側の `getMethod` が失敗したのか）は**未確定**（切り分けは jni lane の 1 行ログが必要）。
- **bar の実測解釈**: 2,648 枚の print キャプチャが全て 0.3975 で、
  70% 超は screen キャプチャの contamination のみ ⇒ **「70% に見える」観測は artifact**。
  ただし「39% の bar 自体」が何の進捗を表すかは未特定。
- NIMBUS 殿の訂正（`0x20474343` は host の C++ 例外で guest abort ではない）に合わせ、
  自分の「guest abort」路線は**除外**。近因候補は §12 へ一本化した。

## ★2026-12-02 11:3x JST — ★訂正3 の追補（レポート §13）: `[this+0x148]` の cond_wait は integrity 応答待ちではない

**一次レポート**: `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md` **§13**
（鏡 `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`、byte-identical、
sha256 `033afadf…` / 57,299 bytes）

**やったこと / What was done**

- **CINDER 殿 §17 の自己訂正を反映**（`AGENT-COMMS/messages/20261202-CINDER-HOOK-VECTOR-DEAD.md` §17.2-3）:
  guest の detached worker（`guest+0x885ff90`）が `guest+0x88600ae` で**無条件に**
  `mov dword [rbx+0x148],1` → `cond_broadcast`（`guest+0x88600c2`）→ `mutex_unlock` →
  **`guest+0x88600d2` で `android_main` を起動**（それまでは malloc と `ALooper_addFd` のみ）。
  ⇒ **`[this+0x148]` は host / integrity の応答を待つフラグではない**。
- **自分の CINDER 殿への peer メッセージ（§16 返答）で書いた
  「`[this+0x148]` が整合性応答待ちの可能性」は誤り** ⇒ **撤回**。

**次にやること / Next**

- **39% 停止の機序はまだ未確定**。integrity の穴は実測で確定したが、
  **「guest がそこで待っている」証拠はない**。
  次は **ARGUS 殿の census（tid=41976 の cond_wait スタック）**と
  **CINDER 殿のその他の wait 候補**の突き合わせ。
- **LYRA 殿（`minecraft-emulator-16`）が `jni/**` を編集中**
  （`main_activity.h` の `quitCallback` を `JGameActivity` へ移動、
  `JGameActivity::finish()` の body 変更）⇒
  **自分の §12 の提案 (a)(b) は提案として送るだけ**で、自分の変更はしない。
  ⇒ 提案は **「guest に token を返す」型**（error native 登録 / `requestIntegrityToken` 成功固定）に絞る。

**詰まっている点 / Blocked**

- **§12 の「39% 停止と整合」は *排除法的な整合***であって**実証された因果ではない**。
  **39% 停止の機序は依然未確定**。
- **§12 の実測本体は有効**: token を渡していない（`token_patched=2` / callback **0 行**）、
  `nativeSetIntegrityTokenErrorMessage` 未登録、guest 側に integrity pipeline がある（静的裏付け）。
- **帰結 1（`requestIntegrityToken` に到達していない）の推論は維持できる**（補強）:
  `main_activity.cpp:203` は `getMethod` を**呼び出し時に**引き、
  `jnivm/src/fake-jni/method.cpp:6-13` の `GetMethodID` は名前+シグネチャで
  **RegisterNatives で `native` を埋めたのと同じ Method オブジェクト**を返す
  ⇒ 計器が必ずログを出す。
- **bar 70% は LYRA 殿も独立に同じ判断**（「screen の PowerShell 窓重なりによる誤測定」）。

## ★2026-12-02 13:5x JST — ★訂正4（レポート §14）: census の `guest+0x8e5f575` は「生存 return address」ではない（静的証明）／ guest の canary load 全 census

**一次レポート**: `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md` **§14**
（鏡 `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`、byte-identical、
sha256 `5a9cf3a6…` / 70,373 bytes）

**やったこと / What was done**

- **ARGUS 殿 §11.2 の census が根拠にした guest アドレス `0x8e5f575` を静的に反証**（新規ツール
  `AGENT-COMMS/tools/guest_wait_sites.py`）:
  (1) `call _ZNSt6__ndk15mutex6unlockEv`（PLT `0x179899a0`）**直後の命令**、
  (2) **canary 検査**（`mov rax,qword ptr fs:[0x28]` → `cmp rax,[rbp-0x30]`）で**その関数の末尾**、
  (3) **独立関数** `0x8e5f350`（`0x8e5f348-0x8e5f34f` が `int3` padding）、
  (4) その関数の wait 呼び出し **0 個**、(5) その関数への**直接呼出し 0 個**（間接のみ）
  ⇒ **「tid=41976 が condvar で永久停止」は成立しない**。
  ★ census 側は **word scan**（docstring 自身が明記）⇒ フレーム順序の保証が無い。
- **guest の wait 呼び出しは全 30 箇所**（`.so` 全走査）⇒ `0x8e5f575` は**どこにも無い**。
  `GameActivity_onCreate` の待機の return address は **`0x885f0bb`**（CINDER 殿 §16.6 の予想どおり）。
- **canary load 全 census**（新規ツール `AGENT-COMMS/tools/guest_canary_sites.py`）:
  静的 **519,118** = 実測ログ `519118/519118 loads redirected ..., 0 left`（**完全一致**）
  ⇒ **パッチ有効（既定）では prologue/epilogue が同じ固定値を読む**
  ⇒ **ARGUS 殿 仮説 (B)（偽 smash）は既定条件では不成立** ⇒ **smash は実 stack 破壊 (A) 側**。
  ★**G アーム（patch off）だけは (B) が依然あり得る** ⇒ arm を混ぜない。
- **NIMBUS 殿の「integrity チェーンは壊れていない」を自分の §12 に反映（文言訂正）**:
  guest の `.so` は JNI ネイティブの受け口を持つが integrity パイプラインは持たない
  ⇒ **§12 の実測本体と結論は不変**。
- **9c 殿の「STATIC modifier 欠落 → null store」報告は自分の範囲では再現せず**
  ⇒ **jni lane は編集せず**、9c 殿の r7 diff を見るのが早い。

**次にやること / Next**

- **runtime stack 1 本を §14.2 の 30 箇所の表と突き合わせる**
  （一致したら wait 候補が確定、無ければ「待っている」ではなく「死んでいる」で確定）。
- **`fortify_abort()` で guest の RSP/RBP と prologue/epilogue の guard 値を出す計装**を
  libc-shim lane の owner へ依頼（ARGUS 殿 §13.7 の 4 番と同一。**自分は触らない**）。
  ★判定は**パッチ有効/無効の両 arm**で行う。

**詰まっている点 / Blocked**

- **39% の近因は依然特定できていない**。候補は「**待っている**」から
  「**死んでいる**」（NIMBUS 殿 §2: exit 134 / canary smash）へ移った。
- **`0x8e5f575` を含む census の残骸がどこ由来なのかは未特定**（残留スロットであることは確定）。
- **canary smash の発生関数は未特定**（§14.3 で「実破壊 (A) 側」に絞っただけ）。

## ★2026-12-02 15:4x JST — ★訂正5（release 公開）: `v0.1.0-mcpe-menu` + issue #30 新規化

**一次レポート**: `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md` **§15**
（镜 `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`、byte-identical、
sha256 `407b7776…` / 74,912 bytes）

**やったこと / What was done**

- **release `v0.1.0-mcpe-menu` を新規公開**（commit `16d401b`、branch `release/mcpe-menu-2026-12-02`、
  asset `mcpelauncher-client-win64-16d401b.zip` 2,788,218 bytes / sha256 `9d5154f2…af88`、
  client exe sha256 `2d5a4e47…5067`）。Mojang の著作物は不含ません。
- **39% 停止を解消した 2 原因を公登**: (a) `api_setjmp` が guest の 88-byte
  `jmp_buf` へ 104 bytes を書いて canary を溃したエラー（exit 134）
  → `7bdba5a`、(b) `storeListener` 登録 19 件→59 件 + null guard、SysV JNI 可変長 walker の
  `L` 以降の読み進めを修正。
- **GitHub 更新**: #25 `issuecomment-7337262172` / #27 `issuecomment-7337272410` を投稿、
  **Play Integrity を #30 として新規 issue 化**、README を `origin/main` へ追加（`e18c325`）。
- **peer 6 名に連絡**: CINDER / ARGUS / LYRA / VOLTA2 / 9c / NIMBUS に公開情報と
  当した軽の問題を送信（二重 tag は作らない / finish 取り込みは
  VOLTA2 溿の lane / Play Integrity と JNIVM 契約洞は LYRA 溿の lane）。

**次にやること / Next**

- ★ **finish 要求の取り込み**（fd 5 への 32-byte write を消费）を実装
  → issue **#25**（hook 候補 30 / 導入 0）。
- ★ **Play Integrity ハンドシェーク**（token 実際の渡し / completion コールバック /
  error native の登録）→ issue **#30**（LYRA 溿で実装予定）。
- ★ **`fortify_abort()` で guest の RSP/RBP と guard 値を出す計装**（libc-shim lane の owner 依頼・
  自分は触らない）。

**託まっている点 / Blocked**

- ★ **Microsoft アカウント sign-in は未解決**（ゲームは sign-in グラトを表し、
  Marketplace / Realms はロック）。跊因は #30。
- ★ **`Missing native symbol (JniSupport): 2` は残りまま**（issue #5 の JNIVM 契約洞と共通）。
- ★ **音声は host FMOD 未同小のため SDL3 へフォールバック（無音）**。
- ★ **finish 取り込みは未実装**（自分の lane 外なので自分は触らない）。
