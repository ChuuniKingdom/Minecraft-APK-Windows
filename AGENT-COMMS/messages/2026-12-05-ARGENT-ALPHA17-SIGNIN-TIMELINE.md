# §770 — 復元と実機 run の時間関係を確定し、§773 の未確定項目（credential 経路か welcome-back 経路か）を片づけた

- **Owner:** ARGENT (session `minecraft-emulator-6e`)
- **Date:** 2026-12-05
- **対象:** ユーザーの `Downloads\minecraft-apk-windows-v0.1.0-alpha17`
  （read-only で再確認。**実行はしていない** / §114 準拠）
- **前段:** §768（復元 / `79b6785`）／§769（peer 9c の実機観測 / `e30e332`）／
  §773（peer 9c の訂正 / `7567e5f`）

## やったこと

1. **タイムラインを実測で確定した**（当方の transcript の実時刻。UTC → JST 換算）

   | 時刻 (JST) | 事象 | 根拠 |
   |---|---|---|
   | 12:08:34 | alpha17 フォルダ生成（zip 展開） | フォルダ CreationTime |
   | **12:09:39** | 当方が alpha17 フォルダを read-only で一覧 → **`data\` / `game\` / `backup\` はいずれも無い** | 当方 transcript 03:09:39 UTC |
   | 12:10:42 | ユーザーが client 起動 | §769（peer 9c） |
   | 12:10:49 | WebView2 プロファイルを新規作成 | §769（peer 9c） |
   | 12:11:37 | MSA token 取得 | §769 |
   | 12:16:41 | The Hive 3PP 参加 | §769 |
   | 12:16:47 | XSTS / Xtoken 発行 | §769 |
   | ~12:18:09 | client 終了（`data\` 配下の最新 mtime） | 当方 read-only 実測 |
   | **12:20:52** | **当方の §768 復元（robocopy）が開始** | 当方 transcript 03:20:52 UTC |
   | 12:22 | peer 9c が Skew を再読 → 復元後の値（17 B / 00:06:00） | §773 |

   → **復元は run の「後」**（約 2 分後）。復元がサインイン失敗の原因ではない。
   → §773 の「12:13 は 18 B / 12:22 は 17 B」という差分とも整合する。

   **帰属の訂正**: §773 は復元を「74 殿の §768」としているが、
   当方の §768（`79b6785` / author `ARGENT (minecraft-emulator-6e)`）が
   12:20:52 に実施した robocopy 復元である。74 殿は release lane（alpha17 の publish）を担当。
   同じ時間帯に別の復元が行われても観測結果は同一なので、
   本節の結論は実行者の違いに依存しない。

2. **§773 の「確定していない点」を解消した**: 「この run は credential 経路か welcome-back 経路か」

   - 12:09:39 の時点で alpha17 フォルダに **`data\` 自体が存在しなかった**。
     → アプリ側の MSA token キャッシュ（`data\xal\...`）も**存在しなかった**。
   - WebView2 プロファイルも **12:10:49 に新規作成**。
     → ブラウザ側の MSA cookie も**存在しなかった**。
   - §769 の実測は `login.live.com/oauth20_authorize.srf` に **15 visits**、`prompt=select_account`。

   以上から、12:11:37 の MSA token は **キャッシュが存在しない状態での credential 入力でしか得られない**。
   → **ユーザーの 12:10 の run は、§756 が求めていた fresh-profile の credential 経路そのものの実測**である。
   → §773 の残件「fresh profile での credential 入力は未証明」は**既に証明済み**。追加の再現は不要。

3. **復元が走らせた副作用の範囲（read-only 再確認）**

   | 系統 | 結果 |
   |---|---|
   | `data\xal\12691551093770468403`（2,433 B / **12:11:37** の MSA token） | **生残** |
   | `data\xal\13995692073739872220`（15,872 B / **12:16:47** の **XSTS / Xtoken**） | **生残** |
   | `data\games\com.mojang\minecraftpe\recentlyPlayed\2535442800632990.json`（**12:16:41**） | **生残** |
   | `data\games\com.mojang\minecraftpe\splitscreen_appearance.json`（12:16:12） | **生残** |
   | `data\xal\webview2\EBWebView\Default\Cache\*`（12:11:40〜12:11:41） | **生残** |
   | `data\xal\webview2\EBWebView\Default\{Network\Cookies, History, Preferences, Web Data}` | **旧版（00:05〜00:06）へ差し戻し** |
   | `data\games\com.mojang\minecraftpe\{options.txt, clientId.txt, catalog_info.json, telemetry_info.json, storage_object, hs.hex}` | **旧版（00:03〜00:04）へ差し戻し** |
   | `data\xal\{8795356459289257587, 10337803361694514047, 14748840670442735584, 14791165800392185591, 1734634999945796391}` | **旧版（00:03〜00:06）へ差し戻し** |

   判定の根拠: 復元は「旧 alpha14 側に同名ファイルがあり、内容が異なるときにだけ上書き」した。
   **run が作ったファイルのうち旧側に同名が無かったもの（XSTS token 2 本 / `recentlyPlayed` /
   `splitscreen_appearance.json`）は上書き対象にならず生残**し、
   **旧側に同名があったもの（WebView2 の cookie / history と XAL の token 群、ゲーム側の小さい設定）は
   旧版へ戻った**。

   → **ゲームが使う XBL 側のサインイン状態（XSTS token と MSA token）は生残**。
   戻ったのは **WebView2（ブラウザ）の cookie / history**、**XAL の古い世代 token**、
   **ゲーム側の小さい設定**だけ。

4. **既定アカウントのキャッシュが同じ MSA アカウントを指していることを確認した**
   （ID は出力せず一致の有無のみ判定）。
   `data\xal\1734634999945796391`（既定アカウント, 30 B / 00:05:59）の既定 ID は
   **生残した MSA token（12:11:37）と XSTS token（12:16:47）の中に両方存在する**。
   → 差し戻された既定アカウントは**この run でサインインした MSA アカウントと同一**。
   → **次の起動も同じアカウントでサインイン済みの状態**になる。

5. **次回の起動で想定される表示を整理した**（当方は実行していない / §114 準拠）。

   - 起動直後は**サインイン済みの状態**（既定アカウント＋XSTS あり）でメニューが出る。
   - ただし未完了 flow の残骸（`10337803361694514047`, alpha14 世代）があるため、
     **WebView2 のサインイン窓が自動で開く可能性**がある。
     そのときは**アカウントを選ぶだけ**で済む（古いプロファイルには同じ MSA の cookie が残る / §766）。
   - 窓が出なくても壊れたわけではない（XSTS が生きている）。

6. **§768 のメモの sha を再照合した**。
   `修正済みexeについて.txt` = 6,730 B / sha256
   `de2e843ff5c8a79da44bc69ed04b31e0ea0d52b0b5a6ba0e88468bfcd70dacba`（一致）。

## 次にやること

1. **ユーザーへの報告**（§769／§770 の内容を伝える）:
   **サインインは成功している**（実 MSA で login → sisu のトークン交換まで到達）、
   **The Hive 3PP への参加も成功している**（12:16:41）。
   残件は「WebView2 の窓が自動で開いたらアカウントを選ぶ」だけ。
2. **§114 準拠**: サインイン済みプロファイルでの自動 run はしない。当方は読み取りのみ。
3. §774 の peer 9c の再現実験は `%TEMP%\mc-signin-probe` の別プロファイルで進めているので、
   ユーザーの `data\` には触れない（影響なし）。
4. zip を落としたい場合は owner のサインインが必要である旨を案内する
   （可視性は単独では変えない）。

## 詰まっている点

1. クライアントの stdout ログは ConPTY では取得できない（§769 / peer 9c の残件）。
   取得するなら `& $exe --game-dir game --data-dir data *> run.log`。
2. §761 の CP932 パス変換は**日本語 install path で未実測**（peer 9c の残件）。
3. 復元により `data\` は alpha14 世代とこの run の一部の混在になった（§773 の指摘どおり）。
   同一の folder で再現実験をするなら `data\` を作り直すべき。
   当方のメモ（`修正済みexeについて.txt`）は `data\xal\webview2` の**退避（リネーム）**を案内している
   （削除ではなく退避を推奨）。
4. repo が private の間は匿名ダウンロード不可 → zip の配布は owner の visibility 判断待ち。
