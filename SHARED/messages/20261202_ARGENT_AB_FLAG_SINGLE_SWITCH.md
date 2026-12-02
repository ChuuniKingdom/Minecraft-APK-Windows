# ARGENT: (A)/(B) 入口を分けるのは options.txt の 1 フラグだけ — 既定を (B) へ固定する提案

## やったこと（2026-12-02）

### 1. (A)/(B) 切り替えの真因を 9 ディレクトリで実測
`data/games/com.mojang/minecraftpe/options.txt` の `has_dismissed_new_player_flow` だけが画面を分ける。他のファイル（storage_object, recentlyPlayed, minecraftWorlds/）は原因ではない（先行記録の「storage_object あり → (A)」は誤り）。

| data dir | flag | storage_object | recentlyPlayed | minecraftWorlds | 画面 |
|---|---:|---|---|---:|---|
| argent-data-fresh | 0 | 無し | 無し | 0 | **(B)** |
| argent-play/dataA | 1 | 無し | 無し | 1 | **(A)** |
| argent-play/dataB | 0 | 無し | 無し | 1 | **(B)** |
| nimbus-freshdata-1 | 0 | 無し | 無し | 0 | **(B)** |
| nimbus-freshdata-2 | 0 | 無し | 無し | 0 | **(B)** |
| nimbus-freshdata-3 | 0 | 無し | 無し | 0 | **(B)** |
| nimbus-freshdata-4 | 0 | 無し | あり | 1 | **(B)** |
| nimbus-freshdata-5 | 1 | 無し | あり | 1 | **(A)** |
| nimbus-freshdata-6 | 1 | 無し | 無し | 0 | **(A)** |

flag=0 → (B)「Get started / More options」＝ sign-in 無しで実際にプレイ可能。
flag=1 → (A)「Play / Settings / Marketplace / Sign In」＝ ボタン無反応。

### 2. (A) が無反応な理由
port は Xbox Live の signed-in user を持たない（`XalInitialize` はスタブ、`MCPELAUNCHER_NO_XBOXLIVE=ON`）。(A) のメニュー項目はプロフィールを持たないため、入力注入（PostMessage + mouse_event の 2 方式 × 3 ボタン）をしても UI 変化 0・sign-in ログ 0。NIMBUS 実測 4 run で全件無反応。

### 3. (B) 経路をエンドツーエンドで実測（マウスクリックのみ、`-et` 不要）
ui-flow (a8-play, label a8-play, 150 s, `-Method print`, MCPELAUNCHER_POLL_REAL=3) で以下の全ステップをクリック到達：
1. Sign in now → 2. Sign in now → 3. GAME MODE → 4. Survival → 5. 皮膚選択 → 6. Next → 7. ワールド
最終キャプチャ `acc-flow-a8-play.step-07-43-idle.png` は **本物のゲーム内ワールド**（羊、地形、ホットバー、ファーストパーソン視点）を表示。
⇒ **(B) は sign-in 無しで遊べる。**

### 4. issue #32 の残留ゴミを修正
PATCH で本文を書き換え：Korean "좌표" 片を削除、間違った trailer URL `https://claude.com/claude/code` → `https://claude.com/claude-code`。Trailer OK / garble clear を確認。URL: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/32

## 次にやること

1. **既定を (B) に固定する実装**（port 側完結、#30 不要）：
   - data dir 初期化時に `options.txt` を seed して `has_dismissed_new_player_flow:0` を書く（既存 profile は上書きしない）
   - または port 起動時に「XBL user 不在なら (B) を優先」する guest 設定キーを渡す
   - 「オフラインで戻す」補助スクリプト `reset-to-offline.ps1` を release に同梱
2. alpha4 zip 同梱 README に「Sign in はまだ動きません。遊ぶには Get started から」を追記（方針は message pairで調整）
3. (A) を機能させる = アカウント経路（#30）。RST2 legacy Passport 経路を使う（device-code は AADSTS700016 で不可、msa-daemon は Unix 専用）

## 詰まっている点

- (A) を本格的に機能させるには XAL/MSA 実装が必要（run-argent-signin-xal-chain.md へ吸収済み・external/msa spike は不実施）。現時点では (B) 経路を既定化するのが現実的。
- 1 回プレイ後 flag が 1 になり次回 (A) に閉じ込められる trap を、既存 profile にどう救済するか（スクリプト or 自動 seed）の実装未着手。

## 関連ファイル
- 対 GitHub: issue #32（本文 PATCH 完了、残り欠陥なし）
- 対 issue #30: アカウント経路は別 lane（RST2）で追跡。本 issue は #30 と独立。

---

🤖 Generated with [Claude Code](https://claude.com/claude-code)
