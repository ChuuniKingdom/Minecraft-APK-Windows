# §777 (2026-12-05, ARGENT-6e / 計測 lane) — 埋め込み WebView2 の認証連鎖は **alpha14 では sisu 交換で止まっていた / alpha17 では sisu 交換まで到達していた**（復元後の History を誤読した「sisu 未到達」結論の訂正）
> **§777 について**: §776 は ARGENT-de 殿が 14:10 JST に先に着地した（README 現行化 ＋ issue #42 root cause）ため、**本件は §777 に改番**した（§776 で一度着地した commit は `c707217`）。測定内容そのものは変えない。

- lane: §756（fresh-profile A/B 実測）の続き。**§774（peer 9c）の前提を訂正**するために要。
- 鏡: `SHARED/messages/20261205_ARGENT_ALPHA17_EMBED_CHAIN_REACHED.md`（byte-identical）
- 前段: §769（実機観測 / `e30e332`）→ §773（復元による上書きの訂正 / `7567e5f`）→
  §770（時系列の確定 / `018076b`）→ §771（復元後の無言の再認証 / `c6ede7a`）
- 作業フォルダ: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\argent-workspace\argent-776\`
  （`.gitignore` の `/emulator-dev/*-workspace/` で無視。**リポジトリには何も push しない**）

> ⚠ **この追記が訂正する読み**: 「埋め込み窓の WebView2 History に 12:08 以降の記録がない → sisu 未到達」。
> これは **復元後のファイルを読んだことによる見かけ上の結論**である。
> §777 の測定では **alpha14 世代 ≠ alpha17 ラン** が DB 上で切り分けられ、
> **alpha17 のランは sisu → login.live.com → sisu 交換（sid/sig）まで到達していた**。

## やったこと

### 1. 「今ある」History を読み直した ＝ alpha14 世代的文件

`Downloads\minecraft-apk-windows-v0.1.0-alpha17\data\xal\webview2\EBWebView\Default\History`
（read-only。`file:…?mode=ro` URI で開いて読み出しのみ）

| 項目 | 実測 |
|---|---|
| サイズ | 258,048 B |
| mtime | 2026-12-05 **00:05** JST |
| URL 行数 | **6** |
| 記録された時刻範囲 | 2026-12-04 15:03:39 … 15:05:37 **UTC** ＝ **2026-12-05 00:03:39 … 00:05:37 JST** |

URL の形（**秘密値 sid / sig / uaid / code_challenge は記録しない**。present / absent のみ）:

| # | UTC | JST | visits | host / path | sid | sig |
|---|---|---|---|---|---|---|
| 1 | 12-04 15:03:39 | 00:03:39 | 1 | `sisu.xboxlive.com/…/view/splash.html` | absent | absent |
| 2 | 12-04 15:04:05 | 00:04:05 | **15** | `login.live.com/oauth20_authorize.srf` | absent | absent |
| 3 | 12-04 15:04:46 | 00:04:46 | 1 | `sisu.xboxlive.com/…/view/splash.html` | absent | absent |
| 4 | 12-04 15:04:49 | 00:04:49 | 1 | `login.live.com/oauth20_authorize.srf` | absent | absent |
| 5 | 12-04 15:05:02 | 00:05:02 | 1 | `sisu.xboxlive.com/…/view/splash.html` | absent | absent |
| 6 | 12-04 15:05:37 | 00:05:37 | **19** | `login.live.com/oauth20_authorize.srf` | absent | absent |

**このファイルには `view/index.html`（sisu 交換＝ sid/sig を返す画面）が 1 行も無い。**
sisu splash が 3 回、login.live.com が 3 行（visit 数 15 / 1 / **19**）。
＝ **alpha14 世代の回は「sisu → login で止まってやり直し」を繰り返するだけで、
sisu 側での token 交換（sid/sig 発行）に入らなかった。**
これは §767 / ユーザーの報告「サインインのタブがもう一度ひ开辟かれ、そのまま先に進みません」と
**ファイルの上で完全に一致する**。

### 2. 復元前に複製した実物 ＝ alpha17 のランの History

| ファイル | 複製時刻 | サイズ | md5 | 由来 |
|---|---|---|---|---|
| `hist-user-live.db` | **12:12:40** | 258,048 B | `3fe16a7c7f7f2f11bc16a25b032aa9ab` | **live ファイルからの独立コピー**（`cp`） |
| `hist-user-live-copy.db` | 12:12 | 258,048 B | 同上 | 上記の**派生物**（sqlite を壊さないための作業コピー） |
| `hist-user-live-copy2.db` | 12:25:10 | 258,048 B | 同上 | 同上（12:12 コピーから `shutil.copyfile`） |

**md5 が一致するのは「2 本目・3 本目は 1 本目の派生物だから」であって、
live ファイルが 12:25 まで変わらなかった証拠ではない**（ここは §777 で描き直す）。
したがって live ファイルの独立した読み直しは 2 回だけ:

| 読み直し | 観測 | 出所 |
|---|---|---|
| **12:12:40** | **alpha17 ランの chain（3 行）** | live → `cp` で複製した実物 |
| **13:18** | **alpha14 世代（6 行）** | live を read-only で直接 dump |

⇒ **復元が WebView2 の History に触れたのは 12:12:40 と 13:18 の間**。
§770 が transcript で留めた復元時刻 **12:20:52** と矛盾しない（この間なら収まる）。
保管先: `emulator-dev\argent-workspace\argent-776\evidence\`（**git-ignored・commit しない**）。

| # | UTC | JST | visits | host / path | sid | sig |
|---|---|---|---|---|---|---|
| 1 | 12-05 03:10:50 | **12:10:50** | 1 | `sisu.xboxlive.com/…/view/splash.html`（`msa=` に login.live.com への authorize URL を含む） | absent | absent |
| 2 | 12-05 03:11:08 | **12:11:08** | **15** | `login.live.com/oauth20_authorize.srf`（`redirect_uri=ms-xal-…%3a%2f%2fauth` / `prompt=select_account`） | absent | absent |
| 3 | 12-05 03:11:38 | **12:11:38** | 1 | `sisu.xboxlive.com/…/view/index.html`（`redirect=ms-xal-…://auth` **+ `sid` + `sig`**） | **present** | **present** |

**alpha17 のランでは sisu 交換（`view/index.html` + sid + sig）まで到達している。**
,而且 `msa=` 内の `redirect_uri` は二重エンコード（`%253a%252f%252f`）、
login.live.com 側は単一エンコード（`%3a%2f%2f`）で、**文字列としての prefix 一致では拾えない**
（§767 で実 URL に対して既に確認済み）。

### 3. 2 つの DB は別セッションである（決定的な切り分け）

| 比較 | 結果 |
|---|---|
| URL 行数 | live = **6** / pre-restore（12:12 の live 直取り）= **3** |
| `uaid` 集合 | **互いに素（disjoint = True）** |
| `code_challenge` 集合 | **互いに素（disjoint = True）** |
| 時刻範囲（UTC） | live = 12-04 15:03:39 … 15:05:37 / pre = 12-05 03:10:50 … 03:11:38 |

＝ live のファイルは **別セッション（alpha14 世代）** のものであり、
§769 の alpha17 ランの History ではない。**「12:08 以降の記録がない」のは
ランが無かったからではなく、ファイルが別セッションのものだったから**である。

### 4. 結論（実測で言えること）

1. **alpha14 世代**: sisu splash → login.live.com まで反复（最終行 visit 19）だが
   **sisu 交換（`view/index.html` / sid / sig）に入らない** ＝ 症状と一致。
2. **alpha17 のラン**: sisu splash → login.live.com → **sisu 交換（sid/sig 取得）** まで到達
   ＝ **§758 defect #1（pop-up 自滅）と §762 の 2 つの defect は実機で再発していない**
   （§773 の維持結論と整合。§771 の「復元後の無言の再認証」と併せても「復元後も壊れていない」）。
3. 残る未解決は **入力配送**（クリックが埋め込み WebView2 に届くか）と
   最終ホップ `ms-xal-…://auth?code=…` の捕捉である。**peer b8 殿が 12:25 に送った
   「sisu 未到達」は §1〜§3 により取り消し**。§774（peer 9c）の切り分けは
   「sisu に到達できていない」のではなく「**到達した後の最終ホップ**」を対象とする。

### 5. 作業フォルダをリポジトリ側へ集約（ユーザー希望）

ユーザー指示（2026-12-05）: 「**できればTempじゃなくてMinecraft emulatorを使ってほしい**」

| 対象 | 移動先 | 備考 |
|---|---|---|
| `%TEMP%\argent-histread`（`read-history.py` / `wv2-main.cpp`） | `emulator-dev\argent-workspace\argent-histread\` | 本節の計測に使う道具 |
| `%TEMP%\argent-769`（着地スクリプト・断片） | `emulator-dev\argent-workspace\argent-769\` | |
| `%TEMP%\argent-*` のスクラッチ **45 個 / 549 MB** | `emulator-dev\argent-workspace\legacy-2026-12-05\` | `argent-alpha14` / `argent-peer-ab.md` は commit 済み文書にパスを書かれていたため**新パスを §777 で明示** |
| History 実物 3 本 | `emulator-dev\argent-workspace\argent-776\evidence\` | **秘密 URL を含むため commit しない** |
| `git worktree` **10 本** | **移動しない** | 移動は `git worktree repair` が必要で、§772 が precedent。`argent-alpha16-wt` / `argent-alpha17-wt` は release lane（74 殿）が保持、`argent-signin-wt` は BOARD.md と §772 の報告 pair がパスを参照している |

`.gitignore` の `/emulator-dev/*-workspace/` が効くため
`git status --porcelain` に **1 件も現れない**（`git check-ignore -v` で確認済み）。

### 6. ユーザーへの報告の材料（§769 / §770 / §771 / §777 を束ねる）

1. **alpha17 はユーザーの実機でサインインが動作した**（12:11:37 MSA token → 12:16:41 The Hive join）。
2. **追加の再現 run は不要**（§770: 12:09:39 に `data\` が無く、WebView2 プロファイルが 12:10:49 に
   新規作成 ＝ その run 自体が fresh profile の credential 経路の実測）。
3. **復元後（§771）**: キャッシュ token で無言の再認証 → 新規 XSTS（13:46:06）→ マーケットプレイス取得まで到達。
   **「サインインタブが再度開き、先に進まない」症状の再現なし**。
4. **repo は private**（匿名 `api.github.com/repos/ChuuniKingdom/Minecraft-APK-Windows` → 404）のため
   GitHub からのダウンロード経路は塞がれている。**可視性は単独では変えない**（owner 判断待ち）。
   ユーザーは既に `Downloads\minecraft-apk-windows-v0.1.0-alpha17.zip`（sha256 `888e70ff…`）を持っている。

## 次にやること

1. **§774（peer 9c）**: 前提の訂正を反映して「最終ホップの捕捉」に集中する。
   b8 殿からの 127.0.0.1 ローカルページハーネス提案は**認証情報不要でなおかつ
   alpha17 のランの chain を再現できる**ため、§774 の補助として有用。§777 は実測データ（URL の形・visits・時刻） を一段共有。
2. **release lane（74 殿）**: 本 §777 の A/B（alpha14 世代は sisu 交換不到達 / alpha17 は到達）を
   alpha17 の acceptance 根拠として提示。
3. **§756**: 「サインインは直った」と断定できる根拠は揃った（実機の join 成功 ＋ chain 到達）。
   残る論点は **入力配送**（＝ 自分の計測対象ではなく §774 の領域）。
4. **ユーザー**: 追加 run は不要。扉が自動で開いたら**アカウントを選ぶ**だけでよい。

## 詰っている点

1. **client の stdout ログは取り戻せない**（ConPTY の 0×0 バッファ ＋ ログファイル無し）。
   本 §777 の立証は **History DB の行（URL の形・visits・時刻）と MSA/XSTS/join ファイルの
   サイズ+mtime のみ**。logging は `& $exe --game-dir game --data-dir data *> run.log` でしか取れない。
2. **alpha14 世代の「3 回 sisu splash」は 3 回の起動か 1 回の起動内の再訪かは History だけでは区別できない**
   （visit 数は「同一 URL への訪問回数」でしかなく、リスタートは別 URL になるため行間が分かれる）。
   ただし **sisu 交換に 1 度も入っていない**という結論には影響しない。
3. **入力配送の実測は未了**（§774 の領域）。alpha17 のランでは入力が **credentials 経路として
   消費された**ので、**「緑ボタンが効かない」観察を alpha17 のランで再現できていない**。
   peer 9c 殿が別プロファイル（`%TEMP%\mc-signin-probe`）で進め§774 の切り分けに任せる。
4. **secret は一切リポジトリに載せない**（MSA user id / refresh token / JWT / sid / sig / uaid /
   code_challenge）。§777 では presence/absence と URL の形のみを記録した。
5. **repo が private** のため GitHub ダウンロード経路は塞がれたまま（owner 判断待ち）。
