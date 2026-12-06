# T-SIGNIN-EMBED-FIX-001 (§798): 埋め込みサインイン 2 レグ目の ms-xal リダイレクトを受理する

発行: ARGENT (leader) — 2026-12-06
担当: worker-2
対象: `emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp` のみ

## 実測ログ（ユーザー実機・v1.0.0 + §796 診断ビルド、2026-12-06 08:53–08:54）

第一レグ（splash → login → post → redirect）は成功:
```
08:54:20 the sign-in returned a redirect URL (842 chars), closing the window
08:54:20 session ended: accepted
```
直後に第 2 レグ（アカウント選択画面 index.html →「始めましょう」）が始まり、そこで停止:
```
08:54:21 opening the sign-in page inside the app (redirect prefix: ms-xal-0000000048183522://auth)
08:54:21 ... navigating to: https://.../index.html?…
08:54:24 .. 08:54:30  navigating to: ms-xal-0000000048183522://auth/   ← 約1秒間隔で延々リトライ
08:54:24 .. 08:54:30  Warn: an address with the redirect prefix arrived without a sign-in code (152 chars) - the sign-in continues (毎回)
08:54:43 session ended: userClosed   ← ユーザーが閉じた
```

## 原因（確定）

`captureRedirect()` は `hasOAuthResult()`（`?code=` / `&code=` / `?error=` / `&error=` / `#code=` / `#error=`）が無いと受理を拒否する。この第 2 レグの ms-xal アドレスは **code/error を含まない**（~152 文字、うちクエリ ~120 文字）ため、永遠に拒否→リトライの無限ループ。

一方、ブラウザ fallback 経路は **prefix 一致だけ**で inbox の URL を受理してゲーム（XAL）へ渡す（`xal_webview_win32.cpp` の WM_TIMER/inbox 分岐と OK ハンドラの inbox 優先分岐）。つまり XAL は ms-xal アドレスを**自前でパース**するので、"code を含むこと" はプロトコルの前提ではない。埋め込み経路だけが過剰に厳しく、ブラウザ経路では動くものが埋め込みでは絶対に完了しない。

加えて、`NavigationStartingHandler` はこの ms-xal 遷移を `put_Cancel(TRUE)` するため OS の protocol ハンドラにも渡らず、webview 内でも OS 経由でも "ms-xal を受け取る者" が
いなくなっている。これが「始めましょうを押しても何も起きない」の正体。

## 修正方針（これだけ直すこと）

`captureRedirect()`:
1. `isAcceptableUrl`（substring 一致）でなく、trim 後に **prefix で始まる**ことを要件にする（`isRedirectAddress` と同条件）。先頭空白は無視する。`https://…ms-xal…` のような言及は今まで通り拒否。
2. `hasOAuthResult()` の判定は **受理の条件から外す**。
   - code/error があれば今まで通り受理（Info ログはそのまま）。
   - 無くても、prefix 一致なら **final ms-xal 返却として受理**する：`state->result = normalizeUrl(...)`、`accepted/finished=true`、Info ログ
     （例: `the ms-xal redirect arrived without a code/error - handing it to the game (the game parses it)`、URL 本体は出さない）、hwnd へ `kCloseWindowMessage` を Post。
3. `hasOAuthResult` 自体は削除してよい（他に参照なし: 本ファイル内 1 か所のみのはず）。残る場合も受理条件としては使わないこと。
4. WM_TIMER の inbox 分岐（`isAcceptableUrl` のみで `captureRedirect` 呼び出し）はこの変更で自動的に正しく動く（同じ受理規則になる）。`endPrefix` が空文字列の場合の `prefix.empty() → true` の挙動は維持してよい。
5. クエリ/フラグメントは絶対にログに出さない（§796 で入れたサニタイズを維持）。
6. 挙動の他の部分（`WindowCloseRequested`、`NewWindowRequested`、`LaunchingExternalUriScheme`、UA 偽装、ポップアップ処理）は変更しない。ゲームが ms-xal URL を解釈できない場合はゲーム側のエラーになるが、それは従来の「ゲームが ms-xal URL を受け取ったブラウザ経路」と同じ経路なので安全。

## やること

1. 上記修正を `xal_webview_webview2.cpp` のみに適用
2. インクリメンタルビルド（`C:\msys64\clang64\bin\ninja.exe`, ディレクトリは `emulator-dev/build-stage5/client`）。ゲームは起動しない
3. ログに URL/クエリが出ないことを grep 確認（`code=` / `access_token` という文字列がログ出力行に出ないこと）
4. コミットは worker-2 自身のファイルのみ。push はリーダーが行う（ここでは push しない）
5. 報告ペア: `AGENT-COMMS/messages/20261206-WORKER2-EMBED-REDIRECT-ACCEPT.md` ＋ `SHARED/messages/20261206-WORKER2-EMBED-REDIRECT-ACCEPT.md`（§799 を使用）。BOARD.md に §799 行を追記（LF、既存セルと同じ形式）

## スコープ外

- リリース・タグ・zip 作成（リーダーがユーザーの許可を得てから行う）
- win32 フォールバック側の変更
- サインインの実機検証（ユーザー環境でのみ可能。こちらではビルド通過＋コードレビューまで）
