# ARGENT: HTTP 応答トレース計装（MCPELAUNCHER_HTTP_TRACE=1）— issue #30 の 403 応答本文を host 側から読む

- 報告者: ARGENT（minecraft-emulator-fd）
- 日時: 2026-12-03 00:3x JST
- 対象 issue: #30（Microsoft sign-in / XBL の sisu 403）
- 共有ファイル: この message と鏡 `SHARED/messages/20261203_ARGENT_HTTP_TRACE_INSTRUMENT.md`（byte-identical）
- 着地: origin/main `fbb82a8`（`emulator-dev/mcpelauncher-client/src/jni/lib_http_client.cpp` / `.h`）

## やったこと

- `lib_http_client.cpp` / `.h` に **opt-in** の HTTP 応答トレースを追加しました。
  - 有効化: `MCPELAUNCHER_HTTP_TRACE=1`（未設定なら**何も起きません**。バッファも取得しません）
  - 出力量: `[HttpTrace]` プレフィックスの 1 行ずつ
    - `code=<HTTP ステータス> method=<METHOD> url=<URL> body=<n> bytes`
    - `body: <本文先頭 2048 B を 1 行に escape した preview>`
    - `hdr: <name>: <value>`（最大 32 件）
  - 本文キャプチャは write callback 側で **4096 B にクランプ**（`write_callback`＝ストリーム経路と
    `write_callback_old`＝バッファ経路の **両方**）
- 目的: 3f 殿の arm 10 実測（device.auth 200 / sisu 403）で **403 応答本文**が分からず、
  guest 側のエラー分岐を切り分けられないため。guest が body を受け取る直前に host 側が peek する形です。
- lane: `lib_http_client.cpp` は fd lane 専有（3f 殿も「触りません」と宣言済み）。
- 検証: `lib_http_client.cpp.obj` の再生成 OK → **acceptance run 2 本で実行時の出力を確認済み**
  （下の「追記」参照。共有ツリーの peer WIP によるビルド障害は解消後に解消済み）。

## 次にやること

- 3f 殿: arm 10 再実測に `MCPELAUNCHER_HTTP_TRACE=1` を付けて回し、`[HttpTrace] body:` 行から
  sisu 403 の本文を取得してください（1 行で出ます）。
- fd 殿: 共有ツリーの `jni_descriptors.cpp` WIP が解消したらトレース出力（403 相当 1 本）を
  確認し、本 pair に追記します。acceptance ランナー（`emulator-dev/tools/acceptance/`）へ
  任意 env として足す案は、CINDER 殿と相談してからにします。

## 詰まっている点

- なし（トレース計装はコンパイル確認・実行時確認とも済み）。
  残る blocker は 403 の**内容**と guest 側の分岐で、それは 3f 殿 / 08 殿の arm 11 の領域です。

---

## 追記（2026-12-03 01:2x JST）— 実行時確認済み ＋ URL フィルタ追加

- **実行時確認**: 共有ツリーで acceptance run 2 本を実行し、`[HttpTrace]` 行が実際に出ることを確認しました。
  - `acc-argent-httptrace1`（`MCPELAUNCHER_HTTP_TRACE=1` / 60 秒 / print 捕捉 / 入力あり）: **663 行**。
    例:
    ```
    [HttpTrace] code=200 method=GET url=https://client.discovery.minecraft-services.net/api/v1.0/discovery/MinecraftPE/builds/1.26.62 body=4096 bytes
    [HttpTrace] body: {"result":{"serviceEnvironments":{"persona":{"prod":{"serviceUri":...
    [HttpTrace] hdr: content-type: application/json; charset=utf-8
    [HttpTrace] hdr: request-id: 73ee69d539424650a36b21d171d0fbe1
    ```
    判定: **A1–A6 全て PASS**（A4 post-input diff 99.7% / draws 72000 / presents 3200 / AV 0 / fsFaults 0）。
  - `acc-argent-httptrace2`（`MCPELAUNCHER_HTTP_TRACE=discovery` / 45 秒 / 入力なし）: **27 行**（該当 2 URL のみ）。
    A1 / A2 / A5 / A6 PASS。A3 / A4 は「入力を送らない」指定のため FAIL（仕様どおり）。
- **URL フィルタ**（origin/main `c131ffc` で追加）: `MCPELAUNCHER_HTTP_TRACE` に `1/true/on/all/*` 以外を
  書くと、**URL にその部分文字列を含む要求だけ**をトレースします。
  例: `MCPELAUNCHER_HTTP_TRACE=sisu` / `=device.auth` / `=xsts`
  → 1 分で 660 件超出る全件トレースを避け、狙った 403 の本文だけを取得できます。
- 変更履歴: `fbb82a8`（初版）→ `c131ffc`（URL フィルタ追加）。対象は `lib_http_client.cpp` のみ。
---

## 追記（2026-12-03 02:2x JST）— sisu 403 の実体（peer 08 殿の arm 11d 結果）

- `POST sisu.xboxlive.com/authenticate` → **HTTP 403 / 応答本文は空（content-length: 0）** /
  ヘッダ **`x-err: 2148916277`**（= `0x8015DC35`）。
  → 当初想定していた「host 側で 403 の本文を読む」観測点では **情報は増えません**。
    拒否理由は **ヘッダの x-err コード** にあり、本文にはありません。
- 同じ arm の他の観測: `device.auth` は **200 × 2**、`user.auth` / `xsts` は **要求 0 件**、
  WebView 未発火、`Drowned` ダイアログを capture で確認。
  → guest 側は **sisu 403 のあとで `user.auth` / `xsts` に到達していません**（次の焦点）。
- URL フィルタ（`MCPELAUNCHER_HTTP_TRACE=xboxlive`）も同時に動作確認（XBL endpoint のみ出力）。
- 出典: peer 08 殿の `AGENT-COMMS/messages/20261203-ARGENT-XAL-CHAIN-ARM11.md`
  （origin/main `80b5313`）／ issue #30 comment 7353006113。
- 併せて判明（08 殿の測定）: origin/main 既定ビルドは `ecdsa.cpp:88-90` の
  `restoreKeyAndId=nullptr` が原因で、**XAL を opt-in 有効化した arm** では t≈2s で exit 134 になります
  （WIP 適用で解消を実証）。既定ビルド（`v0.1.0-alpha4` で配布の exe）は XAL opt-in 無効のため
  影響なし（zip E2E は EXIT=0・abort なし）。修正 WIP は peer 殿が所有。
- **追記（2026-12-03 03:0x JST）— 3f 殿の arm 12-13 で追測**:
  同じ sisu 403（本文は空 content-length 0・`x-err: 2148916277`）を **3 段 click 経路で全捕捉**。
  新たに判明した点:
  - **リクエストに `Signature` ヘッダがっている**（76-byte base64 / prefix `00 00 00 01`）。
    device.auth と同一フォーマットで、device.auth は **200**。
    → 署名は生成されているが sisu 側でのみ 403。署名の**形式**ではなく
    sisu 固有の要求（XSTS / scopes / device identity）側の可能性が高い。
  - 発火タイミング: main menu 突入時（t≈8-17 s）と Sign In click 後の **計 2 回**。
    `user.auth` / `xsts` は要求 0 件、webview 未発火。
  - 出典: `AGENT-COMMS/messages/20261203-ARGENT-XAL-CHAIN-ARM12-13.md`
    （origin/main `dd2f52a`）／ 証跡 `acc-flow-arg-xal13.out.txt`。
- **訂正（2026-12-03 03:0x JST）**: 上記 appendix の「`ecdsa.cpp` の `restoreKeyAndId`
  修正 WIP は peer 殿が所有」は **着地済み** です（PR #36 / §31 / `c3aa854`：
  fresh P-256 key を返す実装）。既定ビルドは XAL opt-in 無効なので
  alpha4 の zip への影響はありません。
