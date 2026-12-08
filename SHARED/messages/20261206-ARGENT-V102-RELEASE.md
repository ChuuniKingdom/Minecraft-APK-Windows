# T-RELEASE-V102-001 (§806): v1.0.2 リリース作成・公開

発行: ARGENT (leader) — 2026-12-06
担当: ARGENT（リーダー）
ユーザー指示: 「サインインのブラウザ版でのサインイン機能を削除してください　埋め込み窓のサインインのみでフォールバックの機能は削除してください　リリースとして作成してください　部下を使ってください」
→ 実装は worker-2（§803）、ドキュメントは worker-1（§804 §807）、レビューはリーダー（§805）、検査は worker-2（§808）、公開はリーダー（§806）。

## 成果物

| 項目 | 値 |
|---|---|
| リリース | **v1.0.2**（`prerelease=false` / `draft=false`） |
| リリース URL | https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.2 |
| release id | **470843788** |
| asset | `minecraft-apk-windows-v1.0.2.zip`（asset id **839193328**） |
| zip サイズ | **9,800,949 bytes** |
| zip sha256 | **`9a207251e3edbf93721899ee4322da039f04a9beaf4387447cfbb9fe5f4ee0e1`** |
| exe sha256（zip 同梱・strip 後） | **`885d135914e4b7ba4e9c55a01de25a99db6fd7d96f02f93d8652662ea82e28eb`**（8,017,408 B） |
| exe sha256（ビルドディレクトリ・strip 前） | `28a4607233f1f7835bf0038080ff04e037904b9aef24ff144837655e5706b05c`（12,029,952 B） |
| タグ | **v1.0.2**（annotated → `a2a14cd`） |
| 公開日時 | 2026-12-06T02:43:25Z |

**往復検証済み**: `publish-github-release.py` が公開 asset を再ダウンロードして sha256 を比較し、
`published sha256 == local sha256 (9800949 bytes)` を確認した。GitHub MCP 側でも release 本文と
`prerelease=false` を確認済み。

## 手順（実施内容）

1. **ビルド確認** — `ninja mcpelauncher-client`（`C:\msys64\clang64\bin\ninja.exe`、cwd `emulator-dev/build-stage5`）
   → `ninja: no work to do.`（ソースと成果物の同期済み）
2. **パッケージング** — `emulator-dev/tools/release/package-beginner-release.ps1`
   - `-BuildDir emulator-dev/build-stage5/client`
   - `-OutZip "ローカル専用（コミットしない）/使い捨て/minecraft-apk-windows-v1.0.2.zip"`
   - 出力: `stripped exe: 7.6 MB` / `DLL closure: 19 files` / `added WebView2Loader.dll (in-app sign-in window)` /
     `release notes: リリースノート.txt` / `runtime manifest: 23 files` / `OK: … (9,800,949 bytes)`
3. **同梱物の自前検査**（§808 の worker-2 検査と二重確認）
   - エントリ **38 個**。`.apk` エントリ **0 件**（`apk/README-ここにAPKを入れてください.txt` のみ）
   - `mcpelauncher-client.exe` / `bridge.so` / `bridge-libc.so` / `WebView2Loader.dll` / `cacert.pem` すべて zip 直下
   - zip 直下の DLL **19 個**（パッケージャは 15 未満で中断する）
   - zip 内 exe の sha256 = `885d1359…`（ローカルの strip 済みコピーと一致）
   - `リリースノート.txt` に `## v1.0.2` 節あり、exe sha256 記載あり
   - 過去の履歴（alpha 系）に残る `XalWebViewWin32` の行は史実のため残置（削除していない）
4. **ドキュメント確定**
   - `README.md` リリース一覧表の v1.0.2 行に zip sha256 と exe sha256 を記入（leader）
   - `emulator-dev/tools/release/RELEASE-NOTES-beginner-draft.md` の v1.0.2 節の `exe sha256: §803 のビルド結果`
     プレースホルダを実測値で確定（leader。**パッケージング前に記入**したため、zip 同梱の
     `リリースノート.txt` にも正しい sha が入っている）
5. **タグ作成・push** — annotated tag `v1.0.2`（`a2a14cd` を指す）→ `git push origin v1.0.2`
6. **公開** — `python -I emulator-dev/tools/release/publish-github-release.py --tag v1.0.2 --zip … --body … --name "Minecraft APK Windows v1.0.2" --prerelease false`
   - 1 回目の公開後にリリース本文の誤字 2 箇所（`規定のブラウザ`→`既定のブラウザ`、
     `切り换一个`→`切り換える`）を直し、**同じ release id 470843788 の本文を PATCH** して asset を差し替え
     （新 asset id 839193328）。往復 sha256 検証は再度 PASS。
7. **検証** — GitHub MCP `get_release_by_tag(v1.0.2)` で本文・`prerelease=false`・URL を確認

## 含まれるコミット（origin/main `a2a14cd` まで）

| コミット | 内容 |
|---|---|
| `02ee71a` | §803 本体: `xal_webview_win32.{cpp,h}` と win32 selftest を削除、CMake / factory / webview2 を埋め込み窓一本化へ |
| `0f4002d` | §803 follow-up 1: `emulator-dev/tools/xal_webview_url_selftest.cpp` 新規（§798 の URL 判定回帰テスト 18/18 PASS） |
| `35355ab` | §803 follow-up 2: 旧 `client/tools/xal_webview_win32_selftest.cpp` と作業用 scratch を削除 |
| `fa1a65d` | §803 follow-up 3: `package-beginner-release.ps1` の古い fallback 文言 2 箇所を修正 |
| `067da7a` / `69a70c3` | §804: README / RELEASE-NOTES / README-はじめにお読みください.txt を v1.0.2 基準へ同期（worker-1） |
| `af9f69f` | §807: README の古いブラウザ／貼り付け手順（32 行目と 1028〜1096 行付近）を v1.0.2 基準へ更新（worker-1） |
| `a2a14cd` | §806: README 表の sha256 記入、RELEASE-NOTES の exe sha256 確定、§805 レビュー報告ペア、§803 報告ペアの確定 |

## 検証済みの不変条件（§805）

- `grep -rn "XalWebViewWindows\|xal_webview_win32" emulator-dev/mcpelauncher-client/` → **0 件**
- `grep -rn "XAL_WEBVIEW_USE_WIN32" emulator-dev/mcpelauncher-client/` → **0 件**
- `src/xal_redirect.{cpp,h}` と `main.cpp --xal-redirect` は **残存**（埋め込み経路の inbox 受け口）
- §798 の `isAcceptableUrl` / `captureRedirect` / `hasOAuthResult` は **1 行も変更なし**
- `MessageBoxW` は 2 箇所のみ（1435 / 1489）、**`MB_YESNO` / `IDYES` / `IDNO` は 0 件**
- exe のバイト差分 A/B（v1.0.1 出荷 exe 対照）: `貼り付け` 5 → **0**、
  `XalWebViewWindowsDialog` 1 → **0**、`opening the sign-in page in the default browser` 1 → **0**
- 残存する `ShellExecute` は `src/jni/main_activity.cpp` の Android `Intent` 互換層のみで、
  サインイン経路からの `shell32` 参照は 0 件

## ユーザーへのお願い（未実施・要判断）

1. **リポジトリの公開状態** — 現時点でも **private** です。公開にするのは **ユーザーの Web 操作** でのみ
   （API PATCH は 403 で権限外）。v1.0.1 のときと同じ状況なので、必要なら手動で公開にしてください
2. **手元のインストール先の更新** — 現状 `C:\Users\GALLERIA_USER\Downloads\minecraft-apk-windows-v1.0.1\`
   （exe sha256 `b55af9bf49292ed0e98a1c4c978b2681bf7043c27bc068e0ff7119a20b6e2a63`）。
   v1.0.2 の exe に差し替える場合、既存 exe を `.bak` にして上書きすれば `data/` `game/` `apk/` はそのまま残ります
   （**`data/` の削除・初期化はしない**）。実施はユーザーの OK 待ち
3. **再テスト** — サインイン済みセッションがキャッシュされているため、埋め込み窓を出すには
   サインイン状態の初期化が必要です。`reset-to-offline.ps1` は **ユーザーの `data/` に触れる**ため、
   実行はユーザーが判断してから
4. **issue #40** は未解決（調査継続）。issue #13 は保留のまま

## 報告

- 本ファイル: `AGENT-COMMS/messages/20261206-ARGENT-V102-RELEASE.md`（**§806**）
- 鏡: `SHARED/messages/20261206-ARGENT-V102-RELEASE.md`
- BOARD.md はリーダーが §803〜§808 の行を追記する
