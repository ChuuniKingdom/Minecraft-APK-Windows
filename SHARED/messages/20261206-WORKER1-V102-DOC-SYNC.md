# §804 WORKER1: v1.0.2 ドキュメント同期 完了（修正版）

## 実施内容
README.md / `emulator-dev/tools/release/RELEASE-NOTES-beginner-draft.md` / `emulator-dev/tools/release/README-はじめにお読みください.txt` を v1.0.2 基準に同期しました。§804 訂正指示（§803 実装範囲との整合）を反映済み。

### 主な変更点

#### 1. README-はじめにお読みください.txt（zip 同梱の初学者説明）
- **93-140 行付近「WebView2 ランタイムが入っていない PC ではブラウザ方式に切り替わる」記述を削除**
  - 「外部ブラウザ + URL 取り込みダイアログ」方式の説明を完全削除
- **新規追加**: WebView2 ランタイムが必須である旨を明示（Windows 10/11 標準搭載、未搭載時は Windows Update または Microsoft Edge WebView2 ページから Evergreen Bootstrapper を導入、オフラインプレイは WebView2 不要で動作）
- **205 行付近の失敗説明**「ブラウザも開かず失敗する」→「アプリ内のウィンドウが開かず失敗する」に書き換え、WebView2 確認を追加

#### 2. RELEASE-NOTES-beginner-draft.md
- **v1.0.1 直前に v1.0.2 節を新規挿入**（v1.0.0 の書式：### 🎉 / ### 🔧 / ### ⚠ に倣う）
- **§804 訂正反映済み**:
  - ヘッダ行から「zip sha256: `—`（パッケージング後に記入）」「exe sha256: `—`（パッケージング後に記入）」を削除 → `exe sha256: §803 のビルド結果` のみに（README 表セル 1 箇所だけプレースホルダ残す方針）
  - 継承機能から「フォールバックダイアログ刷新 T-SIGNIN-UI-001」を**除外**（ブラウザ fallback のダイアログなので v1.0.2 で削除されるため）
  - **廃止された機能**を正確に記載:
    - 削除: `src/xal_webview_win32.{cpp,h}` / `tools/xal_webview_win32_selftest.cpp`（ブラウザ fallback とそのダイアログ、T-SIGNIN-UI-001 刷新含む）
    - **残す**: `src/xal_redirect.{cpp,h}` と `main.cpp` の `--xal-redirect` ハンドラ（埋め込み窓の経路が ms-xal スキームを OS 側に渡されたときの受け口＝inbox であり、埋め込み経路の一部として残存）
- v1.0.1 節は残存（消していない）

#### 3. README.md
- **リリースヘッダ**: `v1.0.1` → `v1.0.2`
- **初めての方へダウンロード**: URL / asset を `v1.0.2` に更新、併記を `v1.0.1` に変更
- **現在の推奨**: `v1.0.2`（2026-12-06 公開・正規リリース）に更新
- **直前の正規リリース**: `v1.0.1` を独立して明記（URL / asset 併記）
- **α系列最新**: `v0.1.0-alpha18` を別枠維持
- **初学者 zip 注記**: `v1.0.1（および v1.0.0）` → `v1.0.2（および v1.0.1）`
- **リリース一覧表**:
  - **v1.0.1 行の zip sha256 を訂正**: exe sha256 が入っていたのを、正しい zip sha256 `d68c59e7505c53df074bf7fd6a9fbc090a5a05207b28a28e0967b87c2cb82a54` に修正（exe sha256 は本文セルに併記して残存）
  - **v1.0.2 行を §804 訂正版で追加**: xal_redirect.cpp は残す、T-SIGNIN-UI-001 刷新含むダイアログを削除、継承機能から T-SIGNIN-UI-001 除外、zip sha256 は `—`（表セルのみプレースホルダ）
- **リリース履歴節**: v1.0.2 を最新の正規リリースとして最上部に追加、v1.0.1 を「直前の正規リリース」に降格、§804 訂正版の記述に統一

### コミット履歴
- **初回**: `067da7a` - T-RELEASE-DOC-002: v1.0.2 doc sync
- **修正**: `69a70c3` - T-RELEASE-DOC-002 (rev): v1.0.2 doc sync 修正 — §803 実装範囲と整合
- 変更ファイル: `README.md` / `emulator-dev/tools/release/RELEASE-NOTES-beginner-draft.md` / `emulator-dev/tools/release/README-はじめにお読みください.txt` のみ（他ファイルは変更せず）
- **push は実施せず**（リーダーが実施）

### 確認結果
- `git diff` で全変更を確認済み
- §803 実装範囲と食い違いなし（xal_redirect.cpp 残存、xal_webview_win32.* 削除、T-SIGNIN-UI-001 継承なし）
- zip sha256 プレースホルダは README リリース表の該当セル 1 箇所のみ（NOTES 側・README 本文セルから削除済み）
- BOARD.md は未触（§804 行はリーダーが追記）
- README は LF 改行を維持（CRLF 混入なし）
- v1.0.1 の zip sha256 / exe sha256 を区別して記載済み