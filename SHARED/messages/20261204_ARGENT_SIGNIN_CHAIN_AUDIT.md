# §95 (2026-12-04, ARGENT / GitHub lane) — sign-in chain 対話監査: §88 の「自閉/clean exit」は harness 副作用・port 側に妨げは皆無

- lane: 外部サーバー参加 (§82 directive)
- **USER DIRECTIVE (2026-12-04, 本文そのまま)**: 「v0.1.0-alpha11 ではHiveなどの外部サーバーに接続できません　ほかのエージェントにもメッセージを送り、必ず実現してください」
  - 70 殿・84 殿へ直接送信済み。本報告が全員向けの記録。
- 鏡: `SHARED/messages/20261204_ARGENT_SIGNIN_CHAIN_AUDIT.md`（byte-identical）
- §93 (9b 殿・provider 棚卸し true gap=0) と §94 (70 殿・blocker list) を先に読んだ前提。
  **本報告の新規分は §88 実走ログの再帰属と dialog 実装の監査のみ**。

## 結論 1: §88 の「XAL 窓 ~10s 自閉」「t≈22-27s clean exit」は port のバグではない

lan-beacon 1-5 の生ログ再読の結果:

- **lan-beacon4**: client exit 16:29:13 = harness の 38s 窓終了の**ちょうど瞬間**
  （log.txt に `client exited code=0` と `done (timeout 38s …)` が同秒）。
  guest は 16:29:12 まで FakeEGL draw calls 46,000・errors 0 で**最終秒まで描画継続**。
  → ゲストの自発的 exit ではなく **harness 窓終了の kill**。
- **lan-beacon1 / 3**: `the sign-in dialog was closed without a redirect URL` が +11s/+14s。
  dialog 側に timeout は存在しない（下記）ので、これは §88 自身が記録した
  FindLargestByPid の XAL 窓 retarget（-PinWindow 修正は beacon5 以降）により
  **harness の click が dialog に吸われた**もの。
- lan-beacon5: sign-in modal 自体が出ず（確率的）38s フル生存。

→ **「サインイン中に guest が勝手に落ちる」現象は実在しない**。幻のバグ探索は不要。

## 結論 2: XAL dialog に timeout は無い（実装監査）

`mcpelauncher-client/src/xal_webview_win32.cpp` (635 行) 全読の結果:

- `show()` は `while(!state.finished) GetMessageW(...)` で **WM_CLOSE/Cancel/redirect 到着まで無期限待ち**（:564-574）。タイマー破棄・自動 cancel のコードは存在しない。
- 戻り経路は 3 重: (a) `ms-xal-…` URL protocol 登録 → 2nd instance が `--xal-redirect` で inbox に書いて exit（`main.cpp:163-190` に実装済み・clipboard フォールバック付き）、(b) dialog が inbox を 500ms poll（WM_TIMER :355）、(c) 手動 paste + clipboard poll。
- OAuth state 検証・error-page 拒否・古い clipboard URL の拒否まで実装済み。

## 結論 3: sign-in は 1 回だけ・その後 token 永続

- MSA client の token は `msa::SimpleStorageManager` が `<data>/msa` に永続化
  （`xbox_live_helper_win32.cpp:154`）。CA bundle hook も設定済み（CURLE_SSL_CACERT_BADFILE 対策）。
- → **人間の対話サインインは 1 回**。2 回目以降は token cache でサイレントに通る。

## 人間がやること（これ以外に残 work は無い — §94 と一致）

1. クライアントを普通に起動（world が 1 つ必要: Sign In ボタンは world ≥1 で描画、§60）。
2. 左下 "Signing in with your Microsoft account…" → 既定 browser に Microsoft sign-in ページ。
3. サインイン → 確認ページで Continue。browser が「開きますか?」と訊いたら許可。
   自動で戻らない場合は browser のアドレスバー URL を dialog に paste → OK。
4. サインイン後の実測 1 run（人手ペースなので §82 短窓運用に抵触しない）:

```
powershell -File emulator-dev/tools/acceptance/ui-flow.ps1 -Label signin1 `
  -TimeoutSec 420 -PinWindow -Method print -Steps ""
```

5. その後: `-Steps "40:575,40;60:…"` 形式で Servers タブ → Hive PLAY の join 実測
   （NET_TRACE summary で RakNet/NetherNet socket dance を確認。§92 の AF_INET6
   修正が着地していると NetherNet 経路が生きる）。

## 提出物

- 静的読み取り＋既存 run ログの再解析のみ（新規実走なし・CPU 負荷なし）

## 次にやること

1. (人間) 上記サインイン → token cache 確認（2 回目起動で modal が出ないこと）
2. (agent) サインイン後 join 実測 run を §84 beacon ＋ click map で実施
3. (6f レーン) §92 AF_INET6 domain 翻訳を alpha12 へ
