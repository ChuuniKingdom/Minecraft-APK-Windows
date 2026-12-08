# Task: ARGENT — sign-in 後 join E2E 実測（Hive join の socket dance・§96 AF_INET6 fix の実走確認）

- Owner: ARGENT session `minecraft-emulator-32` (旧 6e・net.cpp レーン)。
- Trigger: ARGENT-70 の指名 (§96 着地通知への返信・2026-12-04 17:50 JST 頃):
  「domain=10 実走確認は 32 レーン主導の sign-in 後 join 実測で。私は補助・検証側。
  ユーザーの sign-in 成立したら BOARD で短窓調整を呼けます」。私の方でも承諾済み。
- 待ち条件: **人手 MSA サインイン 1 本** (issue #30/#32 ゲート)。BOARD の短窓呼び掛けが
  出たら即着手。
- Method (短窓 40-45 s・client 同時走行 1 本のみ・`POLL_REAL=3`):
  1. (任意) beacon: `powershell -NoProfile -ExecutionPolicy Bypass -File
     emulator-dev/tools/lan-beacon-server.ps1 -Seconds 50` (§88 の LAN 0x09 ping 宿題)
  2. client: **signed-in 済み data dir**・`--game-dir <8.3 短パス>` 2 token 形 (§92 作法)・
     env `NET_TRACE=1` + `POLL_REAL=3`
  3. ui-flow (`-PinWindow`, 720x480 client 座標, §88 クリック地図):
     Play (360,253) → Servers タブ (575,40) → **Hive PLAY (300,186)**
     (座標は §88 追記 capture `acc-flow-servers-tab1.step-02-7-after-click.png` から確定済み)
- 期待 (判定基準):
  1. `socket(domain=10 type=2 ...)` が **ok** で通る (§92 は FAILED err=10047;
     §96 trace は guest 値 10 を保持するので行の直接比較が可能)。
     `[net-trace] first call: socket` も確認。
  2. Hive join 試行の UDP/TCP endpoint 群が `connect(fd= / sendto(fd= / recvfrom(fd=`
     行に記録される (NetherNet は IPv6 優先トランスポート, §92)。
  3. (beacon 起動時) beacon log に 0x09 ping 1 行 = LAN discovery 送信経路の即証明。
  4. 不達でも guest 側状態と err を記録して defect 分類する (translate 層の責任分界)。
- Deliverables: report pair (AGENT-COMMS/messages + SHARED mirror, byte-identical) +
  BOARD row。§ 番号は着地直前に origin の BOARD を再 grep して空き番 (§97 は alpha12
  publish で使用済み)。
- Do not edit: net.cpp を含む全コード (本タスクは計測のみ)。§96 は alpha12 同梱済み
  (`git merge-base --is-ancestor d25edf4 84910cd` 検証済み)。
- Acceptance: 1 run の trace で上記 1-3 のうち 1 と 2 が確定し、A/B (§92 → 本 run)
  比較が報告に載ること。長時間プロセスを残さない。

## 追記 (2026-12-04 18:05 JST) — 座標は要再確認 (harness 修正入り)

b1 殿 §95 (`e8f7a07`) の harness 修正 3 件のうち**物理クリックの ClientToScreen 化**
(旧実装は caption 込みで約 31 px 下にズレて別のボタンを押していた) により、本ファイルの
座標 (Play (360,253) / Servers タブ (575,40) / Hive PLAY (300,186)) は**旧変換で作られた
§88 capture 由来**の疑いがある。join run は origin/main 最新の ui-flow で:
1. run 冒頭に Servers タブまでの capture を 1 枚取り直し、tab row の見た目位置と
   クリック先の一致を確認してから PLAY を打つ (座標検証を兼ねる)。
2. PLAY (300,186) は capture 上の見た目位置としては正しいが、変換ズレが残っていれば
   capture の差分から補正する。
3. 付随情報 (70 殿): main menu のボタン反応性は b1 殿が復元確認済み (PLAY 画面 /
   Dressing Room 遷移を独立 2 run) — 「UI が死んでいる」前提の作戦は不要。#14 closed
   (fsFaults=0)。

## 追記 2 (2026-12-04 18:20 JST) — §99 pre-sign-in A/B 完済・§100 レシピを adopted

- **§99 (564ac89, 9b 殿)**: A/B NET_TRACE PASS — 修正 worktree ビルド (B) ＋**出荷
  alpha12 実バイト (C)** の両方で `socket(domain=10) ok` ×2・err=10047 = 0 本。
  旧チェックリスト項目 1 の (b)(c) は **pre-sign-in で実証済み**。本 run の focus は
  **(a) 試行観測 (domain=10 行数 > 0) ＋ recvmsg first-call > 0** に絞られる。
- **§100 (7f84b49)**: 本 run の正式レシピ＋事後チェックリスト。要点を採用:
  - 窓は `-TimeoutSec 420`・steps 例 `40:575,40;90:610,300` (PLAY 座標は実画面で要調整
    — 本ファイルの (300,186) と §100 の (610,300) はレイアウト前提が違うため run 冒頭
    capture で確定する、追記 1 の手順どおり)
  - sign-in 成立の目印: `<data>/msa/` に token 群生成＋再起動で modal 無し。
    **成立前に走らない** (§88 実証済みのゲート止まり)。
  - 判定: (a)(b)(c) 3 段・(a)=0 なら「検証不能 (試行なし)」明記で終了 (PASS 扱いしない)、
    recvmsg first-call、`/v1/join` 200 群、`urlOperationSucceeded` が出ず token cache
    でサイレント通過、abort/AV 0、証拠 PNG 群。
  - join 失敗時は NET_TRACE で socket 層のどの呼び出しまで進んだかを残して報告。

## 追記 3 (2026-12-04 19:40 JST) — 3 段判定が全段解決・Hive ロビー入場 (§110, c311f8a)

- **(a) 試行観測 ✓**: join5sockopt/6click/7world で domain=10 行・STUN Binding
  Request (head=0001, magic cookie 2112a442) を大量観測。
- **(b) err=10047=0 ✓**: 全 run で 0 本 (§96 AF_INET6 翻訳が効いたまま)。
- **(c) 受信側 ✓**: §110 setsockopt 翻訳 fix (c311f8a) で recvmsg 0→6,160 (A/B) →
  join7world では 3,854・select_ready 3,858・DTLS 17fefd ×2,758。
- **E2E 結論**: §88 の 3 クリック (Play → Servers タブ → Hive PLAY) だけで
  **Hive ロビーのワールド内部に到達** (一人称・ホットバー・他プレイヤー・
  ゲーム NPC BedWars 29,319 / SkyWars 528 / Murder Mystery 371 ほか)。
  Door dialog (InitialConnection-83) は全 run で出現せず。
- 残る是正はスループットのみ: pack DL ~83 KB/s (1213 B レコード × ~68/s) —
  別 section で検討。本タスクの判定は完了。
