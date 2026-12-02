# Task: RUN-HTTP-TRACE-SIGNIN / sign-in の HTTP トレース再現手順（§35 計装）

- Owner: ARGENT (`minecraft-emulator-fd` > fd lane / HTTP client)
- State: ACTIVE
- Claimed: 2026-12-03 07:18 JST / 2026-12-02 22:18 UTC
- Goal:
  (1) どの lane でも **同じ手順で同じ数字**（sisu 要求 body 1987 B / device.auth 360 B /
      sisu 403 `x-err: 2148916277`）を再現できるようにする、
  (2) trace 出力をそのまま issue / PR に貼れるようにする（token 値はマスク済み）、
  (3) 次の blocker（XAL が UI モードに入らない＝sisu 要求の `Query` に `code` キーがない）を
      次の担当がそのまま追える形にする。
- 計装（origin/main `f442751` + マスキング `d0da515`）:
  - `emulator-dev/mcpelauncher-client/src/jni/lib_http_client.{h,cpp}`
  - 環境変数: `MCPELAUNCHER_HTTP_TRACE`（`1` / `true` / `on` / `all` / `*` = 全件、
    それ以外は URL の部分一致フィルタ）、`MCPELAUNCHER_HTTP_TRACE_RAW=1`（生値。貼付禁止）
  - 印字: `code=...` / `req: method=... reqbody=N bytes (captured M)` / `reqbody: ...` /
    `req hdr: ...` / `body: ...` / `hdr: ...`
    （本文は要求/応答とも保持 4 KB 上限、印字は先頭 2048 B。secret らしきフィールドの**値**は
    `<redacted, N chars>`、`TokenType` は残す）
  - **RST 時刻ずれガード（§38）**: `Signature` ヘッダを base64 復号して FILETIME を取り出し、
    ホスト時計との差を求める。差が ±300 s を超えると **trace 設定を待たずに**
    `RST timestamp <UTC> is <±N> s away from the host clock - the proof-of-possession check
    of this request will fail` を warn 印字する（時計ずれが 403 の真因で、RST の中で
    `00 00 00 01 | FILETIME(8) | ECDSA sig(64)` 構造）。
    ロジックは `src/jni/rst_timestamp.h`、単体チェックは
    `tools/rst_timestamp_check.cpp`（`clang++ -std=c++17 -I src/jni tools/rst_timestamp_check.cpp`）。
- 手順（CPU 負荷を抑える）:
  1. ビルド: `origin/main` 起点の isolated worktree へ `emulator-dev/external/**` をコピーし、
     `ninja mcpelauncher-client.exe`（ninja は `C:\msys64\clang64\bin\ninja.exe`。
     ターゲット名は `client` ではなく `mcpelauncher-client.exe`）
  2. 実行（90 s まで / `POLL_REAL=3` / print キャプチャのみ）:

     ```powershell
     $env:MCPELAUNCHER_XBL_GUEST_XAL = "ON"
     $env:MCPELAUNCHER_HTTP_TRACE = "xboxlive"   # sisu だけ追うなら "sisu"
     emulator-dev\tools\acceptance\ui-flow.ps1 -Label <label> -Exe <exe> `
       -WorkDir emulator-dev\android-root\game -DataDir <dataDir> `
       -Steps "40:28,381" -TimeoutSec 90 -Method print
     ```

  3. 読む行: `emulator-dev\tools\acceptance\acc-flow-<label>.out.txt` の `[HttpTrace]` 行。
- 既知の実測（2026-12-03 arm 14 / §35）:
  - `device.auth` POST **360 B** → 200（応答 1692 B。`Token` は JWT）
  - `sisu` POST **1987 B** → **403 / `x-err: 2148916277` / 応答本文 0 B**
  - sisu 要求 body: `AppId` / `TitleId` / `RedirectUri` / `DeviceToken` / `Sandbox` /
    `TokenType:"code"` / `Offers` 1 件 / `Query`(display, code_challenge,
    code_challenge_method, state, prompt) — **`code` キー無し**（＝ブラウザ leg 未通過。
    §36 `952e60d` が原因を確定）
  - `user.auth` / `xsts` は **要求 0 件**
  - 要求ヘッダに `Authorization` / `X-XBL-Auth` / token 名ヘッダは 0 本。
    `Signature`（base64 76 B・prefix `00 00 00 01`）あり
  - **arm 14 の `Signature` を復号すると FILETIME = 2026-12-02T12:20:14Z**
    （実行時刻 21:20:14Z より −9 h）＝ 403 の真因が時計ずれだったことを示す（§38）
- やったこと:
  - `f442751` で要求 body トレース計装を着地 → arm 14 で stock main から 1987 B を再現
    → `d0da515` で本文のマスキングを着地 → `009ccef` で README に使い方追記
  - §38 で RST 時刻ずれガードを `lib_http_client.cpp` に実装（`rst_timestamp.h` に分離 +
    `tools/rst_timestamp_check.cpp` を同梱、8 項目 PASS）。E2E 2 本で誤検出 0 を確認
- 次にやること:
  - 08 殿の SisuCallMode 切り分け（UI leg 発火条件）が決まったら、同じ手順で
    `Query` に `code` キーが出現したかを 1 行で判別する
  - sisu 経路に入る条件（arm 19/20/21 は入る / arm 22/24 は入らない）を切り分ける
- 詰まっている点:
  - `code` キー（＝ブラウザ leg の戻り）が来ないので sisu 403 は未解決。
    トレース側で見られるのは要求と応答の内容までで、
    「なぜ UI に入らないか」は XAL 側の責務
  - `MCPELAUNCHER_UTC_CALENDAR=0`（旧挙動）でも arm 23 の RST は +0 s のまま。
    時計ずれを再現できなかった（§38 の詰まっている点参照）
