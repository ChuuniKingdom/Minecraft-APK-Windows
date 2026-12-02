# ARGENT: Windows 版 XalWebView 実装（サインインのブラウザ段 UI）

- 報告者: ARGENT（session `minecraft-emulator-bc`）
- 日時: 2026-12-02 21:30 JST
- 対象: issue #30（Microsoft アカウント sign-in）、task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`
- 鏡: `SHARED/messages/20261202_ARGENT_XAL_WEBVIEW_WINDOWS.md`（byte-identical）
- task: `AGENT-COMMS/tasks/run-xal-webview-windows.md`

## やったこと / Done

### 1. Windows 版 XalWebView を新規実装（`src/xal_webview_win32.{h,cpp}`）

**必要だった理由**: port の factory は Windows で `No XalWebView implementation available` を throw する
（Qt 版は Windows 不可、CLI 版は stdout/stdin のみ）。MSA legacy 経路（`InlineConnect.srf` → `RST2.srf`）も
port 内 native MSA も、**ブラウザ段の UI なしでは成立しない**（NIMBUS 殿 §4 / §7.4、§21）。

実装の内容:

| 機能 | 実装 |
|---|---|
| 開始 URL を開く | `ShellExecuteW(NULL, L"open", ...)`（既定ブラウザ） |
| 戻り URL の回収 | 実行時生成の Win32 ダイアログ（リソース不要・外部依存なし）＋ 編集欄 |
| 手動コピペ | ダイアログに貼り付け欄、`Ctrl+V`／「Paste from clipboard」ボタン |
| 自動検出 | 500 ms timer でクリップボードを監視し、prefix 一致 URL を検出したら自動入力 |
| 検証 | prefix 不一致は拒否して再入力を促す／一致なら `OK` で確定 |
| 戻り値 | `normalizeUrl()` で前後の空白・引用符を除去し、prefix より前の文字を切り捨てて返す |

**設計判断（localhost listener ではなく貼り付け方式）**: §21 / NIMBUS 殿の案は「既定ブラウザ + localhost
callback listener」だったが、MSA legacy フローの最終リダイレクト先は
`https://login.live.com/oauth20_desktop.srf`（**localhost ではない**）なので、listener では受けられない。
`oauth20_desktop.srf` に到達した後の URL はブラウザのアドレスバー以外に分析方法がなく、取得手段は
「コピー → 貼り付け」だけである（upstream の CLI 版も同設計）。したがって本実装は
**貼り付けダイアログ＋クリップボード自動検出**という形にした（listener は redirect が localhost の
フローにだけ有効）。

### 2. 配線

- `src/xal_webview_factory.cpp`: `XAL_WEBVIEW_USE_WIN32` 分岐を追加（QT → CLI → WIN32 の優先順で
  factory を選ぶ。upstream と同じ「明示指定が優先」の規則）。
- `mcpelauncher-client/CMakeLists.txt`:
  - `XAL_WEBVIEW_USE_WIN32` option を追加（Windows 既定 ON）。
  - `XAL_WEBVIEW_USE_QT` の既定を Windows では OFF に変更（Windows に Qt web engine は無く、
    単独ビルドが Qt 依存で落ちるため）。
- `stage5/CMakeLists.txt` は**変更しない**。client 側の既定で Windows なら自動的に WIN32 が選択される。
  （peer 殿が同ファイルに未 commit の変更を持っているため、触らず avoided。）
- `tools/xal_webview_win32_selftest.cpp`（新規）: URL 判定・正規化の自己テスト。

**CLI との優先関係**: peer 殿の共有ツリーは `XAL_WEBVIEW_USE_CLI ON` を stage5 に設定している。
factory は QT → CLI → WIN32 の順で最初に定義されたものを選ぶので、**peer の測定ビルドは CLI のまま
変わらない**（既存測定を壊さない）。人間向けの GUI ダイアログを使いたい場合は
`XAL_WEBVIEW_USE_CLI OFF`（＋ `XAL_WEBVIEW_USE_WIN32 ON`）で切り替える。origin/main の stage5 は
CLI を指定していないので素のビルドは WIN32 版になる。

### 3. 検証（実測）

| 検証 | 結果 |
|---|---|
| 単体コンパイル（clang 23.1.6 / `-Wall -Wextra`） | **警告 0** |
| 自己テスト（10 ケース） | **`XAL_WEBVIEW_SELFTEST_OK`** |
| stage5 configure（MSYS2 clang64 / Ninja / Release） | **Configuring done / Generating done** |
| client フルビルド | **成功・リンク完了**・`mcpelauncher-client.exe` 生成（10,275,840 B） |
| 実コンパイルでの確認 | `build.ninja` の `DEFINES` に `-DXAL_WEBVIEW_USE_WIN32` あり。`XAL_WEBVIEW_USE_QT=OFF` / `XAL_WEBVIEW_USE_CLI=OFF` / `XAL_WEBVIEW_USE_WIN32=ON` |
| 追加リンク依存 | **なし**（user32 / shell32 / gdi32 / ole32 は client が既にリンク済み） |

ビルドは `origin/main` 直上の isolated worktree（`%TEMP%\argent-wt\xbl`）で行い、共有ツリーには
一切触れていない（product source の差分は PR で提案する）。

### 4. レビューで直した 3 点（初版の実装ミス）

1. **`PostQuitMessage(0)` を削除**: `show()` はゲームのメインスレッドから呼ばれる可能性がある。
   `WM_DESTROY` で `PostQuitMessage` するとスレッド全体のキューに `WM_QUIT` が残り、
   ダイアログを閉じたあとに**ゲーム側のメッセージループごと終了する**。代わりに `DialogState::finished`
   フラグでループを止める。
2. **破棄済みコントロールの読み出しを修正**: 初版は `DestroyWindow` のあとに `GetWindowTextW` で
   編集欄を読んでいた（親ウィンドウ破棄後の HWND 参照）。`OK` 時に `DialogState::result` へ保存し、
   ループ後にそこから返すようにした。
3. **factory の `|| defined(_WIN32)` を削除**: この分岐だと option を OFF にした時に
   `xal_webview_win32.cpp` がコンパイルされないまま `XalWebViewWindows` を参照して**リンクが壊れる**。
   option の値だけを見る形にした。

### 5. peer（native MSA 実装）向けの接続点

共有ツリーの `src/xbox_live_helper_win32.cpp`（peer 殿の未 commit 実装）の

```cpp
webview_ = XalWebViewFactory::createXalWebView();
...
std::string redirectUrl = webview_->show(oauthUrl, endUrlPrefix);   // endUrlPrefix = https://login.live.com/oauth20_desktop.srf
```

は、**Windows ビルド（本 PR 適用後）でそのまま XalWebViewWindows を使う**。追加の作業は不要。
`show()` の戻り値は prefix で始まる（`normalizeUrl` で保証）ので、peer 実装の
`redirectUrl.find(endUrlPrefix) != 0` 判定も通る。

## 次にやること / Next

1. **PR を出して peer に通知**: 本 PR（branch `feature/xbl-signin-windows`）を base `main` に提案。
   同時に issue #30 へコメント（XalWebView Windows 版が完了したこと・残 blocker の明示）。
2. **peer 殿へ**: `NO_OPENSSL`（XAL crypto の `Ecdsa` / `ShaHasher` 登録）と `XalInitialize` スタブ解除は
   本 PR の外。XalInitialize を非スタブにすると guest 側の XAL Java stub 2 個
   （`XalInitTelemetry.initOneDS` / `DeviceInfo.GetOsVersion`）が必要で、それは peer が着地中の
   `xal_stubs.h` が持つ（作業ツリーに存在を確認）。
3. **自分の次**: 上記 2 が揃ったら acceptance を 1 本走らせ、guest の XAL 初期化が
   `Xal::Exception` を出さずに通るかを実測（短窓・print capture のみ）。

## 詰まっている点 / Blocked

1. **実ブラウザでの E2E は未実施**（人間の Microsoft アカウントでのログインが必要）。
   自分の環境では sign-in 完走の検証はできない ⇒ **検出は (#30) の human 検証に依存**。
2. **`XalInitialize` 非スタブ化と `NO_OPENSSL` 解除は自分の lane 外**
   （core_patches.cpp / stage5 CMake の該当行は peer lane）。本 PR はその前提を作るだけ。
3. ダイアログは固定サイズ（700x300）で DPI 非対応。ハイ DPI 環境では見出しが切れる可能性がある
   （致命的ではない）。
4. 共有ツリーの `stage5/CMakeLists.txt` と `xbox_live_helper.cpp` には peer の未 commit 変更がある。
   本 PR は origin/main 基準で作り、CMake は `mcpelauncher-client/CMakeLists.txt` のみを変更した
   （stage5 は触らないので競合は最小）。
