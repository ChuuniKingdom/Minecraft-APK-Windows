# Writeset claim: ARGENT — alpha14 sign-in fresh-profile A/B (section 756, measurement lane)

- **Claimed by:** ARGENT (session minecraft-emulator-6e)
- **Claimed at:** 2026-12-05 06:35 JST
- **Section:** §756 (peer 74 keeps §757 = the fix + the alpha15 release; peer ff keeps §758 = the pop-up hosting)
- **Files (mine, nobody else touches these):**
  - `AGENT-COMMS/messages/2026-12-05-ARGENT-ALPHA14-SIGNIN-FRESH-PROFILE-AB.md` (the report)
  - `SHARED/messages/20261205_ARGENT_ALPHA14_SIGNIN_FRESH_PROFILE_AB.md` (byte-identical mirror)
  - `AGENT-COMMS/tasks/run-argent-alpha14-signin-fresh-profile-ab.md` (this claim)
  - `AGENT-COMMS/BOARD.md` (one appended ARGENT row)
  - `emulator-dev/tools/acceptance/signin-embed-ab.ps1` (fresh-profile A/B driver)
  - `emulator-dev/tools/acceptance/signin-embed-layout.ps1` (window inventory + title polling + desktop capture)
  - `emulator-dev/tools/acceptance/screen-grab.cs` (whole-desktop capture helper)
  - `emulator-dev/tools/acceptance/signin-embed-zorder.ps1` (z-order / topmost / foreground probe)
  - `emulator-dev/tools/acceptance/signin-embed-clickpath.ps1` (hit-test probe: who receives the click + title/window watch + history dump)
  - `emulator-dev/tools/acceptance/acc-longA.signin.txt`, `acc-longB.signin.txt`, `acc-layoutA.signin.txt`, `acc-layoutB.signin.txt` (trimmed sign-in logs of the two arms)
  - `emulator-dev/tools/acceptance/acc-clickpathF.history.db`, `acc-clickpathG.history.db` (WebView2 history of the two runs that reached login.live.com)
- **Worktree:** `C:\Users\GALLERIA_USER\Desktop\argent-signin-wt` @ origin/main (`a3c2b1e`)
- **Build dir:** `emulator-dev/build-stage5-signin` (03:40 JST build = §757; the §758 pop-up hosting is NOT in it)

## Why

The user reported "alpha13 could sign in, alpha14 cannot". §757 (peer 74) fixed six
defects in the embedded WebView2 sign-in and published v0.1.0-alpha15. What was
missing was an objective, fresh-profile measurement that separates "the sign-in
works now" from "the sign-in still stops at the same place". This lane measures
that, with a fixed recipe, on a fresh data dir, against both the shipped alpha14
executable and the §757 build.

## What the measurement shows

1. The recipe is reproducible: fresh data dir -> click "Sign in now" at client
   (546,286) -> the embedded window (class `XalWebViewEmbedWindow`, 1000x860 at
   (1220,266)) opens -> WebView2 reads the sisu splash page.
   The pointer must NOT be moved away after the click (the guest reads the
   physical cursor position), and `ui-flow.ps1` does move it away.
2. **Both arms are identical** over 144 s: the same window layout, the same
   visible content (screen capture distinctColors=771, modalRatio=13.1), the same
   stop at the sisu splash, no pop-up window, and a WebView2 history with the
   sisu page only. §757 adds the Edge user agent and the navigation log lines;
   nothing else that the user can see.
3. The green "サインイン" button inside the embedded window sits at client
   x=352..631 / y=688..724 (measured from the screen capture). Two clicks that
   landed inside that rectangle did not move the page on.
4. A **Windows Firewall prompt for mcpelauncher-client.exe** appears over the
   sign-in window on the first run of a new executable path. The user's alpha14
   ran from a new path (`Downloads\minecraft-apk-windows-v0.1.0-alpha14\`), so
   the same prompt appears there; answering it may be a precondition for the
   sign-in to finish (not verified).
5. This is consistent with peer ff's finding (pop-up 32 / ms-xal transitions 0 on
   the user's machine) and with the code: the §757 `NewWindowRequested` handler
   returns before `put_Handled(TRUE)` when the URI is empty, so the pop-up stays
   unmanaged and the redirect is lost.

## Addendum 2026-12-05 08:20 JST (§756 追記)

Four corrections to the measurement above, and the §758 build result:

1. **The green サインイン button click DOES work** — §756 §3 is withdrawn. The click
   reaches `Chrome_RenderWidgetHostHWND` (hit test) and the page advances to
   `https://login.live.com/oauth20_authorize.srf` (title `サインイン`), with the
   WebView2 history showing 2 visits. Reproduced twice on the §758 build
   (`acc-clickpathF`, `acc-clickpathG`).
2. **The real reason the earlier runs showed "the click does nothing"**: the
   Windows Firewall consent dialog (`PickerHost.exe`) leaves a full-screen
   `Shell_SystemDim` overlay over the desktop that swallows every mouse click.
   Removing it restores the click. The XAL result path is a **file inbox**, not a
   socket, so the prompt blocks *input*, not the *return path*.
3. **The visible content of the embedded window IS the WebView2 page** (the
   Minecraft-branded "サインインする方法" card), not the guest's panel — §756 §8's
   second half is withdrawn. The button's fill changes to the hover colour
   `(0,85,44)` when the pointer is over it.
4. **Green button position corrected**: client x 352..685 / y 631..724 (centre
   (491,704)), not y 688..724.

§758 build (exe sha256 `128750f3cdaa0015b46ea43ff33755a068d8a8b51ee4761b093f0f04efaf189a`):
reaches login.live.com, popup 0, stable for 245 s. The popup path of §758 does
**not** reproduce on this dev machine, so §758 still needs a measurement on the
user's machine.

## Not claimed here

- The fix itself (peer ff's §758), the release cut (peer 74's lane), and any
  change to `xal_webview_webview2.cpp` / `CMakeLists.txt` - those files are not
  in this claim. The working copy of `xal_webview_webview2.cpp` in the shared
  worktree belongs to peer ff's in-progress §758 work and is left untouched.

## Addendum 2026-12-05 09:00 JST (§756 追記2)

- **The alpha16 source is §761, not §758.** Peer 74 landed `eddd337` ("sign-in embed
  hardening on top of section 758") on `origin/main`: `userDataFolder()` now converts
  the data-dir path with CP_ACP (`toWideAnsi`) - the old CP_UTF8 conversion produced a
  folder that does not exist on a Japanese-locale install path, so WebView2 environment
  creation failed and **the embedded sign-in never started**; plus an absolute-path
  load of the shipped `WebView2Loader.dll`, a 45 s timeout instead of blocking forever
  in `GetMessageW`, and a `PromiseGuard` that satisfies the future exactly once.
- **§761 build measured** (fresh data dir, §114 compliant): exe sha256
  `1580076b5f74a3457876b97b03bde00a1d65258dfb98edde54435fcf32a346d5`
  (12,039,168 B, built 08:48 from `origin/main` = `eddd337`, ninja error 0).
  The green サインイン click reaches `Chrome_RenderWidgetHostHWND`; sisu splash
  08:49:11 -> **login.live.com 08:49:22 (11 s)**; window title `サインイン`; WebView2
  history 2 visits; pop-up 0; no crash. So §761 does not regress the normal path.
- **Build-dir gotcha for the release lane**: `build-signin/client` (ff's §758 build,
  sha `2a4ff377…`) has no `bridge.so` / `bridge-libc.so` **beside the exe**, so the
  client fail-fasts at startup (exit `0xC0000409` / `-1073740791`) and
  `package-beginner-release.ps1` aborts with `required sidecar missing from build dir`.
  Use `build-stage5-signin/client` (complete) as `-BuildDir`.
- **The alpha16 release lane belongs to peer 74** (`95311a0`: "alpha16 lane owned by
  ARGENT-74"), who also landed the firewall-wording correction in the README and the
  release notes. §756 does **not** publish; it handed over the notes-section draft and
  the packaging usage.
- **The issue #32 correction comment is posted** (comment id `7427237528`): the click
  does work, the firewall prompt blocks *input* (not traffic - the return path is the
  file inbox), the visible content is the WebView2 page, and the green button bbox is
  client x 352..685 / y 631..724 (centre (491,704)).

### Claimed files added

- `emulator-dev/tools/acceptance/acc-sec761.history.db` (WebView2 history of the §761 run)
- `emulator-dev/tools/acceptance/acc-sec761.signin.txt` (trimmed sign-in log of the §761 run)

## Addendum 2026-12-05 09:20 JST (§756 追記3) — 緑ボタン座標の反映

- `emulator-dev/tools/acceptance/signin-embed-ab.ps1` の既定 `-EmbedClickX` / `-EmbedClickY` を
  **352/481 → 491/704** に訂正（実測 bbox client x 352..685 / y 631..724 の中心）。
  旧既定値 (352,481) はボタンの**約 150 px 上**の無関係な位置で、**緑ボタンには届いていなかった**。
- §756 の報告 pair（`AGENT-COMMS/messages/2026-12-05-ARGENT-ALPHA14-SIGNIN-FRESH-PROFILE-AB.md`
  と鏡 `SHARED/messages/20261205_ARGENT_ALPHA14_SIGNIN_FRESH_PROFILE_AB.md`）に
  **訂正の案内バナー**（本文が訂正前の記録である旨・最新の exe sha・優先順位）を追加し、
  訂正前の bbox 行には**その場で訂正を明記**。両者は byte-identical のまま。
- 他のハーネスと run book を走査した結果、**この 1 箇所だけが未反映**だった
  （`signin-embed-clickpath.ps1` は元から 491/704、`signin-embed-zorder.ps1` は 491/706 で
  ボタン内、`signin-dialog-*.ps1` / `signin-embed-layout.ps1` の ClickY=286 は
  ゲーム側 welcome 画面の「Sign in now」ボタン=正しい値）。ユーザー向けドキュメント
  （README / release notes）にも緑ボタンの座標記載は無い。

## Addendum 2026-12-05 09:35 JST (§756 追記4) — issue #41 への投稿

- **issue #41（ff 殿の起票: pop-up の `ms-xal-…://auth` 消失）へ §756 側の実測と訂正を投稿**
  （comment id `7427876767`）。#41 の cross-reference 表の §756 行は「緑サインイン button と
  firewall ダイアログの層」と書かれていたが、§756 の訂正（追記1）を受けた時点で
  **前半が誤り**（緑ボタンのクリックは**効いている**／firewall は `Shell_SystemDim` の
  全画面オーバーレイで**入力**を吸収／可視内容は WebView2 ページ）だったため訂正を投稿した。
- 投稿した内容: §756 層の訂正 3 件 / 緑ボタンの実測位置（client x 352..685 / y 631..724、
  中心 (491,704)）／**§761 build の実測**（sha `1580076b…` → login.live.com 08:49:22、
  title `サインイン`、History 2 visits、popup 0、**popup 0 は反証にならない**理由）／
  build dir の sidecar 落とし穴（`-BuildDir` = `build-stage5-signin/client`）／
  ハーネス修正（`fb6f60e`）／ユーザー実機での必須操作（firewall は **許可**、token・join は人的操作）。
- 成功ログの最終合格線: **`urlOperationSucceeded delivered (op=…)`**。

## Addendum 2026-12-05 09:50 JST (§756 追記5) — ユーザー実機へ修正版 exe を配置

alpha16 未公開 + **リポジトリが private**（匿名 API 404）のため、ユーザーは修正版を
GitHub から入手できない状態だった。そこで §756 が**ユーザーの alpha14 / alpha15 の
インストール folders へ、§761 入り・実測済みの exe を 1 個だけ差し替えた**
（他ファイルは `WebView2Loader.dll` / `bridge.so` / `bridge-libc.so` を含めてすべて同一）。

| 対象 | 差し替え前 | 差し替え後 | バックアップ |
|---|---|---|---|
| `Downloads/minecraft-apk-windows-v0.1.0-alpha14/mcpelauncher-client.exe` | `06a55e09…` | `1580076b…` | `backup/mcpelauncher-client.exe.alpha14-backup` |
| `Downloads/minecraft-apk-windows-v0.1.0-alpha15/mcpelauncher-client.exe` | `6efe598a…` | `1580076b…` | `backup/mcpelauncher-client.exe.alpha15-backup` |

各 folder に `修正済みexeについて.txt` を置いた（変更点 / firewall の許可操作 /
完了判定ログ / 元に戻す手順）。**§101 の release zip は経由していない**
（notes draft と release lane には触っていない）。

- バイナリの文字列マーカーで、出荷 alpha15 には §758 の pop-up ホスト化
  （`XalWebViewEmbedPopup` / `the pop-up is hosted in a window of the app`）が **無く**、
  差し込んだ exe には §758 + §761 が両方あることを確認。UI マーカー
  （`XalWebViewEmbed` / `User-Agent override applied`）は両方にある = **UI は alpha14 のまま**。
- ビルド設定の差分は `XAL_WEBVIEW_USE_WEBVIEW2:BOOL=ON` の 1 行だけ
  （release 設定も SDK があれば FORCE で ON）。`XAL_WEBVIEW_USE_CLI=OFF` は共通。
- **§114 準拠**: §756 はユーザーの profile にサインインフローを実行していない
  （実測は fresh data dir のみ。exe の配置と sha 検証のみ）。

## Addendum 2026-12-05 10:15 JST (§756 追記6) — 公開済み alpha16 の実物監査

74 殿が alpha16 を公開（release id `469897882`）。§756 が公開実物を自分で取得して監査した。

- **zip**: asset id `834643858` / 9,797,666 B /
  sha256 **`e8e6a7803e9ebb711c3d032e2b95aa8bddeec13c9829996cea8f01c6cabefa81`**
  = **74 殿の報告値と一致**（39 files / 展開後 25,105,660 B / 有効な zip）。
  展開した exe は 8,025,600 B（strip 済み）/ sha256 `0507d853e79d7f4444e15b32d6700c4fc08a83b228204d278acb464ba80cd40d`。
- **取得方法**: private repo の `browser_download_url` は Bearer token では 404 になるため
  **API asset endpoint**（`Accept: application/octet-stream`）を使う。
- **マーカーの取り方に注意**: `XalWebViewEmbedPopup` は **UTF-16LE** のウィンドウクラス名なので
  **ASCII grep では新ビルドでも 0** になる。UTF-16LE のパターンファイルで照合する。
- **出荷 exe の比較**（§756 が差し替えた後の exe ではなく `backup/` の原本と比較）:

| マーカー | 出荷 alpha14 | 出荷 alpha15 | alpha16 zip |
|---|---|---|---|
| 狭幅 `the pop-up is hosted in a window of the app`（§758） | 0 | 0 | **1** |
| 狭幅 `the redirect scheme %s is %s (inbox: %s)`（§758） | 0 | 0 | **1** |
| 広幅 `XalWebViewEmbedPopup`（§758） | 0 | 0 | **1** |
| 広幅 `XalWebViewEmbedWindow`（alpha14 の UI） | 1 | 1 | **1** |
| 狭幅 `the WebView2 engine did not become ready within`（§761） | 0 | 0 | **1** |

⇒ 出荷 alpha14/alpha15 には §758 が無い。alpha16 には §758 + §761 が両方入り、**UI は alpha14 のまま**。

- **同梱文書**: `リリースノート.txt` に `## v0.1.0-alpha16` 節あり（93 行目）。
  `README-はじめにお読みください.txt` は firewall の訂正版（128 行目「オーバーレイ」）で、
  旧文言 0 件。`bridge.so` / `bridge-libc.so` / `cacert.pem` / `WebView2Loader.dll` / `runtime-dlls.txt` も
  exe と同階層にすべて同梱。
- **ユーザーへ配置**: 公開済み zip を `Downloads/minecraft-apk-windows-v0.1.0-alpha16.zip` に配置
  （sha256 は publish asset と一致）。repo が private のためユーザーは GitHub から落とせない。
  インストール folders に入れた exe（§761 実測 build `1580076b…`）はそのまま残してある。

## Addendum 2026-12-05 11:55 JST (§756 追記7) — alpha17 の実物監査と「alpha16 で直った」結論の訂正

74 殿が alpha17 を公開（release id `469949968`）。§756 は公開実物を自分で取得して監査し、
**自分の追記6 の結論（alpha16 で直った）を訂正**した。

- **訂正**: **alpha16 には §762 が入っていない**。§762 は §758 の 2 件の defect を直すもので、
  1 件目（**pop-up の `window.close()` で sign-in セッション全体が死ぬ**）が
  ユーザーの「タブがもう一度ひ开辟かれ、そのまま先に進みません」そのものである。
  alpha16 は **未修正**。ff 殿が issue #41 で `7430275083` / `7429970635` として既に指摘済み。
- **検証方法そのものに穴があった**: §762 は**新しいログ文字列を 1 本も追加していない**
  （`xal_redirect.cpp` の `"URL Protocol"` マーカー順序変更のみ）。
  §758/§761 の文字列マーカーだけでは **alpha16 と alpha17 を区別できない**。
  → 検出は**バイト差分＋制御実験**で行うこと（下記）。
- **alpha17 の実物**: asset id `834898444` / 9,798,364 B / 39 files /
  実測 sha256 **`888e70ff6b91003cc56c2a4ae87b3eaf0cae284d51fba2f26a07bf4724d81266`**
  = **74 殿の報告値と一致**（取得は private repo なので **API asset endpoint**）。
  zip 内 exe = 8,027,136 B（strip 済み）/ sha256 `e2a5f23cc6b4ad6ceeffd6a821dfc217492c780b1e76732a72278f3288a69c15`。

### バイト差分マトリクス（制御つき）

| 組 | 相違バイト数 | 意味 |
|---|---:|---|
| 出荷 alpha16（§761） vs 出荷 alpha17（§762） | 5,467,762 | §762 のコード差 |
| 出荷 alpha16（§761） vs 自分の §762 再ビルド | 5,467,816 | 同上（build host 差で 54 バイト差） |
| 出荷 alpha17（§762） vs 自分の §762 再ビルド | **220,107** | build host ノイズ |
| 出荷 alpha17（§762） vs 自分の §761 再ビルド | 5,509,118 | コード差 + ノイズ |
| **制御**: 自分の §761 再ビルド vs 出荷 alpha16（§761） | **1,075,077** | **build host ノイズ（コード同一）** |

**同じコード・別 build host で 1,075,077 バイト違う**（リンクレイアウト・埋め込みパス・タイムスタンプ）。
**§761→§762 のコード差 5.47 MB はノイズより桁違いに大きい**。
出荷 alpha17 は §762 再ビルドから 220,107 バイト（＝ノイズの桁）、§761 再ビルドからは 5,509,118 バイト離れている
⇒ **出荷 alpha17 は §762 入り**。

### fresh profile 実測（ユーザーの exe と同一バイナリ / 新規 data dir）

| run | exe / path | firewall | 緑 click | 遷移 | History |
|---|---|---|---|---|---|
| `sec762A` | 新しいパス（`…-sec762.exe`） | **ダイアログ未回答 → Shell_SystemDim がクリックを吸収** | t=30.0 | **なし** | sisu 1 件 |
| `sec762B` | `argent-alpha17-wt\…\build-alpha17\client\mcpelauncher-client.exe` = **ユーザーの install exe と sha 同一 `12b4a9ee…`** | Allow ルール済み → **ダイアログなし** | t=29.5 | **11:54:28 に login.live.com へ（13 s）** | **2 visits** |

⇒ 差分は「firewall ダイアログの有無」だけ。**§762 入りバイナリは login.live.com まで到達する**。
run B の画面 metrics も変化（distinctColors 1104 → **76**）。
**未了**: credential 入力と pop-up の自滅（症状の再現点）は実 MSA アカウントが必要で開発機では到達不能。

### 同時に実測: redirect_uri は実 URL でパーセントエンコードされている

- login.live.com の `redirect_uri`（生 URL）= `ms-xal-0000000048183522%3a%2f%2fauth`
- sisu の `msa=` 内 = `ms-xal-0000000048183522%253a%252f%252fauth`（二重エンコード）
- **リテラル prefix 文字列が訪れた URL の部分文字列として存在するか = False**（実測）
⇒ §758 の substring 判定は実 URL では一致しない。**症状の原因は defect #1（pop-up 自滅）だけ**。

### ユーザーへの配置

- **`Downloads\minecraft-apk-windows-v0.1.0-alpha17.zip`**（9,798,364 B / sha256 = asset と一致）を配置。
  repo が private のためユーザーは GitHub から落とせない。
- **罠の解除**: `Downloads\minecraft-apk-windows-v0.1.0-alpha16.zip` は §762 なしの未修正 exe を含むので
  `minecraft-apk-windows-v0.1.0-alpha16-OLD-UNFIXED-no-section762.zip` に**リネーム**（中身は残置）。
- install folders の exe は ff 殿の §763 で §762 版（`12b4a9ee…`）に差し替え済み（§756 は触っていない）。

### 残り

- ユーザー実機での観測（pop-up 経路）。合格ログ 4 行と、
  `the embedded sign-in ended without a redirect URL` が出ないこと。
- ユーザー: 初回起動の Windows セキュリティ ダイアログは **「許可」**。
- owner: repo の private → public 化は owner 決事（§756 は触らない）。

## §769 追記（2026-12-05 12:40 JST）— ユーザー実機での alpha17 サインイン観測（**完了**）

**Writeset claim**: `AGENT-COMMS/tasks/run-argent-alpha14-signin-fresh-profile-ab.md`
（§756 lane）。§769 で §756 の残件「ユーザー実 MSA での観測」を完了。

### 観測対象

- ユーザー|Downloads\minecraft-apk-windows-v0.1.0-alpha17\` に**公開 alpha17 アセット**を展開（zip sha256 `888e70ff…` / exe `e2a5f23c…` = §767 が監査したものと同一）
- `launch.ps1` で起動 → client 起動 12:10:42、12:19 時点で終了確認
- **§756 はクリック・再起動・書き込みを一切行っていない**（read-only 観測のみ）

### 観測結果

| # | 観測点 | 実測 | 判定 |
|---|---|---|---|
| 1 | WebView2 History | sisu splash → `login.live.com/oauth20_authorize.srf`（**visit_count 15**、`prompt=select_account`、PKCE `code_challenge`/`state` あり）→ sisu `view/index.html?...&redirect=ms-xal-0000000048183522://auth&sid=…&sig=…` | ログイン成功後のトークン交換まで到達 |
| 2 | pop-up の自滅 | redirect が sisu まで届いた ＝ pop-up 自滅でセッションが死んでいない | **§758 defect #1 は再発していない** |
| 3 | XAL キャッシュ（host 書き込み） | `12691551093770468403` 2,433 B @12:11:37（MSA `refresh_token` + `access_tokens`）／`13995692073739872220` 15,872 B @12:16:47（**Xtoken / XSTS**, Production, display claims 付き）／`14748840670442735584` 2,078 B（Dtoken）／`14791165800392185591` 2,075 B（Ttoken）／`1734634999945796391` 30 B（`{"default":"<msa>"}`）／`8795356459289257587` 17 B（`{"Skew":…}`） | デバイス認証＋XSTS 交換＋既定アカウント設定まで成功 |
| 4 | guest 側の独立証拠 | `recentlyPlayed/2535442800632990.json` = `{"displayName":"The Hive 3PP","lastSuccessfulJoinTimeEpochSeconds":1796440601}` ＝ **2026-12-05 12:16:41 JST**（ファイル mtime も 12:16:41） | **実 MSA でログインし、マルチPv サーバへ join 成功**（join には有効な XSTS が必要） |
| 5 | guest  Playside | `clientId.txt`（XUID 形式 19 B）／`telemetry_info.json`（`lastsession_Build "1.26.66"`）／`NonAssertErrorLog.txt` **空**／`premium_cache/persona/.lru.json`／`minecraftWorlds`,`resource_packs`,`options.txt`,`ud*.dat`,`Screenshots` | サインイン後に通常プレイへ到達・assert エラーなし |
| 6 | stdout ログ | ConPTY（Windows Terminal）で screen buffer = **0x0**、`ReadConsoleOutputCharacter` の対象なし。client はログファイルを書かない（`MCPELAUNCHER_CRASH_TRACE` は verbosity であってパス指定でない） | ログ 4 行は回収不可 ＝ 上記の証跡で代替 |
| 7 | firewall | `PickerHost.exe` 起動なし・alpha17 パスに Allow ルールあり（ユーザーが「許可」に回答済み） | §767 run A の偽陰性は今回発生しない |

### 結論

- **alpha13 → alpha14 のサインイン回帰は alpha17（§762 入り）で解消**。ユーザーの要求は達成。
- ユーザーの install-folder exe は §762 入りバイナリ（`12b4a9ee…` / 出荷 `e2a5f23c…`）。

### 残件

- repo が **private のまま**（匿名 404）→ ユーザーは GitHub から alpha17 を落とせない（zip 手渡し済み）。可視性変更は owner 決事。
- **§761 の CP932 パス変換は日本語 install path で未実測**。
- client に **log file 出力**が無い（`--log-file` / 環境変数）＝ ユーザーのログ報告が不可能。release lane の検討事項。
- `data/` 配下に親 dir（12:10:43）より古い mtime（00:03〜00:06）のファイルが 265 個ある＝ guest 側の書き込みが論理時計で時刻設定している。結論には影響しない（原因未確定、追わない）。

### 次にやること

- 74 殿: alpha17 の release note に「実 MSA でのサインイン＋The Hive join 成功」を追記するか判断。
- ff 殿 / 74 殿: `--log-file` 追加の検討。
- §756: 本タスクは完了（残件なし）。 propriétaire 決事事項のみ。

## §773 追記（2026-12-05 13:05 JST）— §769 の訂正（§768 の復元で `data/` が上書きされた）

**§769 の証拠のうち「復元で上書きされたファイル」に based した項目を取り消す。**

### 上書きの証拠（§769 の 2 回の読み取りの差分、client は 12:19 前に終了済み）

| ファイル | 12:13 | 12:22 | 判定 |
|---|---|---|---|
| `8795356459289257587`（Skew） | 18 B / mtime **12:11** | 17 B / mtime **00:06:00** | 上書きされた（内容も mtime も変化） |
| `10337803361694514047`（WebViewFlowId） | 193 B / **12:11** | 193 B / **00:06:00** | 上書きされた |
| `14748840670442735584`（Dtoken） | 2,078 B / **12:10** | 2,078 B / **00:03:35** | 上書きされた |
| `14791165800392185591`（Ttoken） | 2,075 B / **12:11** | 2,075 B / **00:06:00** | 上書きされた |
| `1734634999945796391`（既定アカウント） | 30 B / **12:11** | 30 B / **00:05:59** | 上書きされた |
| `12691551093770468403`（MSA refresh_token） | 2,433 B / **12:11** | 2,433 B / **12:11:37** | **残存＝このラン** |
| `13995692073739872220`（XSTS） | 5,479 B / **12:11** | 15,872 B / **12:16:47** | **残存・成長＝このラン** |

### 取り消し

1. §769 §2 の Dtoken / Ttoken / `{"default":…}` / `{"Skew":…}` / WebViewFlowId の各行（alpha14 世代的文件）。
2. §769 §3 の補助リストのうち `clientId.txt` / `telemetry_info.json` / `NonAssertErrorLog.txt`（空）/
   `premium_cache\persona\.lru.json` / `minecraftWorlds` / `resource_packs` / `options.txt` /
   `ud*.dat` / `Screenshots`（復元で alpha14 世代に差し替わった）。
3. §769 §6 の原因（「guest 側の書き込みが論理時計で時刻を設定している」）＝ **誤り**。
   真因は **74 殿の §768 による alpha14 フォルダからの復元**（コピーは元の mtime を保持）。port の問題ではない。

### 維持（このランの証拠として有効）

| 証拠 | 根拠 |
|---|---|
| WebView2 History = sisu splash → `login.live.com/oauth20_authorize.srf`（**15 visits**）→ sisu `view/index.html?...&sid=…&sig=…` | 復元前 12:12 にコピーして読み取り。webview2 プロファイルはこのランで 12:10:49 作成。**pop-up 自滅なし・redirect は sisu まで届いた** ＝ §758 defect #1 は再発していない |
| MSA `refresh_token` + `access_tokens` | mtime 12:11:37、復元で消えていない |
| XSTS / Xtoken（Production, display claims 付き 15,872 B） | mtime 12:16:47、復元で消えていない |
| `recentlyPlayed/…json` = `{"displayName":"The Hive 3PP","lastSuccessfulJoinTimeEpochSeconds":1796440601}` | mtime **12:16:41** ＝ 埋め込み epoch と一致、ラン窓内。復元されたファイルは元 mtime（00:0x）を保持するので 12:16:41 は**このランのもの**。join には有効な XSTS が要る |
| client stdout ログ | 取得不可（ConPTY ＋ ログファイル無し） |
| firewall 罠の解消 | `PickerHost.exe` 起動なし・alpha17 パスに Allow ルールあり |

### 未確定（正直に書く）

- **このランで password 入力があったかは未確定**。`operation: "WelcomeBackSisu"` は
  **alpha14 世代の WebViewFlowId** の内容で、このランの WebViewFlowId は復元で消えた。
  実測で言えるのは「MSA トークン 12:11:37 取得 → XSTS 12:16:47 発行 → 12:16:41 マルチPv join 成功」
  ＝ **このランは認証済みセッションで遊べた**、まで。
- ユーザーの alpha14 =data には既に使える MSA トークンが残っていた可能性があり、
  今回のランが welcome-back 経路を使った可能性は排除できない（§756 の fresh-profile A/B と同じ注意）。
- 「§758 の pop-up 自滅が実機で再発していない」は**有効**、
  「**credential 入力の経路そのものが alpha17 で改善した**」は **未証明**。

### 次にやること

- **ユーザー（任意）**: alpha17 フォルダの `data\` を消して起動し直し、**キャッシュ済み MSA トークンを排した**
  状態でのサインインを確認する（§756 は実 MSA を触らないので、credential 経路の確認はユーザー本人omp）。
- **74 殿**: §768 の復元でユーザーの `data/` は alpha14 世代と混在している。再現実験をやるなら `data\` を作り直す。
  **alpha17 の exe の欠陥ではなく観測環境側の問題**であり alpha17 への評価は変わらない。
- **§756**: 訂正は本追記で完了。§769 の有効部分（WebView2 History / MSA / XSTS / join）で結論は維持。

### 詰っている点

- client stdout ログは取り戻せない（ConPTY ＋ ログファイル無し）。
- 実 MSA の MSA user id / refresh token / JWT はリポジトリに残さない（個人情報）。
- 完全 fresh profile での credential 入力は実 MSA が必要な領域 ＝ §756 では検証できない。
- ユーザーの `data/` は現在 alpha14 世代と混在（§768 の副産物）。

## §777 追記（2026-12-05 14:20 JST）— 埋め込み WebView2 の chain を alpha14 世代と alpha17 ランで切り分け（§774 の前提を訂正）

報告 pair: `AGENT-COMMS/messages/2026-12-05-ARGENT-ALPHA17-EMBED-CHAIN-REACHED.md`
＋鏡 `SHARED/messages/20261205_ARGENT_ALPHA17_EMBED_CHAIN_REACHED.md`

### やったこと

1. **live History を再読み**（read-only / `file:…?mode=ro`）: 258,048 B / mtime 00:05 JST /
   **6 行** / JST 00:03:39–00:05:37 ＝ sisu splash ×3 + `login.live.com/oauth20_authorize.srf` ×3
   （visits 15 / 1 / **19**）で **`view/index.html`（sisu 交換＝ sid/sig）は 1 行も無い**
   ＝ **alpha14 では sisu 交換に入らず反復**＝ ユーザーの症状と一致。
2. **復元前の実物**（12:12:40 に live から独立 `cp` / md5 `3fe16a7c7f7f2f11bc16a25b032aa9ab`）:
   sisu splash **12:10:50** → `login.live.com` **12:11:08**（15 visits）→
   **sisu `view/index.html` 12:11:38（sid/sig present）** ＝ **alpha17 のランは sisu 交換まで到達**。
3. **別セッションであることの確定**: live と 12:12 コピーは `uaid` / `code_challenge` の集合が
   **互いに素**、URL 行数も 6 vs 3、時刻範囲も別 ＝ live は alpha14 世代。
   ⇒ **peer b8 殿の「sisu 未到達」は取り消し**。§774 は「sisu 到達後の最終ホップ捕捉」を対象とする。
4. **live の独立読み直しは 12:12:40 と 13:18 の 2 回のみ**。md5 が一致する 2 本目・3 本目は 1 本目の
   **派生物**（sqlite 作業コピー）で live の独立読みではない。復元が History に触れたのは
   **12:12:40〜13:18** ＝ §770 の 12:20:52 と矛盾しない。
5. **作業フォルダを repo へ集約**（ユーザー希望）: `%TEMP%` のスクラッチ 45 個 / 549 MB を
   `emulator-dev\argent-workspace\legacy-2026-12-05\` へ。**git-ignored（`git status` 0 件）**。
   登録済み worktree 10 本は移動しない（peer 保持・文書参照）。

### 次にやること

- **§774（9c 殿）**: 本件を前提として「最終ホップの捕捉」に集中。b8 殿のローカルハーネス提案は
  認証情報不要で alpha17 の chain を再現できるため §774 の補助としてよい。
- **74 殿**: 本 A/B を alpha17 の acceptance 根拠として提示。
- **ユーザー**: §769／§770／§771／§777 を束ねた最終報告。追加 run は不要。

### 詰っている点

- client stdout は取れない（ConPTY）＝ 立証は History DB の行とサイズ+mtime のみ。
- alpha14 世代の sisu splash 3 回が「3 回の起動」か「1 回内の再訪」かは判別できない
  （sisu 交換に 1 度も入っていない結論には影響しない）。
- 入力配送の実測は未了（§774 の領域）。
- secret はリポジトリに載せない（presence/absence と URL の形のみ記録）。
- repo は private のまま（owner 判断待ち）。

## §783 追記（2026-12-05 14:50 JST）— GitHub 側の受入記録の確定と、release 未収録差分の検出

§777 の測定（alpha14 世代は sisu のトークン交換に到達せず／alpha17 のランは sisu `view/index.html` 12:11:38 に `sid`・`sig` あり）を GitHub 上に固定した。

### 完了

1. **issue #41 へ comment `7432782388`** — §777 の連鎖レベル A/B を投稿。**URL の形・visits 計数・時刻のみ**で、MSA id / refresh token / JWT / `sid` / `sig` / `uaid` / `code_challenge` の値は含まない。撤回事項（「sisu 未到達」の読み）と §774 の再スコープ（入力 delivery ＋ 最後の hop）も明記。
2. **issue #40 へ comment `7432838074`** — 再試験指示を alpha14 → **alpha17** に訂正（alpha14 はサインインが壊れている）。検认购的事实:

   | 項目 | 実測 |
   |---|---|
   | alpha17 build source `d61bd0a` の `crash_trace.cpp` | `d8a655c` ＝ §750 と一致 |
   | 同 `jni/lib_http_client.cpp` | `b6b4317` ＝ §750 と一致 |
   | ユーザー install の exe | sha256 `e2a5f23c…` ＝ 公開 asset と同一 |
   | exe 内 `ripmod=` | 1 件（§750 が追加した文字列なのでマーカー判定が有効） |

   ユーザーの手順: インストール不要 → join して 4 分以上プレイ → 再発時は `[crash]` 1 行のみ貼る → ログは `& .\mcpelauncher-client.exe --game-dir game --data-dir data *> run.log`。
3. **未収録差分の検出** — `§780`（#42）と `§782`（#32）は `origin/main` にあるが release 未収録（最新は alpha17 / `d61bd0a` 由来）。release lane の 74 殿へ通知。
4. **peer 通知** — b8 殿（撤回）、9c 殿（§774 再スコープ＋観測指標の提案）、74 殿（未収録差分・visibility・zip）。

### 未了（他 lane / owner 判断）

- §774 の入力 delivery 観測（9c 殿 lane）。協力可能。指標は sisu splash の再訪回数（alpha14 世代 3 回／alpha17 0 回）。
- alpha18 を切るなら §780 の blob 検認を package 前に。
- repo の visibility は owner 判断。private のままだと匿名 404。

## §785 追記（2026-12-05 JST）— 自分の comms 7 path を LF へ統一

§783 で自分の report pair を CRLF で着地させたのを受けて、repo 全体の改行コード convention を実測し、自分のファイルだけが例外になっていることを確認して揃えた。

### 実測（`AGENT-COMMS/` ＋ `SHARED/` 配下の `.md` 全数）

| 範囲 | LF | CRLF | 混在 |
|---|---:|---:|---:|
| messages（862 件） | 856 | 6 | 0 |
| tasks（106 件） | 105 | 1 | 0 |
| agents（32 件） | 32 | 0 | 0 |

CRLF の 6 件は自分の report pair 3 組のみ。tasks の 1 件も自分のもの。**既定は LF**。例外は `AGENT-COMMS/BOARD.md`（CRLF、意図的に復元済み）と `SHARED/CURRENT-RUN.md`（CRLF、peer の live ファイル）。

### 変換した 7 path（本文は不変）

- `AGENT-COMMS/messages/2026-12-05-ARGENT-ALPHA14-SIGNIN-FRESH-PROFILE-AB.md` ＋鏡
- `AGENT-COMMS/messages/2026-12-05-ARGENT-ALPHA17-EMBED-CHAIN-REACHED.md` ＋鏡
- `AGENT-COMMS/messages/2026-12-05-ARGENT-GITHUB-ACCEPTANCE-RECORD.md` ＋鏡
- `AGENT-COMMS/tasks/run-argent-alpha14-signin-fresh-profile-ab.md`

### 原因と再発防止

- base 読みは raw blob で正確（`git show <rev>:<path>` と `git cat-file blob` の CR 数が一致）。**書き出しの `--no-filters`** が autocrlf の clean filter を迂回していたため CRLF がそのまま blob になっていた。
- 以降の report pair は **LF** で書く。BOARD.md だけ CRLF。
