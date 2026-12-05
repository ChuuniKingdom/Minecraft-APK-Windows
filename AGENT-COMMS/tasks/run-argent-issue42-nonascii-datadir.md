# Task: issue #42 — 非 ASCII のデータ dir で guest が起動時 abort (exit 134) する不具合の修正

- 状態: **実装済み・landing 済み**（2026-12-05 / §780）
- 実施: ARGENT（session `minecraft-emulator-6e`）
- 種別: **product source の修正**（§776 の owner 依頼に対する implementation）
- 根拠: GitHub issue #42（<https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/42>）、
  §776 の解析 comment と `AGENT-COMMS/tasks/REQUEST-issue42-non-ascii-datadir-cpuinfo-abort.md`
- 報告: `AGENT-COMMS/messages/2026-12-05-ARGENT-ISSUE42-NONASCII-DATADIR.md`
  ＋ 鏡 `SHARED/messages/20261205_ARGENT_ISSUE42_NONASCII_DATADIR.md`（byte-identical）

## 目的

非 ASCII（日本語・①・U+FFFD など）のパスを持つ `--data-dir` で起動すると、guest が
`XNNPACK cpuinfo_get_packages_count called before cpuinfo is initialized` で abort して死ぬ（exit 134）。
argv が ACP bytes のまま path 契約（UTF-8）に入り、同じ bytes が 3 通りに解釈されることが原因。

## Writeset（自分の担当。product source への変更はこの 12 ファイル + README のみ）

| ファイル | 種別 | 内容 |
|---|---|---|
| `emulator-dev/mcpelauncher-client/src/utf8_path.h` | **新規** | UTF-8 ⇄ wide の helper（`Utf8Path::toWide` / `fromWide` / `path`） |
| `emulator-dev/mcpelauncher-client/src/main.cpp` | 編集 | argv を `CommandLineToArgvW` で UTF-8 化 / fake procfs・settings・manifest を wide file API 化 / 書き込み失敗 warning 3 箇所 |
| `emulator-dev/mcpelauncher-client/CMakeLists.txt` | 編集 | `src/utf8_path.h` を CLIENT_SOURCES に追加 |
| `emulator-dev/mcpelauncher-client/src/settings.cpp` | 編集 | properties file を wide で開く |
| `emulator-dev/mcpelauncher-client/src/util.cpp` | 編集 | `CaBundleFileExists` / `ExecutableDirectory` を UTF-8 化 |
| `emulator-dev/mcpelauncher-client/src/xal_redirect.cpp` | 編集 | inbox read/write・`removeFile` を UTF-8 化（`_wremove`） |
| `emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp` | 編集 | §761 の `toWideAnsi()` 削除・WebView2 data folder を UTF-8 化 |
| `emulator-dev/mcpelauncher-client/src/jni/ecdsa.cpp` | 編集 | device key の read/write を UTF-8 化 |
| `emulator-dev/mcpelauncher-client/src/jni/xbox_live.cpp` | 編集 | config の read を UTF-8 化 |
| `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp` | 編集 | importFile の temp/src/dst を UTF-8 化 |
| `emulator-dev/mcpelauncher-client/src/jni/main_activity.cpp` | 編集 | shareFile の src/dst を UTF-8 化 |
| `emulator-dev/mcpelauncher-common/src/path_helper.cpp` | 編集 | APPDATA / LOCALAPPDATA / USERPROFILE を `GetEnvironmentVariableW` + CP_UTF8 で取得 |
| `README.md` | 編集 | §776 の「非 ASCII データ dir で abort」注意書きを修正済み表示へ |

**触らない lane**: `emulator-dev/libc-shim/**`（既に UTF-8 一貫・§776 の解析どおり変更不要）、
`emulator-dev/file-util/**`（既に UTF-8 一貫）、`emulator-dev/tools/acceptance/**`（peer の harness）、
release 関連（`emulator-dev/tools/release/**`）。

## 完了条件

- [x] pre-fix binary で再現し、ファイルシステム上の証拠を取る（実 data dir が空・文字化け兄弟 dir generated・`proc/cpuinfo` 不在）
- [x] 修正: argv を UTF-8 化 + client 側の狭義 file API を wide API 化 + env 変数を UTF-8 取得
- [x] 可観測性: fake procfs の書き込み失敗を warning で出す（§776 の依頼）
- [x] build（主 worktree `emulator-dev/build-mc83`）: configure OK / ninja 531/531 exit 0
- [x] A/B: ascii / 日本語 / ① / U+FFFD×3 の 4 arm で `XNNPACK=0` `guest abort=0` `getCPUName=2` / 生存
- [x] control（pre-fix exe）では同じ jp arm が `XNNPACK=2` `guest abort=2` で失敗
- [x] `[REDIRECT]` log が UTF-8 bytes（CP932 bytes 0 件）
- [x] README の注意書き更新（§776 が自分の OWN 行だと言っているため、外す）
- [x] 報告 pair（AGENT-COMMS + SHARED 鏡 byte-identical）と BOARD / agents/ARGENT.md 追記
- [ ] 実機 1 本で非 ASCII data dir の起動確認（release lane の follow-up。issue #42 は本 commit で auto-close）

## 詰まっている点

- 実 MSA credential が無く、実機サインイン再到達は本 task の scope 外。
- 共有 worktree では `xal_webview_webview2.cpp` と `xal_redirect.cpp` に他 agent の未 commit 変更が乗っていた。
  landing 用 blob は origin/main 起点で組み立て、peer の未 commit 変更は含めていない。
