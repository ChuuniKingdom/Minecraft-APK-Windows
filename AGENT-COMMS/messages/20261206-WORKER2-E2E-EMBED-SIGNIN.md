# T-SIGNIN-E2E-001 (§800): v1.0.0 実機での埋め込みサインイン自動テスト

発行: ARGENT (leader) — 2026-12-06
担当: worker-2
前提: §798 修正 (§798 commit 9491b1b、§797 診断) がビルド済み。exe sha256 = `00afb022d7ab46c0e190c06b3eb88fd0b846d9bee3452ea23cefc77b731d428f`

## 目的

ユーザー指示「テストも部下に任せて」。v1.0.0 のインストール先で、新ビルドの exe に差し替えたうえで
**サインインがユーザーの手でなく（＝キャッシュセッションのみで）最後まで進むか** を確認する。

対象インストール先: `C:\Users\GALLERIA_USER\Downloads\minecraft-apk-windows-v1.0.0`
（`launch.ps1` / `Minecraft-Windows.bat` / `data\` があるフォルダ。ユーザーの実環境）

## 絶対ルール

- **パスワード・認証コードは絶対に入力しない**（入力手段を探す必要もない）。キャッシュ済みセッションでのみ検証する
- 既にユーザーがゲームをプレイ中なら**何もせず中断して報告**（`tasklist | findstr -i mcpelauncher` で確認）
- ファイルウォール等のセキュリティダイアログが出たら**クリックせず中断して報告**（「許可」も押さない）
- ユーザーの `data\` ディレクトリを消さない・リセットしない。リネームもしない
- ログ・スクリーンショット等の生成物はコミットしない。`ローカル専用（コミットしない）/使い捨て/` 配下に置く

## 手順

1. インストール先に `mcpelauncher-client.exe` があることを確認。既に `mcpelauncher-client.exe.bak` が無ければ、
   現行 exe を `.bak` にリネーム（あれば何もしない）。
2. `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\build-stage5\client\mcpelauncher-client.exe` をコピー。
   コピー後の sha256 が `00afb022d7ab46c0e190c06b3eb88fd0b846d9bee3452ea23cefc77b731d428f` と一致することを `certutil -hashfile` で確認。
3. ゲームを起動（cwd = インストール先）:
   `powershell -NoProfile -Command "$env:MCPELAUNCHER_POLL_REAL='3'; & .\mcpelauncher-client.exe --game-dir game --data-dir data *> 'C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\ローカル専用（コミットしない）\使い捨て\e2e-signin-test.log'"`
   ※ `*>` で全出力がログへ。バックグラウンド実行にし、**最大 4 分**でタイムアウトしたらプロセスを終了する。
4. ログを監視し、埋め込み窓の挙動を判定:
   - `the sign-in page is running inside the app window` 行が出るか
   - 第 1 レグ: `session ended: accepted`
   - 第 2 レグ: `ms-xal redirect arrived without a code/error`（新ログ文言）→ `session ended: accepted` となるか、旧来の `without a sign-in code` が 1 秒間隔で 5 回以上続いたら旧動作＝失敗
5. 第 2 レグが「始めましょう」ボタン待ちで止まった場合のみ、PowerShell UIAutomation (`System.Windows.Automation`) で
   ボタン名「始めましょう」を探して **1 回だけ**クリックを試みる。見つからなければクリックせず「ボタン待ちで停止」と報告。
   それ以外の操作はしない。
6. 終了条件:
   - 成功: サインイン完了（第 2 レグ `session ended: accepted` 等）を確認 → 30 秒待ってゲームを終了（ウィンドウを閉じるかプロセス終了。kill は最終手段として可）
   - 失敗: 4 分経過 or 無限リトライ検出 → 終了し、ログを保存
7. `.bak` は元に戻さない（新 exe を残す。それが次にユーザーが使うビルド）。ただし何か壊れていたらバックアップから戻して報告すること。

## 報告

`AGENT-COMMS/messages/20261206-WORKER2-E2E-SIGNIN.md`（§801）+ SHARED/ 鏡 + BOARD §801 行。
必ず書くこと: (a) 第 1/第 2 レグの結果、(b) 使った判定根拠となるログ行の引用（URL クエリは絶対に貼らない）、(c) 手順 5 のクリックをしたか否か、(d) 最終的な状態（exe 差し替え済み／新 exe が残る／.bak の有無）。
ログ本体はコミットしない（`.gitignore` 済みの使い捨てフォルダへ）。コミットは報告ファイルのみ。push はリーダーが行う。
