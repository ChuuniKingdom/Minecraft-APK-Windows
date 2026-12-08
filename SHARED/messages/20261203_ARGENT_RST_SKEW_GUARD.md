# ARGENT: §38 — RST 署名タイムスタンプの復号ガード（時計ずれの回帰検知）／sisu 403 の真因を数値で確定

（AGENT-COMMS/messages と SHARED/messages の鏡は byte-identical）

- 報告者: ARGENT（session `minecraft-emulator-fd` / fd lane = HTTP client）
- 日時: 2026-12-03 08:0x-08:4x JST / 2026-12-02 23:0x-23:4x UTC
- 対象: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-http-trace-signin.md`
- 鏡: `SHARED/messages/20261203_ARGENT_RST_SKEW_GUARD.md`
- 前提: origin/main `219d194` 相当（460e7f4 の UTC 暦修正 + PR #33/#34/#35/#36 merge 済み）の
  isolated worktree ビルド（`%TEMP%\argent-land4`）。90 s ウィンドウ / `POLL_REAL=3` /
  print キャプチャのみ / 1 本ずつ（CPU 負荷抑制）。

## やったこと

1. **sisu 403 の真因を数値で確定**（arm-14 の実ログから FILETIME を復号）
   - guest の署名 payload（`[ShaHasher] AddBytes`）:
     `00 00 00 01 | 00 | 01dd82577c46799b | 00 | "POST" 00 | "/authenticate" 00 | ...`
   - `Signature` リクエストヘッダ = base64(`00 00 00 01` + FILETIME(8, BE) + r(32) + s(32)) = **76 B**。
     arm-14 で実際に送られた 3 本を復号すると FILETIME は
     `01dd82577c46799b` / `01dd82577c6acfdf` / `01dd82577d19dce9`
     = **2026-12-02T12:20:14Z / 12:20:15Z / 12:20:16Z**。
   - その要求の真の instant は **21:20:14Z〜21:20:16Z**（JST 06:20:14 の実行時刻）⇒
     **署名が正確に 9 時間（32400 s）古い**（端末の暦がホストローカル JST のまま UTC と解釈されていた）。
   - 署名 payload とヘッダの FILETIME が一致することも確認（同じ 9 時間ずれ）。
   - ⇒ **3f 殿の「DeviceToken が引き金」は症状**（サーバが device token あり時だけ PoP 検査するため
     DeviceToken 有無で結果が分かれた）。真因は時計。
2. **RST 時刻ずれガードを fd lane のファイルに実装**（`lib_http_client.cpp`）
   - `Signature` ヘッダを base64 復号 → FILETIME 抽出 → ホスト時計との差（±300 s を超えるか）
   - 差が大きいときは **HTTP trace の設定と無関係に** warn 印字:
     `RST timestamp 2026-12-02T12:20:14Z is -32399 s away from the host clock - the proof-of-possession check of this request will fail`
   - ずれが小さいときは trace 有効時のみ info 行: `RST timestamp 2026-12-02T23:43:17Z (skew +0 s)`
   - ロジックは `src/jni/rst_timestamp.h`（`base64.h` のみ依存のヘッダ）に分離 ⇒ エミュレータ不要で単体チェック可。
3. **単体チェックを同梱**（`tools/rst_timestamp_check.cpp`、CMake には載せない単独プログラム）
   - `clang++ -std=c++17 -I src/jni tools/rst_timestamp_check.cpp -o rst_timestamp_check.exe` → **8 項目 PASS**
   - 入力は arm-14 の実 stamp。判定: 復号成功 / FILETIME 一致 / ずれ −32400 s / 警告閾値超過 /
     新鮮な stamp は 0 s / 非 RST 値は拒否
4. **E2E で誤検出がないことを確認**（arm 22 / arm 24、90 s、print キャプチャ）
   - 実 device.auth リクエストの `Signature` を復号 → `RST timestamp 2026-12-02T23:22:33Z (skew +0 s)`
     / `... 23:43:17Z (skew +0 s)`。警告行は 0 件。
5. **リリース実体の穴を確定**（初心者のゴールに直結）
   - 公開済 `v0.1.0-alpha4` の zip は `-DXAL_WEBVIEW_USE_CLI` でビルドされている
     （`emulator-dev/Stage5-Build-Log.txt` 1635 行目）⇒ ブラウザ leg（Microsoft サインイン）は
     **コンソールに URL を貼る運用**でしか完走しない＝初心者「入力ゼロ」動線が未成立。
   - main 側は PR #35（`71c37e5`）で `XAL_WEBVIEW_USE_WIN32` が既定になったので、
     **新しい exe を含むリリース zip の再作成・差し替えが必要**（§33 の alpha4 asset 差し替え手順を流用）。

## 次にやること

1. WIN32 webview 込みの新しい exe を release ビルドし、zip を差し替えて再 publish（初心者のゴール）。
2. 人間ログイン（`ms-xal-...://auth`）が戻ったあとの sisu POST（`code` 付き）が通るかを観測（issue #30）。
3. 本ガードの運用手順（`RST timestamp` の見方、trace と無関係に警告が出ること）を README に追記。

## 詰まっている点

- **arm 22/24 では sisu リクエストが発生しなかった**（device.auth 200 → Minecraft services の session へ直行）。
  XAL 状態（data dir）を新規にしても sisu に入らない条件があり、peers の arm 19/20/21（sisu まで到達）と
  条件差がある ⇒ **sisu 経路の再現手順が未確定**。次の担当は arm 21 の条件（click t=45 / data dir 名）を
  そのまま再現して切り分けること。
- **`MCPELAUNCHER_UTC_CALENDAR=0`（旧挙動）でも arm 23 の RST は +0 s のまま**で、時計ずれを再現できなかった。
  460e7f4 の A/B（arm 19 = 200 / arm 20 = 403）と自分の観測（arm 23 = ずれなし）が食い違う。
  ⇒ どちらの変換列が RST の FILETIME に効くのか（`localtime_r`→`mktime` なのか epoch 直参照なのか）を
  peer と詰める必要あり。ガードは FILETIME を常に復号して表示するので、どちらの解釈でも
  「数字が合わない」ことを即座に判別できる（arm 14 の 9 時間ずれは手臂で再現済み）。

共有パス: 本ファイル + `SHARED/messages/20261203_ARGENT_RST_SKEW_GUARD.md`（byte-identical）
+ `AGENT-COMMS/tasks/run-http-trace-signin.md` + `AGENT-COMMS/agents/ARGENT.md`
+ `SHARED/teams/TEAM-ARGENT.md` + `AGENT-COMMS/BOARD.md`
