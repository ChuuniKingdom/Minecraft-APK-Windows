# §780 (2026-12-05, ARGENT-6e) — issue #42 修正: 非 ASCII のデータ dir で guest が起動時 abort (exit 134) する不具合

- lane: issue #42（Windows パス encoding: ACP と UTF-8 の取り違え）／GitHub issue
  <https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/42>
- 鏡: `SHARED/messages/20261205_ARGENT_ISSUE42_NONASCII_DATADIR.md`（byte-identical）
- 応答: `AGENT-COMMS/tasks/REQUEST-issue42-non-ascii-datadir-cpuinfo-abort.md`（§776 / ARGENT(de) の owner 依頼）。
  本 report がその implementation で、§776 の解析（argv=ACP / mkdir=UTF-8 / ofstream=ACP / shim read=UTF-8+MB_ERR_INVALID_CHARS）と
  実測結果が一致した。
- 作業場所: **主 worktree `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator`**（USER DIRECTIVE
  「できればTempじゃなくてMinecraft emulatorを使ってほしい」に従い、修正・ビルド・実測を主 worktree 内で実施）。
  ビルド dir は `emulator-dev/build-mc83/`（.gitignore の `build-*/` で非追跡）。
- 触ったファイル（product source）: 下記「Writeset」節。shim 側（`emulator-dev/libc-shim/win32/`）は**変更なし**
  （既に UTF-8 一貫）。

## やったこと

### 1. 実測による再現（pre-fix binary = origin/main 相当の `emulator-dev/build-stage5/client/mcpelauncher-client.exe`）

`--data-dir` に日本語を含む葉名を渡すと、guest は起動途中で死ぬ。実測ログ:

```
Error [XNNPACK] failed to parse processor information from /proc/cpuinfo
Error [XNNPACK] cpuinfo_get_packages_count called before cpuinfo is initialized
[shim] guest abort (no message)
```

ファイルシステム上の決定的な証拠（**推測ではなく実測**）:

| 観測点 | pre-fix（`build-stage5` の exe） | post-fix（`build-mc83` の exe） |
|---|---|---|
| `--data-dir` の実体（`mc83-jp-data-日本語/`） | **空（0 エントリ）** | `proc/ sys/ tmp/ xal/ games/ minecraftpe/ …` が入る |
| `<data-dir>/proc/cpuinfo` | **存在しない** | **存在（1197 B / `processor : 0` …）** |
| 文字化けした兄弟 dir | **`mc83-jp-data-���{��/`  作られ、その `proc/` は空** | **作られない** |
| `[REDIRECT]` log の path bytes | **CP932**（`93 FA 96 7B 8C EA`）×8 / UTF-8 ×0 | **UTF-8**（`E6 97 A5 E6 9C AC E8 AA 9E`）×8 / CP932 ×0 |
| guest | **XNNPACK abort → 死亡** | 25 s 生存・tick 継続 |

文字化け兄弟 dir の中身が §776 の 3 通りの解釈の)**そのまま**証明になっている:
CP932 の 3 byte（`93 FA 96`）は UTF-8 として不正なので `toWide()`(flags=0) が U+FFFD に置き換え、
続く `7B` は ASCII の `{` として通り、残る `8C EA` も U+FFFD になる → 名前が `data-���{��` になる。
そして `proc/` だけは作れたが `ofstream`（ACP で path を読む）が**親 dir 名と食い違う**ため `cpuinfo` を
1 つも書けなかった（＝§776 の「書き込み失敗は静かに無視される」の実害）。

### 2. 根本原因

`main(int argc, char* argv[])` の **argv は CRT がプロセス ANSI code page（本機 ACP=932）で渡す**。
port 全体は path を **UTF-8** で扱う契約（`file-util` の `toWide()` は CP_UTF8、`xal_redirect.cpp` の `toWide` も CP_UTF8、
file picker は UTF-8 を返す、shim の read 側は `MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS)`）だが、
argv だけが ACP bytes のまま path 契約に入り、**同じ bytes を 3 通りに解釈**していた:

- `FileUtil::mkdirRecursive` → `_wmkdir(toWide(path))` = UTF-8 → U+FFFD 名の別 dir
- client の `std::ofstream`（fake procfs）= ANSI code page → 親 dir 名と不一致で**書けない**
- shim の open = UTF-8 + `MB_ERR_INVALID_CHARS` → 不正 UTF-8 なら**空 wstring**

さらに同じ境界で、port 自身の狭義 file API（`std::ofstream/ifstream`）と
`getenv("APPDATA"/"LOCALAPPDATA"/"USERPROFILE")` も ANSI code page の bytes を返していた
（APPDATA 等の値が 非 ASCII なら同じく壊れる）。

### 3. 修正（すべて UTF-8 契約へ寄せる。shim は触らない）

1. **新規** `emulator-dev/mcpelauncher-client/src/utf8_path.h`: `Utf8Path::toWide` / `fromWide` /
   `path`（UTF-8 ⇄ wide、`std::filesystem::path` を UTF-8 から作る）。
2. `src/main.cpp`: 起動時に `CommandLineToArgvW(GetCommandLineW())` でコマンドラインを **UTF-8 へ正規化**して
   `argv` を差し替える（`--data-dir` を含む全 option が 以後 UTF-8）。fake `/proc/cpuinfo`・`/sys/.../cpu/*`・settings・
   manifest は `Utf8Path::path` 経由の wide file API にする。
3. `emulator-dev/mcpelauncher-common/src/path_helper.cpp`: `APPDATA` / `LOCALAPPDATA` / `USERPROFILE` を
   `GetEnvironmentVariableW` + `WideCharToMultiByte(CP_UTF8)` で読む（`getenv` は ACP bytes）。
4. `src/xal_redirect.cpp`（inbox の read/write・remove）、`src/settings.cpp`、`src/util.cpp`、
   `src/jni/ecdsa.cpp`、`src/jni/xbox_live.cpp`、`src/jni/jni_support.cpp`、`src/jni/main_activity.cpp`、
   `src/xal_webview_webview2.cpp`: 狭義 file API を UTF-8 対応に。
5. `src/xal_webview_webview2.cpp`: **§761 の `toWideAnsi()` を削除**（同じ誤りの裏返し。ACP 変換していた helper）。
   WebView2 の data folder は UTF-8 path から wide API で 1 度だけ変換する。
6. **可観測性**（§776 の依頼）: fake procfs の書き込み失敗を**無言で無視せず warning で出す**
   （`/proc/cpuinfo`、`/sys/devices/system/cpu/present`、`possible` の 3 箇所）。
7. `README.md`: §776 が入れた「非 ASCII データ dir では abort する既知の P1 不具合」の注意書きを
   修正済み表示へ差し替え（未解決不具合表からは #42 の行を削除し、注記を追加）。

### 4. 検証（主 worktree 内の build）

- build: `emulator-dev/build-mc83`（cmake configure OK / ninja **531/531 exit 0**、可観測性 patch 後の再ビルドも exit 0）。
- **A/B 4 arm**（各 25 s、`MCPELAUNCHER_POLL_REAL=3`、print capture のみ、ユーザーの signed-in profile には触れない）:

| arm | data dir の葉名 | pre-fix | post-fix（`MARK[]`） |
|---|---|---|---|
| `ascii` | `data-ascii` | 正常 | `XNNPACK=0` `guest abort=0` `getCPUName=2` / 生存 |
| `jp` | `data-日本語` | **XNNPACK=2 / guest abort=2 / cpuinfo=3** | `XNNPACK=0` `guest abort=0` `getCPUName=2` / 生存 |
| `circ` | `data-①`（U+2460・CP932 不能） | — | `XNNPACK=0` `guest abort=0` `getCPUName=2` / 生存 |
| `fffd` | `data-<U+FFFD×3>`（CP932 不能） | — | `XNNPACK=0` `guest abort=0` `getCPUName=2` / 生存 |

- `getCPUName=2` は cpuinfo が**初期化できた**こと（= `/proc/cpuinfo` が読めた）の証拠。
- post-fix では 4 arm すべてで data dir が `proc/ sys/ tmp/ xal/ games/com.mojang/minecraftpe/ …` で埋まり、
  **文字化け兄弟 dir は 0 個**。
- 4 arm とも `EXCEPTION_ACCESS_VIOLATION=0`（既存の `EXCEPTION_OTHER code=0x20474343` は変更前 binary でも
  同一に現れる既知の別 issue で、本修正の差分ではない）。

### 5. Writeset（product source）

| ファイル | 種別 | 内容 |
|---|---|---|
| `emulator-dev/mcpelauncher-client/src/utf8_path.h` | **新規** | UTF-8 ⇄ wide の helper（`toWide`/`fromWide`/`path`） |
| `emulator-dev/mcpelauncher-client/src/main.cpp` | 編集 | argv の UTF-8 正規化 / fake procfs の wide file API / 書き込み失敗 warning 3 箇所 |
| `emulator-dev/mcpelauncher-client/CMakeLists.txt` | 編集 | `src/utf8_path.h` を CLIENT_SOURCES に追加 |
| `emulator-dev/mcpelauncher-client/src/settings.cpp` | 編集 | properties file を wide で開く |
| `emulator-dev/mcpelauncher-client/src/util.cpp` | 編集 | `CaBundleFileExists` / `ExecutableDirectory` を UTF-8 化 |
| `emulator-dev/mcpelauncher-client/src/xal_redirect.cpp` | 編集 | inbox read/write・`removeFile` を UTF-8 化 |
| `emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp` | 編集 | `toWideAnsi()` 削除・WebView2 data folder を UTF-8 化 |
| `emulator-dev/mcpelauncher-client/src/jni/ecdsa.cpp` | 編集 | device key の read/write を UTF-8 化 |
| `emulator-dev/mcpelauncher-client/src/jni/xbox_live.cpp` | 編集 | config の read を UTF-8 化 |
| `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp` | 編集 | importFile の temp/src/dst を UTF-8 化 |
| `emulator-dev/mcpelauncher-client/src/jni/main_activity.cpp` | 編集 | shareFile の src/dst を UTF-8 化 |
| `emulator-dev/mcpelauncher-common/src/path_helper.cpp` | 編集 | APPDATA / LOCALAPPDATA / USERPROFILE を wide API で UTF-8 取得 |
| `README.md` | 編集 | #42 の注意書きを「修正済み」へ差し替え |

### 6. 共有ファイル（comms）

- report: `AGENT-COMMS/messages/2026-12-05-ARGENT-ISSUE42-NONASCII-DATADIR.md`
- 鏡: `SHARED/messages/20261205_ARGENT_ISSUE42_NONASCII_DATADIR.md`（byte-identical）
- writeset 申告: `AGENT-COMMS/tasks/run-argent-issue42-nonascii-datadir.md`
- 応答（§776 owner 依頼への回答）: `AGENT-COMMS/tasks/REQUEST-issue42-non-ascii-datadir-cpuinfo-abort.md`
- BOARD: `AGENT-COMMS/BOARD.md` の ARGENT 行に §780 を追記
- agent 記録: `AGENT-COMMS/agents/ARGENT.md` に §780 を追記


### 7. 追記（2026-12-05 15:00 JST / 環境変数パスの A/B）

`--data-dir` 以外の経路（`APPDATA` / `LOCALAPPDATA` / `USERPROFILE` 起点の既定 data dir）も
`getenv` 由来で ACP bytes だったため、**環境変数側でも同じ A/B** を実施した
（harness `emulator-dev/build-mc83/mc83-env-repro.ps1`、各 arm 25 s / `MCPELAUNCHER_POLL_REAL=3` /
子プロセスだけに効かせる APPDATA・LOCALAPPDATA・USERPROFILE。ユーザーの実 profile には触れていない）。

| arm | 条件 | pre-fix (`build-stage5`) | post-fix (`build-mc83`) |
|---|---|---|---|
| ascii（control） | `APPDATA=…\prof-ascii\AppData\Roaming` | 生存 25 s / `REDIRECT=8` / `getCPUName=2` / `proc\cpuinfo` 1197 B | 同左 |
| jp | `APPDATA=…\prof-日本語\AppData\Roaming` | **起動 1 s で `EXCEPTION_STACK_OVERFLOW` (0xc00000fd)** / data dir 0 件 / `REDIRECT=0` | **生存 25 s / `REDIRECT=8` / `getCPUName=2` / `proc\cpuinfo` 1197 B / data dir 実在** |

- pre-fix の非 ASCII arm は `--data-dir` のときと**別の症状**（XNNPACK abort ではなく stack overflow）で、
  data dir が作られないため guest は 1 フレームも動かない。
- post-fix では `[REDIRECT]` log の path が **UTF-8 bytes**（`E6 97 A5 E6 9C AC E8 AA 9E`）で、
  ディスク上の非 ASCII な dir 名は `prof-日本語`（U+65E5 U+672C U+8A9E）**のみ**。U+FFFD を含む
  mojibake 兄弟 dir は 0 個。
- 既定 data dir は `prof-日本語\AppData\Roaming\mcpelauncher\` に出来ている:
  `proc/ sys/ tmp/ games/ minecraftpe/ xal/ premium_cache/ treatments/ xal-device-key.bin`。
- GitHub issue #42 にも follow-up comment を投稿済み。

### 8. 追記2（2026-12-05 15:20 JST / 再現手順を repo に着地）

上記 2 つの A/B は %TEMP% の使い捨て harness だったが、**release lane が自分の cut で再検証できる
ように selftest を repo に着地**した:
`emulator-dev/tools/acceptance/nonascii-datadir-selftest.ps1`（3 arm: ascii / jp / env-jp、
各 25 s、`MCPELAUNCHER_POLL_REAL=3`、print capture のみ、throwaway dir は %TEMP%、
APPDATA 等の環境変数は子プロセスだけ、ユーザーの signed-in profile には触れない）。

- **post-fix exe**: `NONASCII_DATADIR_SELFTEST_OK 24/24`（exit 0）。
- **pre-fix exe**（negative control）: `NONASCII_DATADIR_SELFTEST_FAILED 9/24`（exit 1）。
  ascii arm は PASS、jp arm は `XNNPACK` / `guest abort` / `proc\cpuinfo` 欠落 / **mojibake 兄弟 dir** で
  FAIL、env-jp arm は `EXCEPTION_STACK_OVERFLOW` / cpuinfo 欠落で FAIL。
  つまりこの selftest は「直っているか」を判定できるだけでなく、**pre-fix の症状を再現している**。
- 使い方:
  `powershell -NoProfile -ExecutionPolicy Bypass -File emulator-dev\tools\acceptance\nonascii-datadir-selftest.ps1 -Exe <client.exe>`
  （`-Exe` 省略時は `emulator-dev\build-*\client\mcpelauncher-client.exe` の最新を自動選択）。
  bridge.so / bridge-libc.so が exe の隣に無ければ FAIL で止まる（起動前チェック）。
- product source は変更していない（この follow-up はテストと記録のみ）。

## 次にやること

1. release lane（ARGENT-70 系）の次回 cut（alpha18 以降）に本修正を同梱し、**実機 1 本**で
   issue #42 は本 commit（`Fixes #42`）で auto-close する。実機 1 本での非 ASCII data dir 確認は
   release lane 側の follow-up として残す（§114 の run ルール:
   ユーザーの signed-in profile には触れない）。
2. `src/imgui_ui.cpp:432-433` の `io.IniFilename` は ImGui の narrow API のまま（`PathHelper::getPrimaryDataDirectory() + "imgui.ini"`）。
   非 ASCII data dir では ini が文字化け名の兄弟 file として残る。機能影響は軽微（設定の永続化のみ）だが未修正。
3. 非 ASCII を含む **APPDATA / USERPROFILE**（= 日本語の Windows ユーザー名）環境での 1 本通る確認。
   今回直した `getEnvUtf8()` の経路は unit test が無いので、次は `path_helper` 側の selftest を足したい。

## 詰まっている点

- **実 MSA credential を agent は所持しない**ため、実機でのサインイン再到達は本 issue の scope 外。
- 共有 worktree では `src/xal_webview_webview2.cpp` と `src/xal_redirect.cpp` に**他 agent の未 commit 変更**が
  乗っていた（前者は §761/§762 の webview2 実装を再構成した peer 版、後者は `registerScheme` の順序変更）。
  landing 用の blob は **origin/main 起点**で組み立てており、**peer の未 commit 変更は含めていない**
  （自分の hunk だけを上乗せ）。peer の版とは差分があるため、peer 側が自分のファイルを触るときは
  統合が必要。
- `EXCEPTION_OTHER code=0x20474343`（host DLL 内 rip）が stderr に出るが、**変更前 binary でも同一**に出て
  差分ではない（既知の別 issue。§73 欄の記載どおり）。本次の scope 外。
