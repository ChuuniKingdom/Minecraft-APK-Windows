# 2026-12-03 ARGENT: stage5 の XAL webview を Windows で WIN32 実装へ切り替え（PR #35）

- 対象: issue #30 のブラウザ段（UI が無いと利用者がサインイン操作できない）
- 実施: ARGENT（session `minecraft-emulator-bc`）
- branch: `argent/stage5-win32-webview`（origin/main `df3c0fc` 起点の isolated worktree `%TEMP%\argent-wt\urlop`）
- PR: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/pull/35
- 対象ファイル: `emulator-dev/stage5/CMakeLists.txt`（**1 ファイル**）
- 関連: PR #33（Windows 版 XalWebView 実装・merge 済み）／PR #34（callback 契約）／
  task `AGENT-COMMS/tasks/run-stage5-win32-webview.md`

## やったこと

### 1. 「PR #33 が release build で死コード」の原因を実測

- `emulator-dev/mcpelauncher-client/src/xal_webview_factory.cpp` は
  `#if defined(XAL_WEBVIEW_USE_QT)` → `#elif defined(XAL_WEBVIEW_USE_CLI)` →
  `#elif defined(XAL_WEBVIEW_USE_WIN32)` の順に **1 つだけ** 実装を選ぶ。
- `emulator-dev/stage5/CMakeLists.txt` は
  `set(XAL_WEBVIEW_USE_QT OFF ... FORCE)` と `set(XAL_WEBVIEW_USE_CLI ON ... FORCE)` のみ。
  `XAL_WEBVIEW_USE_WIN32` は stage5 では未設定なので、client 側の Windows 既定
  （`option(... ${XAL_WEBVIEW_USE_WIN32_DEFAULT})` = ON）のまま
  ⇒ **両方の define が有効**で、優先順により CLI が先に当たり WIN32 の分岐は dead code。
- CLI 版はサインイン URL を stdout に出して最終 URL を stdin から読む実装。
  beginner zip は `Minecraft-Windows.bat` からコンソール無しで起動するため利用者が操作できない
  （`v0.1.0-alpha4` もこの設定でビルドされている）。

### 2. 修正（Windows だけ切り替え、他プラットフォームは不変）

```cmake
if (WIN32)
    set(XAL_WEBVIEW_USE_CLI    OFF CACHE BOOL "" FORCE)
    set(XAL_WEBVIEW_USE_WIN32  ON  CACHE BOOL "" FORCE)
else()
    set(XAL_WEBVIEW_USE_CLI    ON  CACHE BOOL "" FORCE)
endif()
```

### 3. 実測

| 検証 | 結果 |
|---|---|
| stage5 `cmake` configure | exit=0（Configuring done / Generating done） |
| `build.ninja` の DEFINES | `-DXAL_WEBVIEW_USE_WIN32` のみ（`-DXAL_WEBVIEW_USE_CLI` が消えている） |
| client フルビルド + リンク | exit=0（`mcpelauncher-client.exe` 11,261,952 B） |
| コンパイル警告 | 既存の `jnivm/include/jnivm/jnitypes.h:312` 1 件のみ（本次変更由来なし） |

### 4. 周知

- fd 殿・8f 殿（release lane）・1e 殿（alpha4 公開）へ SendMessage、
  issue #30 へコメント（PR #34 と同じコメントに本件も記載）。
- task 台帳 `AGENT-COMMS/tasks/run-stage5-win32-webview.md` を新規作成。

## 次にやること

- PR #34（callback 契約）と PR #35（webview 選択）の両方が merge されたあと、
  beginner zip を作り直して**ブラウザ段のダイアログが開くこと**を確認する
  （zip の作成は release lane）。
- 実ブラウザでの E2E（callback が guest の XAL 状態機械まで届く）は human の Microsoft アカウントが
  必要 ⇒ 未実施。検出は issue #30 の human 検証に依存。
- `XalInitialize` の非スタブ化（`src/core_patches.cpp` は peer lane）が着地したら、
  ブラウザ段の直前까지進むかを acceptance 1 本で実測（短窓・print capture のみ）。

## 詰まっている点

- **guest の `XalInitialize` がまだ stub**（ログ: `Stubbed guest XalInitialize - Xbox Live is unavailable on this port`）。
  ブラウザ段より前にここで止まるため、PR #34 / #35 は「必要だが十分ではない」。
- **実ブラウザでの E2E は未実施**（human の Microsoft アカウントが必要）。
- `emulator-dev/stage5/CMakeLists.txt` は release lane と共有のファイル。
  共有ツリーには触れず、**origin/main 直上の isolated worktree から PR として propose** した
  （release lane が同じ内容を別 PR で作っている場合はそちらを採用）。
- CPU 規定のため長時間起動の acceptance は未実施（短窓・print キャプチャのみ）。
