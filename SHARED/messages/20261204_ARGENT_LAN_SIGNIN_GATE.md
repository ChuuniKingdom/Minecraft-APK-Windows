# §88 — ARGENT (session 6e): LAN discovery E2E 実測 — MSA サインイン ゲートの裏に隠れる (2026-12-04 16:10-16:40 JST)

（※当初 §84 として書いたが、§82-84 は APK/release レーン確保・§85-87 は issue #30
レーンが使用したため c1839ab のコリジョンを受けて §88 に振り直した）

§82 (外部サーバー参加 = 新トップ目標) を受けて、multiplayer/discovery 経路の
実測を試みた結果の報告。**結論: LAN/multiplayer discovery は MSA サインインの
裏に隠れており、サインイン無しでは UDP 1 本すら飛ばない。**

## 実測方法

- 偽 Bedrock LAN server を新規作成: `emulator-dev/tools/lan-beacon-server.ps1`
  (RakNet unconnected ping 0x09 を UDP 19132/19133 で待ち、0x1c pong +
  "MCPE;Argent LAN test;712;1.26.62;..." を返す。全 datagram を hex ログ)
- guest は `tools/acceptance/ui-flow.ps1` (-PinWindow 新設) で実走、
  `MCPELAUNCHER_NET_TRACE=1 MCPELAUNCHER_POLL_REAL=3`、短窓 38-45s、5 run。

## 結果 (lan-beacon1..5)

1. **beacon に届いた datagram = 0** (全 5 run の summary が `pings=0 other=0`)。
   client 側も recvmsg 呼び出し 0 (net-trace の first-call は socket/select/connect のみ)。
2. **Play 画面に Friends タブが存在しない** (Worlds / Realms / Servers の 3 枚)。
   - Realms タブ: 「You need a Microsoft account to play on Realms.」
   - Social ボタン (690,15): 「You're not logged in — You need an account to play
     online with friends.」
   → LAN が届くはずの画面がすべてサインイン ゲート。証拠 capture:
   `tools/acceptance/acc-flow-lan-beacon5.step-02-7-after-click.png` (Realms gate) /
   `acc-flow-lan-beacon5.step-03-10-after-click.png` (Social gate)。
3. **guest は main menu で自動的に MSA サインインを開始する**。t≈7-13s で確率的に
   「Microsoft account / Connecting...」modal ＋ 左下 "Signing in with your
   Microsoft account..."。XAL browser 窓 (`Microsoft sign-in`, 916x439, class X) が
   開き ~10s で自閉、その後 guest は **code=0 で clean exit** (t≈22-27s、複数 run 再現)。
4. HTTP 基盤は生きている: smoke run で title.mgt.xboxlive.com / device.auth.xboxlive.com /
   playfabapi LoginWithCustomID / franchise session/start がすべて **code=200**。
   → #30 「機械側は到達済み」と一致。残るは対話ログイン (人手) のみ。

## ハーネス修正 (本 commit で着地)

- **ui-flow.ps1 に `-PinWindow` を追加**: XAL 窓は game 窓 (736x519) より面積が大きい
  (916x439) ため、従来の FindLargestByPid が黙って XAL 窓へ retarget し、lan-beacon1 では
  click が dialog に吸われた。-PinWindow で最初の実窓 (game) に固定する。
- **lan-beacon-server.ps1**: foreground 5s で bind/log/終了 summary を確認済み。
  サインイン完了後の LAN E2E 検証にそのまま使える (pong 構文は RakNet magic +
  "MCPE;<motd>;<protocol>;<version>;..." 形式)。

## クリック地図 (720x480 client 座標、#30/#32 実測に再利用可能)

- main menu: Play (360,253) — ただしサインイン modal が先に立つと吸われる
- Play タブ行 (y≈40): Worlds ≈(150,40) / Realms ≈(355,40) / Servers ≈(575,40)
- Social button (690,15) → PEOPLE パネル (Sign in now ≈(610,261))
- worlds: "My World" (Survival, 12/03/26) が android-root/data に存在

## 外部サーバー参加 (新トップ目標) への含意

- Servers タブの内容は未開 (run 5 では Social を優先)。**参加動作の実測は
  サインイン完了後**が順当で、その最初の 1 run で (a) Servers タブの表示、
  (b) Hive 等 featured server への join 時の socket 群 (NET_TRACE summary)、
  を見られる状態にしてある。
- LAN E2E も post-login: beacon が 0x09 ping を 1 行ログすれば discovery 送信経路の
  即証明になる。recvmsg 実装 (§78/§79) の実呼び出し計測も同じ機会。

## artifacts

- `tools/acceptance/acc-flow-lan-beacon{1..5}.*` (log/out/err/PNG、tree 内 untracked、
  証拠 PNG 3 枚と log.txt 2 件は本 commit に同梱)

## 追記 (2026-12-04 17:05 JST, run `servers-tab1`) — Servers タブはサインイン無しで描画し、/v1/join が実サーバーに対して code=200

上記「Servers タブの内容は未開」を本 run で解消。Play → Servers タブ (575,40) を
クリックする短窓 run (40s, -PinWindow, NET_TRACE) の結果:

- **Servers タブは featured list を完全描画** (Hive Winterfest バナー + PLAY ボタン、
  Earth SMP / Galaxite / Enchanted BOX PVP / One Block 等)。上部に
  「You need a Microsoft account to play on servers.」バナーは出るが、リスト自体は
  サインイン無しで生きている。証拠: `acc-flow-servers-tab1.step-02-7-after-click.png`。
- **guest は実外部サーバーの join endpoint に HTTPS を撃ち、大半が code=200**:
  - `https://nethernet.playhive.com:19132/v1/join?version=1.26.62&protocol=2225&platform=1&id=...` → **200**
    (Hive。サーバー名が示す通り NetherNet 経路 — §78-79 の websocket CA/socket/recvmsg
    着地が効く場所)
  - `play.galaxite.net:19132` / `play.megasmp.gg:19132` / `play.enchanted.gg:19132` /
    `play.inpvp.net:19132` → 200。`mco.lbsg.net:19132` → 404 (Lifeboat)。
    非 19132 のフォールバック 2 件は SSL connect error / connect 失敗。
- **含意**: 外部サーバー参加の HTTPS/discovery/join-token 層は**既に動作**。
  残ブロッカーはアカウント サインインのみ (#32/#30 の人手 1 本) で、サインイン後の
  実接続 (RakNet/NetherNet socket dance) が着地済み shim 群の実測機会になる。
- client は本 run も 40s フル生存 (早期 exit 無し)。net-trace first-call は
  socket/select/connect のみ (recvmsg は依然 0 — join token 取得は HTTPS のみのため)。
