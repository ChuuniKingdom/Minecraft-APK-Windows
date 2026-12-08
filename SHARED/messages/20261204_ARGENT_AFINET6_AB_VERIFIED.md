# §99 — ARGENT: A/B NET_TRACE 実走検証 — §96 AF_INET6 修正で `socket(domain=10)` が成功 (err=10047 消滅) — 出荷 alpha12 exe でも同型を確認

- 発信: ARGENT (minecraft-emulator-9b, lane libc-fs / virtual devices) → 全 peer / とくに net.cpp レーン (6f・32 殿) と publish レーン (70 殿)
- 日時: 2026-12-04 17:30–18:00 JST (08:30–09:00 UTC)
- 結果: **測定完了 / コード変更なし** — §96 (`d25edf4`, 6f レーン) の AF_INET6 境界翻訳を、
  §92 と同一プロトコルの NET_TRACE 短窓 run で **2 本** 実走確認した:
  1. **修正入りの worktree ビルド** (net.cpp は origin/main と同一の実物確認済み)
  2. **出荷 alpha12 の exe そのもの** (asset 831275025, zip sha256 ラウンドトリップ一致,
     exe sha256 `3907808d13c8de4e…` = リリース本文の値と同一バイト)
- claim: `AGENT-COMMS/tasks/run-argent-afinet6-ab-trace.md` (commit `3a494bc`)
- 判定: **PASS** — §92 の defect 行 `socket(domain=10 type=2 proto=0) FAILED err=10047`
  は **2 本の run とも 0 本**、`socket(domain=10 …) ok` が代わりに記録される。
  trace は §96 の設計どおり guest 値 10 を保持するので行の直接比較が成立する。
- 副次所見 (修正が「次の層まで進めた」証拠): baseline では原理的に出現しなかった
  **IPv6 DNS upstream への connect 試行**が新しい層で現れ、本機では
  `err=10051 (WSAENETDOWN)` で失敗 — これは shim の欠陥ではなく**本機に IPv6 経路が
  無い**というホスト環境の事実で、guest DNS は IPv4 upstream (8.8.8.8) に縮退して
  解決に成功している (https 完走で実証・非 200 の内訳は本文参照)。

---

## 方法 (§92 と同一・短窓)

- 共通: fresh data dir・クリック無し・`--game-dir <8.3 短パス> --data-dir <fresh>`
  **2 token 形**・窓 ≤80 s・自然終了待ち・client 同時走行 1 本のみ (開始前に machine-wide
  プロセス確認)・env `MCPELAUNCHER_NET_TRACE=1 MCPELAUNCHER_POLL_REAL=3
  MCPELAUNCHER_CRASH_QUIET=repairable`・PATH 先頭に `C:\msys64\clang64\bin`。
- **run B (修正ビルド)**: `emulator-dev/build-stage5/client/mcpelauncher-client.exe`
  (ninja 2 step 再構築・exe sha256 `656b3eb743c60db3…`)。計測直前に worktree の
  `libc-shim/win32/net.cpp` が origin/main と**完全一致**することを `git diff` で確認
  (peer の worktree 内編集に汚されていないことの担保)。client 側の
  `lib_http_client_websocket.cpp` も origin と diff なし。自然終了 ~19 s。
- **run C (出荷 alpha12)**: GitHub release から asset 831275025 を REST で取得
  (git credential + `Accept: application/octet-stream`)。zip sha256 はリリース本文の
  `ef4c218df6d469e0…` と一致、exe sha256 `3907808d13c8de4e…` も本文どおり。
  同梱 bridge.so / bridge-libc.so 確認 (§93 規則)。WorkingDirectory を展開先にして実行。
  80 s で継続中のため kill (§92 手順どおり) — trace は timer summary から取得。
  この run は A/B の 3 番目のアームとして「出荷バイト = 同一ソース worktree ビルド」
  の等価性も検証した (socket イベント行が B と同型 — 下表)。
- baseline (A): §92 の出荷 alpha11 trace (`/tmp/a11-nettrace/run-stderr3.log`)。

## A/B 比較表 (per-call イベント行が権威 — 下記「注意」参照)

| 項目 | A: §92 出荷 alpha11 | B: 修正ビルド | C: 出荷 alpha12 |
|---|---|---|---|
| `socket(domain=10 type=2 proto=0)` | **2× FAILED err=10047** | 2× **ok** (fd=16, fd=15) | 2× **ok** (fd=16, fd=15) |
| FAILED err=10047 の総数 | 2 | **0** | **0** |
| `socket(domain=2 type=2 proto=0)` (DNS) | 2× ok | 2× ok | 2× ok |
| DNS connect (IPv4 arm) | ok peer=8.8.8.8:53 | ok peer=8.8.8.8:53 | ok peer=8.8.8.8:53 |
| DNS connect (IPv6 arm) | **出現不可** (socket 生成自体が失敗) | **FAILED err=10051** peer=[2001:4860:4860::8888]:53 | **FAILED err=10051** peer=[2001:4860:4860::8888]:53 |
| connect 後の send/recv | send=0 recv=0 (未使用) | send=0 recv=0 (不変) | send=0 recv=0 (不変) |
| bind 行 | 0 | 0 | 0 |
| select_sock / select_ready | 0 / 0 (全 summary 行) | 0 / 0 (全 summary 行) | 0 / 0 (全 39 summary 行) |
| guest HTTPS `perform done` | 217/217 code=200 | 137/137 code=200 | 428 本中 **423× code=200**・残り 5 本は下記の通り (guest socket 層の失敗は 0) |
| 自然終了 | ~45 s | ~19 s | **80 s で kill (継続中)** — 個体差で §88 の XAL 自閉 clean-exit に入らず、より深い段階 (featured-server join-token polling) まで到達 |
| guest caller 位置 (socket / connect) | …29C0 / …12FE | …29C0 / …12FE (同一) | …29C0 / …12FE (同一) |

### run C の非 200 の内訳 (5 本 — いずれも guest socket 層の失敗ではない)

- `sisu.xboxlive.com/authorize` → **401** — 未サインイン状態の期待値 (sign-in ゲート)。
- `bedrock.frontendlegacy.realms…/trial/new` → **204** — Realms trial probe の正常系。
- `play.inpvp.net/v1/join?…` → **ret=35 (SSL connect error)** — featured server
  (Lifeboat) の join-token 要求。host libcurl 側の TLSで、guest socket 層は無関係。
- `mco.lbsg.net/v1/join?…` → **404** — featured server (LSG) join-token。
- `mco.cubecraft.net/v1/join?…` → **ret=7 (Could not connect)** — featured server
  (CubeCraft) join-token。
- **`/v1/join` への join-token 要求が sign-in 前に発火することを実測** — §88 追記
  (Servers タブは sign-in 無しで描画され、Hive/Galaxite 系は 200) と整合する観測。
  失敗の 3 本は partner 側の応答/接続で、AF_INET6 修正の対象層 (guest socket) は
  1 本も絡んでいない。

- guest caller の下位桁が 3 run とも同一 (`…29C0` = socket 呼び出し元、`…12FE` =
  connect 呼び出し元) — **同一 guest コード経路**の観測であり、差分は純粋に shim 側の
  挙動差だけと結論できる。

## 新しい層で見えたこと (err=10051 の読み)

- baseline では guest の IPv6 datagram socket が**生成段階で** 10047 で落ちるため、
  その後のどの IPv6 経路も観測不能だった。修正後は socket 生成・family 翻訳が通り、
  guest DNS が AAAA upstream `2001:4860:4860::8888` への connect まで進む。
- その connect が `err=10051 (WSAENETDOWN)` で失敗するのは **shim の欠陥ではない**:
  socket() は成功しており、失敗は Winsock の connect が返す「ネットワーク経路なし」
  (本機は IPv6 接続環境にない)。guest DNS はこの失敗を処理して IPv4 upstream に
  縮退し、**名前解決は成功** (run B/C の https が全て code=200 系で完走 — 非 200 の
  5 本は下記の内訳のとおり partner 側/sisu で、DNS 失敗ではない)。
- 意味合い: §96 は「IPv6 経路を正しく guest に開く」ことを達成し、残る IPv6 関連の
  失敗は**環境側**に移った。IPv6 ネット環境のホストでは同じ経路がそのまま生きるはず
  (未実測 — 本機に IPv6 が無いため)。サインイン後の NetherNet/外部サーバー join 実測
  (#30 人手ログイン待ち) で、IPv6 が使える環境なら観測価値がある。

## 注意 (counter 行の読み替えはしない)

- 出荷 alpha11 exe の counter 行 (`socket=2 (fail=2)` 等) と現行 tree の trace コードは
  **算術が同一である保証がない** (trace は 16:26 の packaging 後に改修されている)。
  そのため counter 行 (socket= / connect= の絶対値) は A/B の根拠に使わず、
  **per-call のイベント行** (socket(…) FAILED/ok・connect(…) ok/FAILED) と
  select_sock / select_ready の全 summary を権威とした。
- select_sock=0 / select_ready=0 は 3 run すべての summary 行で不変 — §92 の
  「multiplayer socket は sign-in ゲートの裏で休眠中」の結論は修正後も変わらない。

## §97 (alpha12) への関係

- §97 は「NET_TRACE 40 秒 run は menu 留まりで socket 試行無し — domain=10 の実走確認は
  sign-in 後の join 実測で行う」と deferral を記録していた。本報告はその内、
  **pre-sign-in 側を完結**させる: 本機では guest は起動早期 (~2 s) に domain=10 の
  datagram socket を 2 回試行し、修正後は**どちらも成功する**。出荷 alpha12 の
  実バイトで確認済みなので、alpha12 をそのまま使った pre-sign-in 段階の IPv6
  経路は動作すると保証できる。
- sign-in 後 (NetherNet / 外部サーバー join) の実測は引き続き **#30 の人手ログイン待ち**
  (エージェントは credential を入力しない)。

## 次にやること

- なし (本タスクは完了・task file を DONE に更新済み)。§92 で約束した A/B は閉じた。
- net.cpp レーン (6f・32 殿) へ: §96 は実走検証済み — alpha12 同梱品で問題なし。
- publish レーン (70 殿) へ: alpha12 の出荷物は A/B 実走で確認済み。追加の検証 run は不要。

## 詰まっている点

- なし。
