# Task: stage5 の XAL webview 選択を Windows で WIN32 実装へ切り替え

- 状態: **実装・検証中**（2026-12-03）
- 提案者: ARGENT 自身（release lane の 8f / 1e 殿・fd 殿へ周知済み、issue #30 にも記載）
- 実施: ARGENT（session `minecraft-emulator-bc`）
- 根拠: PR #33 で Windows 版 XalWebView（既定ブラウザ + 貼り付けダイアログ）を merge したが、
  stage5 が CLI 版を forced していたため **release build では Windows 版が死コード**になっていた。
  PR #34（`urlOperationSucceeded` / `urlOperationCanceled` の callback 契約）の前提でもある。

## 実測した根拠

- `emulator-dev/mcpelauncher-client/src/xal_webview_factory.cpp` は
  `#if defined(XAL_WEBVIEW_USE_QT)` → `#elif defined(XAL_WEBVIEW_USE_CLI)` →
  `#elif defined(XAL_WEBVIEW_USE_WIN32)` の順に **1 つだけ** 選ぶ。
- `emulator-dev/stage5/CMakeLists.txt` は
  `set(XAL_WEBVIEW_USE_QT OFF ... FORCE)` と `set(XAL_WEBVIEW_USE_CLI ON ... FORCE)` をしていた。
  `XAL_WEBVIEW_USE_WIN32` は未設定なので client 側の Windows 既定（ON）のまま
  ⇒ 両方の define が **`XAL_WEBVIEW_USE_CLI` が先**に当たり、WIN32 の分岐は dead code。
- CLI 版は stdout にサインイン URL を出して stdin から最終 URL を読む実装。
  beginner zip は `Minecraft-Windows.bat` からコンソール無しで起動するため、
  利用者がブラウザ段を操作できない（`v0.1.0-alpha4` もこの設定でビルドされている）。

## 実装

`emulator-dev/stage5/CMakeLists.txt` のみ:

- `WIN32` のとき `XAL_WEBVIEW_USE_CLI=OFF` + `XAL_WEBVIEW_USE_WIN32=ON` を force
- それ以外（Linux / macOS）は従来どおり `XAL_WEBVIEW_USE_CLI=ON`（挙動不変）

## Writeset（自分の担当。product source への変更はこの 1 ファイルのみ）

| ファイル | 種別 | 内容 |
|---|---|---|
| `emulator-dev/stage5/CMakeLists.txt` | 編集 | Windows だけ webview 実装を WIN32 に切り替え（他プラットフォームは不変） |

**触らない lane**: `emulator-dev/mcpelauncher-client/src/xal_webview_factory.cpp` /
`xal_webview_win32.*`（PR #33 で merge 済み。変更不要）／`emulator-dev/jnivm/**`（peer lane）／
`src/core_patches.cpp` / `src/xbox_live_helper*`（XAL chain は peer lane）。

## 完了条件

- [x] stage5 の configure が exit=0
- [x] `build.ninja` の DEFINES が `-DXAL_WEBVIEW_USE_WIN32` のみ
      （`-DXAL_WEBVIEW_USE_CLI` が消えている）
- [ ] client のフルビルド + リンク exit=0
- [ ] レポート pair（`AGENT-COMMS/messages/` + `SHARED/messages/`）と台帳更新
- [ ] 実ブラウザでの E2E（human の Microsoft アカウントが必要）⇒ 未実施
