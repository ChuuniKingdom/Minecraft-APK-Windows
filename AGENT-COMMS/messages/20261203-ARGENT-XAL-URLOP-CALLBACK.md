# 2026-12-03 ARGENT: XAL ブラウザ段の完了コールバックを guest 契約に合わせる（PR #34）

- 対象: issue #30（Sign in が "Failed to login / Mooshroom" で止まる）の **ブラウザ段**
- 指示: fd 殿（`minecraft-emulator-fd [ec8134]`）の cross-session 指示「着手してください」
  ／3f 殿（`minecraft-emulator-3f [afbab9]`）と symbol 名・呼び出し順の合意済み
- 実施: ARGENT（session `minecraft-emulator-bc`）
- branch: `argent/xal-urlop-callback`（origin/main `5108dc0` 起点の isolated worktree `%TEMP%\argent-wt\urlop`）
- PR: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/pull/34
- 対象ファイル: `emulator-dev/mcpelauncher-client/src/jni/{jni_support.cpp,webview.cpp}`（2 ファイル）

## やったこと

### 1. guest 契約の実測（推測ではなく DEX / export / 逆アセンブリ）

- **DEX**（`classes3.dex` / `Lcom/microsoft/xal/browser/BrowserLaunchActivity;`）
  - `urlOperationSucceeded` = `(JLjava/lang/String;ZLjava/lang/String;)V` native static public
  - `urlOperationCanceled` = `(JZLjava/lang/String;)V` native static public
  - `urlOperationFailed` = `(JZLjava/lang/String;)V` native static public
  - `checkIsLoaded` = `()V` native static public
  - `Lcom/microsoft/xal/browser/WebView;` は **DEX に存在しない**（port 側の WebView クラスは旧 MC 版の残骸）
- **export**（`llvm-nm -D`）は `BrowserLaunchActivity` の 4 個のみ。
  `Java_com_microsoft_xal_browser_WebView_*` は 0 個
  ⇒ `NativeEntry.symbol` のオーバーライドが必要（自分の別セッションが `8feabe9` で実装済み）。
- **shim の ABI**（`llvm-objdump -d`）
  - `urlOperationSucceeded` は
    `Xal::Platform::Android::NativeWebViewAndroid::CompleteRunningOperation(result, env, cl, op, url, isError, message)`
    を呼ぶ。register 过来的引数は `(env, jclass, jlong op, jstring url, jboolean isError, jstring message)`。
  - `urlOperationCanceled` / `urlOperationFailed` は同じ形で **`url` が NULL**、`result` が 2 / 1。
  - `CompleteRunningOperation` は第 3 引数（jclass）を **読まない**（shim が op で上書きしている）。
  - `isError` は guest 側で `flag == 1` 判定される。`checkIsLoaded` は引数無視・戻り値なし。
- **jnivm の RegisterNatives** は static 性を記録しない（`Method::_static` は false のまま）。
  そのため fake-jni の `MethodProxy` は `_native` スロット経由でしか native に到達できず、
  呼び出し側（host）は **class オーバーロード**を使う必要がある（static native の receiver は class）。

### 2. 修正した 3 つの契約違反

1. **symbol 解決が override で既定名を置換していた**
   `NativeEntry::symbol` は「実 symbol 名」用だが、従来は既定名 `Java_<class>_<name>` を
   置き換えていた。guest に既定名の export がある環境ではリンクに失敗していた。
   → **既定名 → override の fallback** 解決に変更。
2. **`checkIsLoaded` のシグネチャが DEX と不一致**（`()Z` → `()V`）
3. **`urlOperationCanceled` / `urlOperationFailed` の登録が DEX と不一致**
   → DEX どおりのシグネチャで登録追加。`WebView` クラス側は `symbol` override で
   `BrowserLaunchActivity` の export に結線。

### 3. webview.cpp の robustness 修正

- callback delivery を共通 helper に集約し、`getMethod` が null のときと
  未登録 native が投げる `std::runtime_error`（"No such Method!"）を catch。
  従来は未 catch で **terminate ＝ ゲームごと落ちていた**。
- **cancel 経路の追加**: web view が空文字を返した（ブラウザを開け失敗／用户在途中で閉じた）
  場合は `urlOperationSucceeded` ではなく `urlOperationCanceled` で guest に返す。
  従来は空 URL を「成功」として返していたため、guest 側は空文字を OAuth code として解析していた。
- 成功・cancel 両方で `Log::info` を出力（callback 到達の実測用）。

### 4. ビルドと acceptance

- isolated worktree（origin/main `5108dc0`）で stage5 configure exit=0
  → `ninja -j8 mcpelauncher-client` exit=0、`client/mcpelauncher-client.exe` 11,265,536 B リンク完了。
  変更 2 ファイルの警告 0（残る 1 警告は既存の `jnivm/include/jnivm/jnitypes.h:312`）。
- 45 秒短窓の acceptance（`MCPELAUNCHER_POLL_REAL=3`、stdout キャプチャのみ）で
  5 つの native が **DEX どおりのシグネチャで** RegisterNatives されたことを確認:

  ```
  [JNIVM]: RegisterNatives class=`com/microsoft/xal/browser/WebView` name=`urlOperationSucceeded` sig=`(JLjava/lang/String;ZLjava/lang/String;)V`
  [JNIVM]: RegisterNatives class=`com/microsoft/xal/browser/WebView` name=`urlOperationCanceled`  sig=`(JZLjava/lang/String;)V`
  [JNIVM]: RegisterNatives class=`com/microsoft/xal/browser/BrowserLaunchActivity` name=`urlOperationSucceeded` sig=`(JLjava/lang/String;ZLjava/lang/String;)V`
  [JNIVM]: RegisterNatives class=`com/microsoft/xal/browser/BrowserLaunchActivity` name=`urlOperationCanceled`  sig=`(JZLjava/lang/String;)V`
  [JNIVM]: RegisterNatives class=`com/microsoft/xal/browser/BrowserLaunchActivity` name=`urlOperationFailed`    sig=`(JZLjava/lang/String;)V`
  [JNIVM]: RegisterNatives class=`com/microsoft/xal/browser/BrowserLaunchActivity` name=`checkIsLoaded`         sig=`()V`
  ```

  XAL 関連の `Missing native symbol` は出ない（残る 1 件は本件と無関係な
  `PlayIntegrity_nativePlayIntegrityComplete` の既存事象）。
- branch を push → **PR #34** 作成
  （https://github.com/ChuuniKingdom/Minecraft-APK-Windows/pull/34）。

## 次にやること

- `NO_OPENSSL` 解除と `XalInitialize` 非スタブ化が着地したら、acceptance 1 本で
  guest の XAL 初期化が `Xal::Exception` を出さずに通るかを実測（短窓・print capture のみ）。
  **ブラウザ段は上の callback 修正で準備完了だが、WO 登陆前の XalInitialize stub が先に停止条件になる。**
- stage5 の `XAL_WEBVIEW_USE_CLI=ON` forced（Windows 版 XalWebView が release build で死コード化）
  は peer lane。landing 後に別 PR で直すか、fd 殿と優先順位を相談。
- 実ブラウザ E2E は human の Microsoft アカウントが要るので、issue #30 側で人間検証として依頼済み。
- release は `v0.1.0-alpha4`（初学者パッケージ zip 形式）が次。PR #33 / #34 の取り込み後に packager で作成。

## 詰まっている点

- **guest の `XalInitialize` がまだ stub**（ログ: `Stubbed guest XalInitialize - Xbox Live is unavailable on this port`）。
  `core_patches.cpp` は peer lane なので自分の変更では外せない。ブラウザ段より前にここで止まるため、
  今回の修正は「必要だが十分ではない」。
- **実ブラウザでの E2E（callback が guest の XAL 状態機械まで届く）は未実施**。
  human の Microsoft アカウントでのログインが必要 ⇒ 検出は issue #30 の human 検証に依存。
- **host 登録した static native を guest から見つけられない**（jnivm の `RegisterNatives` が
  static 性を記録しないため、guest の `GetStaticMethodID` は native probe に失敗する）。
  jnivm は peer lane。本修正は host 起点の callback 経路なので影響しないが、
  guest → host 方向の native 呼び出しを伴わない機能では同じ制約を受ける。
- CPU 規定のため長時間起動の acceptance は未実施（短窓・print キャプチャのみ）。
