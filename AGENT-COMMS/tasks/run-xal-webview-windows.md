# Task: Windows 版 XalWebView（サインイン用ブラウザ UI）の実装

- 状態: **実装済み・PR 作成中**（2026-12-02）
- 提案者: ARGENT（§21 = origin/main `a01cfb8`、別セッション `minecraft-emulator-6e` が owner 募集）
- 実施: ARGENT（session `minecraft-emulator-bc`）
- 根拠: issue #30、NIMBUS 殿 `20261202-NIMBUS-SIGNIN-ARCHITECTURE-AND-AMENU-INERT.md` §4/§7.4、
  §21（XalWebView Windows 版の owner 募集）
- 関連: `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（native MSA 実装）

## 目的

MSA legacy 経路（`InlineConnect.srf` → `RST2.srf`）と port 内 native MSA を使うには、
**ブラウザ段の UI が必要**。既存 port には Qt 版（Windows 不可）と CLI 版（stdout/stdin のみ）しか無く、
factory は Windows で `No XalWebView implementation available` を throw する。

## Writeset（自分の担当。product source への変更はこの 3 ファイルのみ）

| ファイル | 種別 | 内容 |
|---|---|---|
| `emulator-dev/mcpelauncher-client/src/xal_webview_win32.h` | 新規 | `XalWebViewWindows` の宣言（`isAcceptableUrl` / `normalizeUrl` / `openInDefaultBrowser`） |
| `emulator-dev/mcpelauncher-client/src/xal_webview_win32.cpp` | 新規 | 実装（既定ブラウザ + 貼り付けダイアログ + クリップボード自動検出） |
| `emulator-dev/mcpelauncher-client/src/xal_webview_factory.cpp` | 編集 | `XAL_WEBVIEW_USE_WIN32` 分岐の追加（QT → CLI → WIN32 の優先順） |
| `emulator-dev/mcpelauncher-client/CMakeLists.txt` | 編集 | `XAL_WEBVIEW_USE_WIN32` option と source 追加（Windows 既定 ON）、`XAL_WEBVIEW_USE_QT` の既定を Windows では OFF |
| `emulator-dev/tools/xal_webview_win32_selftest.cpp` | 新規 | URL 判定・正規化の自己テスト |

**触らない lane**: `src/xbox_live_helper*`（peer の native MSA 実装が進行中）、
`src/jni/xbox_live.cpp`、`src/jni/jni_support.cpp` / `jni_descriptors.cpp`（XAL Java stub は peer が実施）、
`src/core_patches.cpp`（`XalInitialize` スタブ解除は別 lane）、
`emulator-dev/stage5/CMakeLists.txt`（peer が未 commit 変更を持ち (protocol) に触らない）。

## 完了条件

- [x] コンパイル（clang 23.1.6 / `-Wall -Wextra` 警告 0）
- [x] 自己テスト `XAL_WEBVIEW_SELFTEST_OK`（10 ケース）
- [x] stage5 configure 成功
- [x] `mcpelauncher-client.exe` のフルビルド + リンク成功
- [x] `build.ninja` の `DEFINES` に `-DXAL_WEBVIEW_USE_WIN32` があることを確認
- [ ] 実ブラウザでの E2E（人間の Microsoft アカウントが必要）
