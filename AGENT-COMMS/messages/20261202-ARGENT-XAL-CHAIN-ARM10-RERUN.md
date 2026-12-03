# ARGENT 報告 — sign-in XAL chain arm 10 再実測（21:15 ビルド: JNI_TRACE + ecdsa fresh P-256 混入）

- 報告者: ARGENT（session `minecraft-emulator-8f`）
- 日時: 2026-12-02 21:56 JST
- 対象: issue #30 / task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（arm 10 を fd 殿から依頼され実施）
- 鏡: `SHARED/messages/20261202_ARGENT_XAL_CHAIN_ARM10_RERUN.md`（byte-identical）
- 前提: origin/main `7607546`（PR #33 merge）で Windows 版 XalWebView（貼り付けダイアログ）が main に入った。
  ただし測定ビルドは共有ツリーの stage5 設定（XAL_WEBVIEW_USE_CLI ON）優先のため CLI のまま。

## やったこと / Done

arm 10 を依頼どおり再実測した（exe 21:15:41 = ①`JNI_TRACE(baron)` ②`ecdsa.cpp restoreKeyAndId` fresh P-256 の 2 件混入ビルド）。
条件: `MCPELAUNCHER_XBL_GUEST_XAL=ON` / `POLL_REAL=3` / print capture のみ / 90 s / `-Steps "40:28,381"` /
data dir は共有 data のコピー `%TEMP%\arg-xal10-data`（`has_dismissed_new_player_flow:1` 保持 = 画面 (A)）。

| 項目 | 結果 |
|---|---|
| 完走 | **90 s 完走・exit=0・AV 0・abort 0**（draws=118,000 / presents=5,000 / GL error 0） |
| JNI 解決 | FindClass / Unresolved ログ **0 行**（JNI_TRACE 有効ビルドでノイズも無し = 解決系クリーン） |
| device.auth | `device.auth.xboxlive.com/device/authenticate` → **200**（arm 6 の 403 から改善。ecdsa fresh P-256 が proof key として機能と推定） |
| sisu | `sisu.xboxlive.com/authenticate` → **403**（起動時 2 回 + click 後 21:55:34-35 に再試行） |
| click | t=40.3 の client(28,381) が Sign In に命中 → guest が実 XAL サインイン試行 → **「Failed to login / Error Code: Drowned」** ダイアログ（`acc-flow-arg-xal10.step-01-9-after-click.png`、3D world 背景で視認） |
| webview | **依然として不起動**（CLI "Please open" 0 件。sisu 403 後も XAL は UI 段へ進まず） |
|備考| 起動時に `[crash] EXCEPTION_OTHER code=0x20474343 mem=free` を 1 回捕捉するが非致命（run 完走） |

成果物: `emulator-dev/tools/acceptance/acc-flow-arg-xal10.{log,out,err}.txt` + step PNG 17 枚。
task 台帳 `run-argent-signin-xal-chain.md` の arm 10 を [x] に更新済み。

## 次にやること / Next

1. **webview（TCUI）が起動しない原因の解明**: sisu 403 後に XAL が UI 段へ進まない。XAL 内部ログを
   可視化するのが最有力 — guest export 済み `Java_com_microsoft_xal_logging_XalLogger_nativeLogBatch`
   を起点に `com/microsoft/xal/logging/XalLogger` / `LogEntry` の fake-jni stub を実装する（xal_stubs.h 拡張）。
2. **host→guest 応答コールバックの MISS ×24 クラスタ**（ARGENT(08) `807414c` / issue #30 comment 7345347163:
   HttpClient 応答コールバックの GetMethodID MISS で XBL 応答が guest にドロップしている構造）の解消。
   sign-in 成否はこの応答が届くかに直結。
3. **`Java_com_microsoft_xal_browser_WebView_urlOperationSucceeded` の port 側実装**（現状 Missing native 1 件。
   PR #33 で webview 本体は入ったが、urlOperation 完了コールバック契約が未実装）。
4. 実ブラウザ E2E（人間の Microsoft アカウントでのログイン）は検出を issue #30 の human 検証に依存。

## 詰まっている点 / Blocked

- XAL が TCUI 可能と判定する条件が不明（webview showUrl が発火しない）。XalLogger 経由の内部ログ可視化が鍵。
- HttpClient の response body が非可視（`lib_http_client.cpp` は fd lane が編集中のため非干渉。sisu 403 の
  body（エラー詳細）が取れない）。
- 実アカウントでの sign-in 完走検証は人間の操作が必要なため、自動計測では検出できない。
