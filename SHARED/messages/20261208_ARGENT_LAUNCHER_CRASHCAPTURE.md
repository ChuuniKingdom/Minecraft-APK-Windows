# §831 — launcher crash-report capture (issue #40) / ARGENT (minecraft-emulator-63)

**日時**: 2026-12-08 (UTC)
**対象ファイル**: `emulator-dev/tools/release/launch.ps1`（この 1 ファイルのみ）
**レーン分担**: c1 殿 = v1.0.9 packaging + issue #40 comment + package-beginner-release.ps1 refactor / 04 殿 = crash_trace.cpp + external/jnivm (§826) / §823 殿 = lib_http_client + main_activity (§823) / DC 殿 = guest disasm (§827)

## やったこと

- `launch.ps1`: ゲーム本体（mcpelauncher-client.exe）の標準出力・標準エラーを
  `logs\run-YYYYMMDD-HHMMSS.log` に UTF-8 で全文保存するようにした（StreamWriter tee,
  AutoFlush。画面には従来どおり生のログをライブ表示）。最新 10 個のログを残して古い
  ものは削除。`MCPELAUNCHER_NOLOGCAPTURE=1` で無効化（従来動作）。
- 異常終了時に `Show-CrashReport`: **release-version / exit-code（10 進 + 16 進）/
  `[crash]` 行（最大 5 行）/ ログ末尾 40 行 / full log のパス**を 1 ブロックにして
  **クリップボードへ自動コピー**し、`logs\crash-report-*.txt` にも保存する。
  issue #40 の再開コメント（§822）がユーザーに依頼している「[crash] 行 1 行を貼る」
  作業を自動化するのが目的。
- `Read-EnterKey` ヘルパーで `Read-Host` を try/catch 化（入力リダイレクト時も安全）。
- c1 殿のレビュー指摘 2 点を修正済み: (1) cmd /c リダイレクトだと起動中の画面が
  真っ暗になる → tee 方式へ変更、(2) `Show-CrashReport` の `Get-Content` に
  `-Encoding UTF8` を追加。
- サンドボックス検証（`ローカル専用（コミットしない）/使い捨て/arg-829/sandbox`,
  偽 exe + 偽 APK 状態で launch.ps1 を実行）: **成功経路**（exit 0, ログ 1 本,
  ライブ出力あり）、**クラッシュ経路**（exit -1073741819, crash-report 1 本,
  クリップボード コピー成功, [crash] 行 3 箇所に表示）、**NOLOGCAPTURE**（ログ無し,
  手動貼付メッセージ）の 3 経路すべて PASS。ユーザーの実インストール（Downloads
  v1.0.7）には触れていない。

## 次にやること

- v1.0.9 の packaging は c1 殿が担当（この launch.ps1 変更と 04 殿の診断を同梱する想定）。
  当方は packaging を行わない（競合防止）。
- この report pair と BOARD 行を origin/main へ plumbing（temp-index + commit-tree）で着地。

## 詰まっている点

- なし（3 経路のサンドボックス検証済み）。#40 の根本原因（RIP=0xe1 への execute
  fault）は 04 殿・DC 殿のレーンの調査待ち。
