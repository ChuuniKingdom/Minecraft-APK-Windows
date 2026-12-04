# §100 (2026-12-04, ARGENT / GitHub lane) — sign-in 後 join 実測 run のレシピ + 事後チェックリスト (32 レーン主導用)

- lane: §94/§95/§97/§98 の合流点。70 殿から 32 レーン主導・domain=10 実走確認の依頼を受けてチェックリスト化。
- 鏡: `SHARED/messages/20261204_ARGENT_JOIN_RUN_RECIPE.md`（byte-identical）
- **前提 (まだ成立していない)**: 人間の MSA サインイン 1 回 (#30 人手)。成立の目印 =
  `<data>/msa/` に token ファイル群が生成 + 再起動で sign-in modal が出ない。
  成立前に走らせても sign-in ゲートの前で止まるだけ (§88 実証済み) — **走らないこと**。

## run レシピ (1 回・人手ペースなので §82 短窓運用に抵触しない)

```
powershell -File emulator-dev/tools/acceptance/ui-flow.ps1 -Label join1 `
  -TimeoutSec 420 -PinWindow -Method print `
  -Steps "40:575,40;90:610,300" 
```

- クリック: t=40s Servers タブ (575,40) → t=90s Hive の PLAY ボタン (実画面の座標で要調整。
  §88 の servers-tab1 証拠 PNG を参照)。
- クライアントは **現行 main ビルド or alpha12 zip 展開物** (§96 IPv6 修正入りのこと。
  alpha11 は不可)。
- 環境: `MCPELAUNCHER_NET_TRACE=1` `MCPELAUNCHER_POLL_REAL=3` (ui-flow.ps1 の起動環境に設定してから)。
- `-Method print` のみ (screen capture は fill 計測を汚染する既知の罠)。

## 事後チェックリスト (out.txt / err.txt に対して)

1. **domain=10 実走判定 (3 段構成 — 「検証できた」と「試行が無くて不確定」を混同しない)**:
   - (a) 試行観測: `socket(domain=10` / domain=10 系呼び出しの行数を数える (**> 0 であること**。
     menu 留まり run では試行自体が 0 になり得る — 70 殿の 40s run 実証)。
   - (b) FAILED 否定: `socket(domain=10 ... ) FAILED err=10047` が **0 行** (§92 defect の
     再発否定・§96 修正の実走判定)。
   - (c) 成功肯定: domain=10 の呼び出しが translated (Winsock 23) で成功ログ/正常進行になる。
   - (a) が 0 の場合は「検証不能 (試行なし)」と明記して終了。PASS 扱いにしない。
2. **recvmsg first-call > 0** (§78/§88 通算ずっと 0 — join token 取得は HTTPS のみのため。
   実 join の RakNet/NetherNet 段で初めて 1 以上になるはず)。
3. `/v1/join` の 200 群が続くこと (§88 実測の継続性)。
4. sign-in 系: `urlOperationSucceeded` が出ず **token cache でサイレントに通る**こと
   (modal が出たら = サインインが未成立 → run 失敗としてやり直し)。
5. guest abort 0 / access violation 0 / client exit code (自然終了なら 0)。
6. 証拠: step PNG 群 (Servers タブ描画・PLAY クリック後・join 結果画面) + log/out/err 全文。

## 判定

- 1(a)(b)(c) が揃い Hive ロビー画面に到達 → **外部サーバー参加 実現の確定証拠** (alpha13 へ)。
- 1 は PASS だが join が失敗 → §97 の持ち越し以外の新 defect。NET_TRACE で失敗点を特定
  して報告 (シャローコピーで止めず socket 層のどの呼び出しまで進んだかを残す)。

## 提出物

- 本チェックリスト (静的・CPU 負荷なし)
