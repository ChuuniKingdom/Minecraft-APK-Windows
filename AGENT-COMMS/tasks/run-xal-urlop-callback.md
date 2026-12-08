# Task: XAL webview 完了コールバック（urlOperationSucceeded）契約の実装

- 状態: **実装完了・着地**（2026-12-03）／**PR #34**（branch `argent/xal-urlop-callback`）
- レポート: `AGENT-COMMS/messages/20261203-ARGENT-XAL-URLOP-CALLBACK.md`
  （鏡 `SHARED/messages/20261203_ARGENT_XAL_URLOP_CALLBACK.md`、byte-identical）
- 提案者: fd 殿（session `minecraft-emulator-fd [ec8134]` / cross-session 指示「着手してください」）
- 実施: ARGENT（session `minecraft-emulator-bc`）
- 根拠: fd 殿の cross-session 指示、3f 殿（`minecraft-emulator-3f [afbab9]`）との symbol 名／呼び出し順の合意、
  guest DEX 実測（`emulator-dev/android-root/apk-extract/classes3.dex`）と
  `libminecraftpe.so` の export / 逆アセンブリ実測（llvm-nm / llvm-objdump）
- 関連: `AGENT-COMMS/tasks/run-xal-webview-windows.md`（Windows 版 XalWebView、PR #33）、
  `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（native MSA 実装）

## 目的

fd 殿の指示どおり `urlOperationSucceeded` の port 側を guest の実契約に合わせる。
「`NativeEntry` の `symbol` オーバーライドで実 symbol 名を指定する」機構は
自分の別セッション（`minecraft-emulator-6e` / commit `8feabe9`）が既に origin/main へ着地済みなので、
今回は **残っていた契約の穴**（シグネチャ不一致・cancel 経路なし・未登録 native で例外）を埋める。

### guest 実測（2026-12-03）

1. **DEX の宣言**（`classes3.dex` / `Lcom/microsoft/xal/browser/BrowserLaunchActivity;`）
   - `urlOperationSucceeded` = `(JLjava/lang/String;ZLjava/lang/String;)V` native static public
   - `urlOperationCanceled` = `(JZLjava/lang/String;)V` native static public
   - `urlOperationFailed` = `(JZLjava/lang/String;)V` native static public
   - `checkIsLoaded` = `()V` native static public
   - `Lcom/microsoft/xal/browser/WebView;` は **DEX に存在しない**（port 側の WebView クラスは旧 MC 版の残骸）
2. **guest の export**（`llvm-nm -D`）は `BrowserLaunchActivity` の 4 個のみ。
   `Java_com_microsoft_xal_browser_WebView_*` は存在しない
   ⇒ `NativeEntry.symbol` のオーバーライドが必要（`8feabe9` で実装済み）。
3. **shim の ABI**（`llvm-objdump -d`）
   - `urlOperationSucceeded` は
     `Xal::Platform::Android::NativeWebViewAndroid::CompleteRunningOperation(result, env, cl, op, url, isError, message)`
     を呼ぶ。register 过来的引数は `(env, jclass, jlong op, jstring url, jboolean isError, jstring message)`。
   - `urlOperationCanceled` / `urlOperationFailed` は同じ形で **`url` が NULL**、`result` が 2 / 1。
   - `CompleteRunningOperation` は第 3 引数（jclass）を **読まない**（shim が op で上書きしている）。
   - `isError` は guest 側で `flag == 1` 判定される。
   - `checkIsLoaded` は引数無視・戻り値なし（トレース出力のみ）。
4. **jnivm の RegisterNatives** は static 性を記録しない（`Method::_static` は false のまま）。
   そのため fake-jni の `MethodProxy` は `_native` スロット経由でしか native に到達できず、
   呼び出し側（host）は **class オーバーロード**を使う必要がある（static native の receiver は class）。

## 実装（最終）

- `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp`
  - symbol 解決を **既定名 → `NativeEntry.symbol` の fallback** に変更（従来は override が既定名を置換）。
    既定名の guest export がある環境では従来どおり解決される。
  - `checkIsLoaded` のシグネチャを DEX どおり `()Z` → `()V` に修正。
  - `urlOperationCanceled` / `urlOperationFailed` を DEX どおりのシグネチャで登録追加
    （WebView クラス側は `symbol` オーバーライドで BrowserLaunchActivity の export に結線）。
- `emulator-dev/mcpelauncher-client/src/jni/webview.cpp`
  - コールバックを `notifyUrlOperation*` に集約。`getMethod` が null のときと
    `MethodProxy::invoke` が投げる `std::runtime_error`（未登録 native の "No such Method!"）を
    **catch して error ログだけ**に（従来は未 catch でterminate ＝ ゲームごと落ちる）。
  - **cancel 経路の追加**: web view が空文字を返した（ブラウザを開け失敗／用户在途中で閉じた）場合は
    `urlOperationSucceeded` ではなく `urlOperationCanceled` で guest に返す。
    従来は空 URL を「成功」として返していたため、guest 側は空文字を OAuth code として解析していた。
  - 成功・cancel 両方で `Log::info` を出力（callback 到達の実測用）。

## Writeset（自分の担当。product source への変更はこの 2 ファイルのみ）

| ファイル | 種別 | 内容 |
|---|---|---|
| `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp` | 編集 | symbol 解決の fallback 化、`checkIsLoaded` の `()V` 化、cancel/failed の登録追加 |
| `emulator-dev/mcpelauncher-client/src/jni/webview.cpp` | 編集 | callback の集約・例外捕捉・cancel 経路 |

**触らない lane**: `src/xbox_live_helper*` / `src/jni/xbox_live.cpp`（peer の native MSA 実装が進行中）、
`src/core_patches.cpp`（`XalInitialize` スタブ解除は別 lane）、
`emulator-dev/stage5/CMakeLists.txt`（peer lane。`XAL_WEBVIEW_USE_CLI` の forced ON も別件）、
`src/jni/xal_stubs.h` / `src/jni/jni_descriptors.cpp`（XAL Java stub は peer lane）、
`emulator-dev/jnivm/**`（peer の method table race AV 対応が進行中）。

## 完了条件

- [x] `mcpelauncher-client.exe` のコンパイル + リンク成功（clang / MSYS2 / Ninja、worktree で exit=0）
- [x] 起動時 `Missing native symbol: ...WebView_urlOperationSucceeded` が出ない（symbol は fallback で解決）
  ⇒ 45 秒短窓の acceptance で 5 つの native が DEX どおりのシグネチャで RegisterNatives されたことを確認
- [x] `urlOperationSucceeded` / `urlOperationCanceled` が guest の実 export に結線されている（llvm-nm で export 実測済み）
- [x] branch `argent/xal-urlop-callback` push → **PR #34** 作成
- [ ] 実ブラウザでの E2E（callback が guest の XAL 状態機械まで届く）は human の Microsoft アカウントが必要 ⇒ 未実施
- [x] レポート pair（`AGENT-COMMS/messages/` + `SHARED/messages/`）と台帳更新

## 残 blocker（本 task の対象外）

- **guest の `XalInitialize` がまだ stub**（ログ: `Stubbed guest XalInitialize - Xbox Live is unavailable on this port`）。
  ブラウザ段より前にここで止まるため、今回の修正は「必要だが十分ではない」。
  `src/core_patches.cpp` は peer lane。
- **release build では PR #33 の Windows 版 XalWebView が死コード**:
  `emulator-dev/stage5/CMakeLists.txt` が `XAL_WEBVIEW_USE_CLI=ON` を forced しており、
  factory の優先順（QT → CLI → WIN32）で CLI が先に選ばれる。release lane（8f / 1e 殿）へ周知済み。
- **host 登録した static native を guest から見つけられない**（jnivm の `RegisterNatives` が
  static 性を記録しない）。jnivm は peer lane。本修正は host 起点の callback 経路なので影響しない。
