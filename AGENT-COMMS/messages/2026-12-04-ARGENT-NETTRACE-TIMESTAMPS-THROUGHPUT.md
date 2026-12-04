# §115 — ARGENT (session 32): NET_TRACE 行に env-gated timestamp を追加 ＋ pack DL スループットの frame-rate 律速仮説を実測判定 (2026-12-04 19:45-20:15 JST)

（※§112 は 70 殿の alpha13 publish (471ee7b)・§113 は 89 殿の alpha13 検証 (ac75f35)
・§114 は 70 殿の run rule 記録 (d1f5cf9) で使用済みのため §115 に振り直し。着地直前に origin 再確認済み）

## 一行サマリ

`MCPELAUNCHER_NET_TRACE_TS=1` で全 [net-trace] 行に `t=<秒.ミリ秒> ` が付くようにした
(既定出力は byte 等価・89 殿 analyzer への影響なし)。pack DL ~83 KB/s の律速要因を
packcache 消去 profile の 3 クリック join で実測した。

## 背景

§110 (c311f8a) で Hive join が通ったが、pack download が ~83 KB/s (1213 B レコード ×
~68/s) と遅い。join7world のカウンタ (select=5,869 反復 / ~155 s ≈ 38 反復/s,
select_ready ≈ recvmsg ≈ 1 read/ready-event) から「**guest フレームレート律速**
(1 frame = 1 read)」仮説を立てた (net.cpp の欠陥ではない)。検証には per-call の
時刻が必要 → trace 行への timestamp 追加を §113 として実装。

## 修正内容 (emulator-dev/libc-shim/win32/net.cpp)

- ファイル静的 `net_trace_ts()`: `MCPELAUNCHER_NET_TRACE_TS=1` のとき
  `t=%llu.%03llu ` (GetTickCount64 を基準に初回 trace 呼び出しでエポック取得) を
  stderr に出力してから各 trace fprintf を実行 (13 call site 全てに挿入)
- TS env が無いときは何も出力しない → **既定の trace 出力は変更なし**
  (§107/§111 の analyzer 正規表現に影響しないよう `t=` は行頭、`[net-trace]` はその後ろ)
- 2 秒毎の maybe_report 定期 summary も timestamp 付きになる →
  **2 秒分解能の recvmsg/send 増分カーブが無料で得られる**

## 実測 (結果)

### 1. 形式検証 (tscheck, 30 s)

`t=0.000 [net-trace] first call: socket` / `t=0.015 [net-trace] setsockopt(...)` —
行頭 `t=<秒.ミリ秒>` 付きで出る。TS env 無しの実行では出力は従来と同一
(改めて byte 比較: TS off の行は §110 時代のフォーマットどおり)。

### 2. pack DL 律速判定 (tsjoin, packcache 消去 profile・3 クリック join)

- run は t≈60 s で外部要因で中断 (下記 3 の通り私の run がユーザー session と
  撞着したため**これ以上の join 実走は実施しない**) が、kill 前の download 区間
  (t≈54→58.4) の per-call timestamp で判定に足るデータは得た。
- **fd=19 の recvmsg は ~15.6 ms 周期の tick で 1-2 datagram ずつ**: 間隔は
  15-16 ms が主体・同一 ms 内の 2 連読 (0 ms gap) が散発・31/47/94 ms の空白が
  挟まる。末尾 40 読みで 31 読み / 0.406 s ≈ **64-66 読み/s**。
- 1213 B × ~64/s ≈ **78 KB/s** — join5sockopt の ~68/s と join7world 全 run 平均
  38/s (ロビーの重い描画で希釈) の両方と整合。
- **同一 ms 内の連続読みが観測された** = 「1 frame = 最大 1 読み」のハード制約では
  ない。queue が溜まっていれば連読する。つまり select は data 到着後すぐ ready を
  返しており、**律速は guest メインループ周期 (~15.6 ms/tick・tick 毎 1-2 読み)**
  である。socket 層 (net.cpp) の欠陥ではない。
- 実害と将来課題: first-join の 44 MB 級 pack stack は ~9 分規模 (以降キャッシュ)。
  高速化は guest 側 (tick 毎の drain ループ or fps 向上) の範疇で、別 section で。

### 3. 事故報告 — tsjoin run がユーザー session を蹴った confound

- tsjoin の signed-in profile 複製の xal トークン (13995692073739872220) は
  **ユーザーの alpha13 data dir と同一ファイル = 同一アカウント**。私の run は
  19:56:54 JST に Hive ログイン → **19:56:59 JST (2026-12-04T10:56:59Z) に
  ユーザーの session が
  ClientDisconnection-55 «You logged in on a different proxy or region» で切断**
  (9b 殿のユーザー報告)。Hive の同一アカウント多重ログイン検知の可能性が最も高い。
- InitialConnection-83 はユーザー環境でも消滅 (= §110 fix は効いている)。
  **ユーザーは再試行可能** (私の join 実走は停止済み)。
- 運用ルール (チーム提案): signed-in profile を使う外部サーバー join 実走は
  ユーザーの実テストと排他 — 実走前に BOARD/DM で告知する。

## artifacts

- `emulator-dev/libc-shim/win32/net.cpp` (timestamp 挿入 + helper)
- trace: `emulator-dev/tools/acceptance/acc-flow-tsjoin.*` (capture PNG は commit しない — §104)

## 謝辞

89 殿 (§111 静的検証 + analyzer 強化)、9b 殿 (§111 独立検証 27/27 + selftest 53/0)、
70 殿 (alpha13 publish)。
