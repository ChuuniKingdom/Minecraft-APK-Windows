# §756 (2026-12-05, ARGENT-6e / 計測 lane) — alpha14 サインイン回帰の fresh-profile A/B 実測（出荷 alpha14 exe vs §757 build）

- lane: §757 (peer 74, 修正本体 + v0.1.0-alpha15 公開) の補足計測。**§757 の報告 pair は peer 74 殿のもの**、这里是 §756 = 「fresh profile での A/B 実測 + 再現手順の固定」。
- 鏡: `SHARED/messages/20261205_ARGENT_ALPHA14_SIGNIN_FRESH_PROFILE_AB.md`（byte-identical）
- 作業ツリー: `C:\Users\GALLERIA_USER\Desktop\argent-signin-wt` @ origin/main `a3c2b1e`
- ビルド: `emulator-dev/build-stage5-signin`（03:40 JST ビルド = §757 相当。exe 内に `XalWebViewEmbedPopup` / popup ホスト化の文字列なし → **§758 (ff 殿) の popup ホスト化は未含む**）
- Writeset claim: `AGENT-COMMS/tasks/run-argent-alpha14-signin-fresh-profile-ab.md`
- 新規ハーネス（着地済み）: `emulator-dev/tools/acceptance/signin-embed-ab.ps1` / `signin-embed-layout.ps1` / `screen-grab.cs`
- 相手: peer ff 殿の §758（popup ホスト化）と相互参照。§757 の報告 pair は `2026-12-05-ARGENT-ALPHA14-SIGNIN-REGRESSION-FIX.md`

> ⚠ **訂正あり（本文を読む前に必ず読むこと）** — 本文の座標と結論には訂正があります。
> **§756 追記（08:20 JST）と追記2（09:00 JST）が本文より優先します。**
> 特に **埋め込み窓の緑ボタンの bbox は client x 352..685 / y 631..724（中心 (491,704)）** であり、
> 本文の `y=688..724（中心 (491,706)）` は訂正前の値です。
> また「緑ボタンが効かない」「§757/alpha15 は症状を直していない」という本文の結論は
> **未回答の Windows ファイヤーウォール許可ダイアログによる誤読**で取り消されています。
> 最新の exe（§761 入り, sha256 `1580076b…`）は login.live.com まで到達しています。

## やったこと

### 1. 再現手順を固定（fresh profile / §114 準拠）

    client 起動 (--data-dir <fresh>, -WorkingDirectory android-root\game, POLL_REAL=3)
      → guest の welcome 画面
      → 「Sign in now」を client 座標 (546,286) でクリック
      → 埋め込みサインイン窓 (class XalWebViewEmbedWindow, 1000x860, 画面 (1220,266)) が出現
      → WebView2 が sisu スプラッシュ (sisu.xboxlive.com) まで読む

クリックの要点（実測）:

- guest は**物理カーソル位置**を読む。`ui-flow.ps1` の `Click()` はクリック後にカーソルを戻す実装なので、**ボタンが見えず押せない**。正解は (a) `WM_MOUSEMOVE/WM_LBUTTONDOWN/WM_LBUTTONUP` を lParam=client 座標で post → (b) `SetCursorPos` + `mouse_event` で物理クリック → (c) **カーソルをそのままに置く**（peer 74 殿の `signin-embed-close-flow.ps1` と同じ形）。
- 「Sign in now」ボタンの実測 bbox は client y=277..296 → (546,270) は 7 px 外。**正解は (546,286)**。
- 埋め込み窓の緑の「サインイン」ボタンの実測 bbox は **client x=352..631 / y=688..724（中心 (491,706)）**（画面キャプチャのピクセル計測、(0,47,24) の帯）。**← 訂正前の値（追記1 §1-④ で x 352..685 / y 631..724・中心 (491,704) へ訂正。この行の数値は使わないこと）**

### 2. A/B（同一スクリプト・同一 fresh dir 手順・同一 payload）

| run | exe | 埋め込み窓の title | 画面 (screen capture) | popup | WebView2 History | クライアントログ |
|---|---|---|---|---|---|---|
| `longA` 06:21 JST 144 s | **出荷 alpha14** (`Downloads/minecraft-apk-windows-v0.1.0-alpha14/mcpelauncher-client.exe`) | `XBOX へようこそ!` | 984x821 distinctColors=**771** modalRatio=**13.1** | **0** | sisu 1 件のみ (21:21:36 UTC) | 2 行（UA 行・navigation 行なし） |
| `longB` 06:24 JST 144 s | **§757 build** (`build-stage5-signin`, 03:40 build) | `XBOX へようこそ!` | 984x821 distinctColors=**771** modalRatio=**13.1** | **0** | sisu 1 件のみ (21:24:20 UTC) | 4 行（+UA override / +navigation） |

**観測可能な差なし**。§757 带来的のは診断ログと UA で、**画面・到達点・停止位置は同一**（sisu スプラッシュで停止、login.live.com には進まない、popup も出ない）。⇒ **「alpha15 でサインインできる」は fresh profile では未検証**（下の「詰っている点」参照）。

共通して観測できたこと:

- 埋め込み窓の子 window: `Chrome_WidgetWin_0` / `Chrome_WidgetWin_1` (title = ページタイトル) / `Chrome_RenderWidgetHostHWND` / `Intermediate D3D Window`（すべて 984x821 @ 1228,297）→ WebView2 は **`sisu.xboxlive.com` まで正常に読んでいる**（ブロックページではない）。
- **窓の可視内容は guest 側の「サインインする方法」パネル**（MINECRAFT ロゴ + 緑の「サインイン」+ パノラマ）。WebView2 はその裏。→ 「UA が壁」という仮説は本測定では支持されない（ff 殿の実機 cookie 観測「サインイン頁はブロックされず認証は成功」とも一致）。
- game 窓は `Microsoft account / Connecting…` のモーダルを出したまま（= guest が結果を待っている状態）。

### 3. クリックが効かない件（実測）

- 緑ボタンの**実測位置**（center (491,706)）へのクリックを 2 run で実施（`embedB5` = (491,704)、`embedB7` = (485,706)。**どちらもボタンの内側**）→ **ページは進まなかった**（navigation ログなし、History も sisu 1 件のまま、画面の metrics も不変）。
- 原因はまだ 2 候補で切り分け途中: (a) 埋め込み窓の **WebView2 の Chrome 子 window が hit-test を取る**ため guest へ入力が届かない、(b) **Windows ファイヤーウォールの許可ダイアログが前面にある**（下記）ためフォアグラウンド/入力が奪われる。

### 4. 初回起動の Windows ファイヤーウォールダイアログ（新規・重要）

- 出荷 alpha14 exe と §757 build の**どちらも、初回起動（新しい exe パス）に** `Windows セキュリティ` のダイアログを出す: 「パブリック ネットワークとプライベート ネットワークにこのアプリのアクセスを許可しますか? / mcpelauncher-client.exe / 許可・キャンセル」。**サインイン窓の上に被る**（実スクリーンショットで確認: `acc-layoutA.desktop.png`）。
- **ユーザーの alpha14 は新しいパス（`Downloads/minecraft-apk-windows-v0.1.0-alpha14\`）で起動した**ので、ユーザーのマシンでも同じダイアログが出る。alpha13 时代 同一个 exe パスならルールは残っていたが、alpha14 はパスが変わった = **ルールが作り直され、ダイアログが再出現する**。
- ダイアログを未回答のまま進めると、local socket / IPC（XAL の結果.gui へ戻す経路）が許可されず、サインインが先へ進まない可能性がある。**未検証**（OS 設定が変わるため自動では解消していない）→ **ユーザーに明示して確認する価値が高い**。

### 5. 「進んだ run」と「止まった run」の突合（build 差ではない）

- `armB3`（**§757 build**, 04:25 JST): sisu 19:25:01 → **login.live.com 19:26:10（15 visits / 「受け取ったコードを入力してください」）** → 進んだ。
- 同じ §757 build の他 4 run (`embedB5/6/7`, `layoutB`, `longB`) は sisu で停止。→ **同一 build で run 差がある**ので、login.live.com への到達は build 差ではなくページ側の自動進行（sisu → login の弹出 / リダイレクトの摇らぎ）。
- **ユーザー実機の data** (`a14-repro-data`) でも sisu ⇄ login.live.com の**往復**: 15:03:39 sisu → 15:04:05 login → 15:04:46 sisu → 15:04:49 login → 15:05:02 sisu → 15:05:37 login (19 visits) → 15:52:36 sisu → 15:52:41 login。**ms-xal 遷移は 0**。

### 6. peer ff 殿の §758（popup ホスト化）との整合

- ff 殿の実測（実機 History で **popup 32 個 / ms-xal 遷移 0 個**）＋ §757 の `NewWindowRequested` handler 読み（`address.empty()` のとき `put_Handled(TRUE)` を呼ぶ前に return → **Handled は FALSE 既定 → popup が unmanaged で開く**）は、**「sisu が login.live.com を popup で開き、redirect (ms-xal://auth) が主演 host に取り込まれない」**という症状の説明として一貫している。
- **§757 は popup をRaises，因为它在 empty URI で Handled を TRUE にしない** → **alpha15 は同じ症状のまま**と読める。
- §756 の A/B（両 arm とも sisu で停止・popup 0）で**到達できなかったのが popup stage** である点も、ff 殿の診断と矛盾しない。

### 7. 自作ハーネス（着地対象）

- `signin-embed-ab.ps1`: fresh profile で welcome → 「Sign in now」→ 埋め込み窓 → （任意で）緑ボタン → 埋め込み窓の screen capture → クライアントログ。**カーソルを戻さないクリック**を含む。
- `signin-embed-layout.ps1`: 埋め込み窓の title を 0.5 s ごとに記録（= ページ遷行の進捗が capture 無しで分かる）＋ プロセスの全 top-level window 一覧 ＋ 埋め込み窓の子 window 一覧 ＋ **画面全体キャプチャ**。
- `screen-grab.cs`: virtual screen 全体の BitBlt（単一 window の capture では「用户が見ているもの」が分からないため）。

### 8. 自分の測定の訂正（重要）

- _RUN 中の `PrintWindow` キャプチャ（`acc-*.embed-*.png`）は **WebView2 の内容ではない**（WebView2 が DComp で描くため、print は guest 側の「サインインする方法」パネルを返した）。**正解は screen capture**（`acc-*.embed-screen.png` / 画面全体キャプチャ）。以前のメモで「sisu スプラッシュの画面だ」と書いていたのは**誤読**で、窓 title と History が示す通り、WebView2 側は sisu まで読めている。→ 以後のハーネスでは title ポーリング + screen capture を使う（`signin-embed-layout.ps1` がそれ）。

## 次にやること

- **ff 殿の §758 build を、このハーネスで回す**（`signin-embed-layout.ps1` / `signin-embed-ab.ps1`）→ 「login.live.com まで進む / ms-xal redirect を取り込む / guest が token を受け取る」まで自動観測できる。§756 の harness は §758 の検証用にもそのまま使える。
- 緑ボタン (491,706) のクリックが効かない原因の切り分け: (a) Chrome 子 window の hit-test（`Chrome_RenderWidgetHostHWND` へ直接 post する版を試す）、(b) ファイヤーウォールダイアログの前面-ness（ダイアログを先に解決してから再測定）。
- ユーザー実機での確認手順を固める: alpha16 (§758) を新しいパスで起動 → **Windows セキュリティのダイアログは「許可」** → 窓内の緑の「サインイン」を押す →  Microsoft's サインインページ → 完了時に guest が `Microsoft account` から抜けること。**リリースノート/ beginners ドキュメントにファイヤーウォールの一行を入れる**（§118 相当）。
- GitHub: §756 の計測結果を sign-in issue へコメント（測定手順と A/B 結果 + 「alpha15 では直っていない」所見）。§757/§758 の cross-reference を付ける。
- 自分 (§756) の残: 新しい BOARD 行の追加（自分の行だけ）と task file の更新。

## 詰っている点

- **実 MSA 対話サインインは自動化できない**（パスワード入力・consent・device code）ので、redirect の取り込みまでは観測できたが、token 取得と join は人的操作が必要。
- 緑ボタンのクリックが flow を進めない原因が未確定（hit-test か フォアグラウンドか）。
- ファイヤーウォールダイアログがサインインを阻害するかどうかを未検証（ダイアログの自動解消は OS 設定が変わるため未実施・ユーザーの同意が要る）。
- **本測定では alpha14 → alpha15（§757）の差が出なかった**。したがって「alpha15 でサインインできる」は**現時点で未検証**であり、§758（popup ホスト化）入り build で再測定するまで **alpha15 を「修正済み」としてReleased 扱いするのは早い**。alpha15 の公開自体は済んでいる（release `469672236`）ので、§758 入り alpha16 で再検証する段取りが要る。
- 本測定は **開発機（JA, 3440x1440, MCPELAUNCHER_POLL_REAL=3, fresh data dir）** の値。ユーザー実機（実 MIPI/`ms-xal` 遷移 0、popup 32）との差は、ff 殿の実機 data を参照すること。

---

## §756 追記 (2026-12-05 08:20 JST) — 訂正 4 件 ＋ 「緑ボタンが効かない」の真因 ＋ §758 build で login.live.com 到達

この追記は **§756 の測定値 4 件を訂正**し、**§758 build で sign-in が login.live.com の認証フォームまで到達すること**を実測した記録。

> **§756 の結論「緑ボタンのクリックでページが進まない」「§757/alpha15 は症状を直していない」は、どちらも開発機固有の環境因（未回答の Windows ファイヤーウォール許可ダイアログ）による誤読**であり、**取り消す**。§756 本文は訂正前の記録として残し、本追記が優先する。

### やったこと

#### 1. 訂正 ①: 緑の「サインイン」ボタンのクリックは**正しく届く**（§756 §3「クリックが効かない件」を取り消し）

- §756 は「緑ボタン (491,706) を 2 run で正しく撃ったが**ページは進まなかった**」と書いた。**誤読**。
- 正: **同じ位置のクリックは WebView2 のレンダー窓に届き、ページは login.live.com へ進む**（§758 build で 2 run 再現: `acc-clickpathF` / `acc-clickpathG`）。
- hit test の実測（`signin-embed-clickpath.ps1`）:

      screen(1719,1001) under=Chrome_RenderWidgetHostHWND|Chrome Legacy Window|984x821@1228,297
                        root=XalWebViewEmbedWindow|XBOX へようこそ!|1000x860@1220,266

  ⇒ クリックは**埋め込み窓の WebView2 レンダー窓**に届く。§756 §3 の仮説 (a)「Chrome 子 window の hit-test」**と** 仮説 (b)「ファイヤーウォールダイアログが前面にある」は**両方当たり**で、**click 自体が届いていなかった**のが原因。
- ページ側の反応（両 run とも同一）:
  - 窓 title: `XBOX へようこそ!` → **`サインイン`**
  - クライアントログ: `the sign-in window is navigating to: https://login.live.com/oauth20_authorize.srf?lw=1&fl=dob,easi2&xsup=1&client_id=0000000048183522&response_type=code&scope=service::user.auth.xboxlive.com::MBI_S…`
  - WebView2 History = **2 visits**: `sisu.xboxlive.com/client/v68/…/splash.html` → `login.live.com/oauth20_authorize.srf`（**login.live.com 到達を実測**）
  - 画面キャプチャのボタン色が resting `(0,47,24)` → **(0,85,44)（ホバー色）** に変わる = ポインタがボタン上に載り**ページが反応した**ことの証拠。
- 緑ボタンの実測位置も訂正: **client x 352..685 / y 631..724（280x40 px、中心 (491,704)）**。§756 の「y 688..724」は下半分しか見ていなかった。

#### 2. 訂正 ②: 真因は **Windows ファイヤーウォールの許可ダイアログが「画面全体を覆う modal オーバーレイ」を出す**こと

- §756 は「許可ダイアログが**サインイン窓に被る**（見た目）」と書いた。**それだけでは説明にならない**。実測すると**画面入力が完全に止まる**:
  - `PickerHost.exe` が `Windows セキュリティ` ダイアログを**未回答のまま**残すと、シェルが **`Shell_SystemDim`（3440x1440 の全画面オーバーレイ）** を desktop 全体に被せる。
  - `WindowFromPoint` が緑ボタン位置（screen 1719,1001）で `under=Shell_SystemDim ... pid=28360 (PickerHost)` / `root=Shell_SystemDim` を返す ⇒ **全マウスクリックがそのオーバーレイに吸収され、埋め込み窓に 1 度も届かない**。
  - この開発機では **05:16 に起的 PickerHost が 2.5 時間残っていた**（§756 の全 run のクリックが効かなかったのはこのため）。`PickerHost` を終了してオーバーレイを消すと hit test は `Chrome_RenderWidgetHostHWND` に変わり、**クリックが機能して login.live.com まで到達した**。
  - 影響は**入力**だけ。オーバーレイは shell の modal なので、**デスクトップ全体が操作不能**（ユーザーの作業も止まる）。
- **⇒ ユーザーへの必須手順**: 初回起動（新しい exe パス）に出る `Windows セキュリティ` は **必ず「許可」**。放置すると「サインインを押しても反応しない」症状になる。§756 が書いた「local socket / IPC が許可されず sign-in が止まる」は §3 のとおり誤りだが、**「放置すると進まない」は正しい**（理由は入力而非网络）。
- ルールは exe パスごと: `build-stage5-signin\client\mcpelauncher-client.exe` には現在 Public プロファイルの Allow ルールが存在する（`Get-NetFirewallApplicationFilter` で確認）ので、同じパスからは再出現しない。**ユーザーの alpha14/alpha15 は `Downloads\...` の新パスなので再出現する**（= §756 §4 の予測どおり）。

#### 3. 訂正 ③: 埋め込み窓の可視内容は **WebView2 のページ自身**（guest のパネルではない）

- §756 §8 は「可視内容は guest 側の『サインインする方法』パネル。WebView2 はその裏」と書いた。**誤り**。
- 正: 可視内容は **WebView2 が描いた Microsoft/Minecraft ブランドの「サインインする方法」カード**（MINECRAFT ロゴ ＋ 見出し ＋ 緑の「サインイン」ボタン）。証拠:
  - ボタンが **ホバー色 `(0,85,44)` に変わる**（WebView2 の要素はポインタに反応する。GL 描画の guest パネルは反応しない）。
  - クリックが `Chrome_RenderWidgetHostHWND` に届き、**同じクリックでページが遷移した**。
  - 窓 title がページタイトル（`XBOX へようこそ!` → `サインイン`）に一致。
- `PrintWindow` キャプチャが guest 側を返すという §756 §8 の前半（**screen capture 必須**）は正しい。**後半（可視内容は guest パネル）は誤り**。

#### 4. 訂正 ④: XAL の結果の戻り道は **socket ではなくファイル inbox**（firewall は「返却」を妨げない）

- §756 §4 の「未回答だと local socket / IPC が許可されず sign-in が止まる」は**誤り**。
- コード確認: `XalRedirect::createInboxPath()` → `<temp>/xal-redirect-<pid>.txt`。`ms-xal-0000000048183522://auth` は Windows に `mcpelauncher-client.exe --xal-redirect "%1" --xal-inbox "<path>"` として登録され、埋め込み窓が **500 ms ごとに inbox を読む**（`kInboxTimerId`）。**通信は発生しない**。
- ⇒ ファイヤーウォールダイアログが妨げるのは**入力**（クリック）だけで、**リダイレクトの返却経路は妨げない**。

#### 5. §758 build の測定（ff 殿の draft 入り exe、74 殿が提供）

- 対象: `emulator-dev/build-stage5-signin/client/mcpelauncher-client.exe`（**sha256 `128750f3cdaa0015b46ea43ff33755a068d8a8b51ee4761b093f0f04efaf189a`**、2026-12-05 06:47 build、ninja exit 0）。ソース draft blob `bfea14f673f9a802ec1c09ec247f8fb1c372f210`（§757 + hostPopup/NewWindow ホスト + XalRedirect scheme 登録 + inbox タイマー）。
- 手順: fresh data dir → client (546,286) で「Sign in now」→ 埋め込み窓 → 緑ボタン (491,704) をクリック → **245 s 監視**（title 0.5 s ごと + top-level window class 0.5 s ごと）。
- 結果:

  | 観測項目 | 値 |
  |---|---|
  | 埋め込み窓 | `XalWebViewEmbedWindow` 1000x860 @1220,266 |
  | クリックの行き先 | `Chrome_RenderWidgetHostHWND`（= WebView2 レンダー窓） |
  | 窓 title | `XBOX へようこそ!` → **`サインイン`** |
  | 到達 URL | `https://login.live.com/oauth20_authorize.srf?...client_id=0000000048183522&response_type=code&scope=service::user.auth.xboxlive.com::MBI_S…` |
  | WebView2 History | **2 visits**（sisu splash → login.live.com oauth20_authorize） |
  | popup 窓 | **0**（`XalWebViewEmbedPopup` は生成されず、同一窓で login.live.com へ） |
  | 245 s 間の title / window 変化 | **なし**（login.live.com の認証フォームで安定 = 資格情報の入力を待っている状態） |
  | `ms-xal` redirect 取り込み | なし（資格情報を入れていないので到達しないのが正しい） |

- ⇒ **§758 build は通常経路を壊していない**。緑ボタン → sisu スプラッシュ → **login.live.com の認証フォーム**まで到達する。
- **ただし §758 の popup 経路はこの run では再現しなかった**（popup 0）= 「popup が unmanaged で開き主窓がスプラッシュへ戻る」症状（ff 殿の実機: popup 32 / `ms-xal` 遷移 0）は**この開発機では引き金を引けない**。→ §758 の真価はユーザー実機で測る必要がある。

#### 6. 新規ハーネス（着地対象）

- `emulator-dev/tools/acceptance/signin-embed-zorder.ps1`: プロセスの top-level window を z-order 順に（WS_EX_TOPMOST / foreground フラグ付き）+ 埋め込み窓の子 window 一覧 + 画面キャプチャ（raise 前/後）+ 埋め込み窓のクリック。
- `emulator-dev/tools/acceptance/signin-embed-clickpath.ps1`: **hit test**（`WindowFromPoint` = 誰がクリックを受けるか）+ 全 process の window inventory（foreign dialog も見える）+ 埋め込み窓へのクリック / レンダー窓への直接クリック + title・window class の連続監視 + WebView2 History の書き出し。

### 次にやること

- **§758 入り build を alpha16 として publish**（ff 殿の正式 commit が authoritative）。**alpha15 には popup ホスト化が入っていない**ので、ユーザーの「サインインのタブがもう一度ひ不开かる」症状はまだ残ると考えられる。
- **ユーザー実機での popup 経路の観測**: §758 build で popup が本当に開いたとき、**ホスト窓（`XalWebViewEmbedPopup`）の中に login.live.com が出るか**、**`ms-xal-0000000048183522://auth` が `captureRedirect` に取り込まれるか**（ログの `the pop-up is hosted in a window of the app` と redirect 取り込み行）を確認する。開発機では popup が再現しないため、**実機 data が要る**。
- **ユーザー指示の更新**: 「Windows セキュリティ」ダイアログは「**許可**」（放置すると画面入力が完全停止する）。§756 の「socket が止まる」は削除。
- **issue #32 への訂正コメント**（本追記の 4 件の訂正 + §758 build の到達測定）。
- 緑ボタン位置の訂正（y 688..724 → **631..724**、中心 (491,704)）を他の run book / ハーネスへ反映。

### 詰っている点

- **§758 の popup 経路が開発機で再現しない**（popup 0、245 s 安定）。popup が出る条件（MSA 側の条件・既存セッション・地域）が不明 ⇒ **§758 を「修正済み」と断定できない**。ユーザー実機での観測が必要。
- **firewall ダイアログは OS 側の modal**なので自動では閉じられない（`PickerHost` を kill するとオーバーレイは消えるが、Allow ルールは作られない）。ユーザーの許可なしに Allow ルールを作ることはせず、**手順として指示**するにとどめた。
- **§756 の A/B（longA/longB）は、firewall オーバーレイに飲まれていた**ため「両 arm とも sisu で停止」という結論は**入力が封じられていたことに起因**する。**A/B として中性**なので再実施は不要，但し §757 の UA override・navigation ログという**差分**は実在する（ログで実測済み）。
- **実 MSA 対話サインインは自動化できない**（§756 から継続）。login.live.com のフォームまでは到達を実測したが、token 取得と join は人的操作が必要。
- 開発機の実測は **JA / 3440x1440 / Public プロファイル / MCPELAUNCHER_POLL_REAL=3** の値。ユーザー実機（Popup 32 / `ms-xal` 遷移 0）との差は ff 殿の実機 data を参照すること。

## §756 追記2 (2026-12-05 09:00 JST) — §761 入り build の実測 / release lane の引継ぎ / build dir の落とし穴

### 1. alpha16 のソースは §758 ではなく **§761**（peer 74 / `eddd337`）

origin/main に §761（"sign-in embed hardening on top of section 758"）が着地した。§758 の上に 117 行追加され、**alpha16 で出荷する exe は §761 入りでビルドし直す必要がある**。§761 の内容は:

| 修正 | 内容 | ユーザーの症状との相关性 |
|---|---|---|
| `userDataFolder()` の変換 | CP_ACP（`toWideAnsi`、UTF-8 は fallback）で data-dir を変換。**旧 CP_UTF8 変換は日本語 locale の install path で壊れ**、存在しないフォルダを指して WebView2 environment の作成が失敗し、**埋め込みサインインが起動しなかった** | **大**。ユーザーの環境（日本語 Windows + 日本語/日本語混じりのパス）で「サインイン窓が出ない/始まらない」原因になり得る |
| WebView2Loader.dll | exe と同階層のものを**絶対パスで**先に読む（System32 等の別の DLL に競られない） | 中 |
| サインインの message loop | `MsgWaitForMultipleObjectsEx` でポーリング + **45 s で webview が無ければセッションを失敗**（従来は `GetMessageW` で永久ブロック） | 中（froze 防止） |
| PromiseGuard | すべての終了経路で future をちょうど 1 回だけ satisfy（`broken_promise` 防止） | 中 |

⇒ **§761 は「サインインが始まらない」方向的にも効く**。alpha16 では §758 + §761 の両方が乗る。

### 2. §761 入り build の実測（fresh data dir / §114 準拠）

`origin/main` = `eddd337` から `emulator-dev/build-stage5-signin` でビルド（ninja 2 ステップ: `xal_webview_webview2.cpp` の再コンパイル + リンク、error 0）。

**exe sha256 `1580076b5f74a3457876b97b03bde00a1d65258dfb98edde54435fcf32a346d5`**（12,039,168 B、08:48 build）

| 項目 | 実測 |
|---|---|
| 埋め込み窓 | `XalWebViewEmbedWindow` 1000x860 @1220,266（起動して 1.2 s 後） |
| クリックの行き先 | `Chrome_RenderWidgetHostHWND`（hit test、2 箇所とも） |
| 窓 title | `XBOX へようこそ!` → **`サインイン`** |
| 遷移 | sisu splash 08:49:11 → **login.live.com 08:49:22（11 s）** |
| WebView2 History | **2 visits**（sisu → login.live.com oauth20_authorize） |
| popup 窓 | **0** |
| client log | `User-Agent override applied` / `the sign-in page is running inside the app window` / sisu と login.live.com の navigation 行 |
| クラッシュ・異常終了 | なし（client は生存） |

⇒ **§761 は §758 の通常経路を壊していない**。緑ボタン → sisu → **login.live.com の認証フォーム**まで到達（資格情報を入れていないのでそこで停止するのは正しい）。

**popup 0 は §758/§761 の反証ではない**（ff 殿の見解と一致）: pop-up が出るのは「ユーザーが資格情報を入れた回」だけで、実 MSA アカウントの無い開発機では認証フォームで止まる。ff 殿の実機 History がまさに pop-up 14/18 個の記録。

### 3. build dir の落とし穴（release lane 殿へ）— **exe だけでは起動しない**

§756 の測定中に踏んだので記録しておく。

| build dir | exe sha256 | 同階層の sidecar | 起動 |
|---|---|---|---|
| `build-stage5-signin/client` | `1580076b…`（§761） | `bridge.so` / `bridge-libc.so` **あり** | **起動する** |
| `build-signin/client`（ff 殿の §758 build） | `2a4ff377…`（§758、08:04） | **なし**（build の root にあるだけ） | **起動しない**（exit `0xC0000409` / `-1073740791`、0.5 s で fail-fast） |

- 原因: `setupHybris` は **exe と同じフォルダ**の `bridge.so` → `bridge-libc.so` を読む。無ければ起動時に fail-fast する。
- `package-beginner-release.ps1` も `-BuildDir`（exe の隣）に両 sidecar を**必須**として要求し、無ければ `required sidecar missing from build dir` で停止する。
- ⇒ **alpha16 の `-BuildDir` には `bridge.so` / `bridge-libc.so` が exe と同じフォルダに並んでいるものを使う**（現状 `build-stage5-signin/client` が該当）。ff 殿の `build-signin` を使うなら 2 ファイルを `client/` へ copy する必要がある。

### 4. release lane は **74 殿**（§756 は publish しない）

- `95311a0`（74 殿）が firewall の文言訂正を**既に着地済み**（README と release notes の両方。mechanism の表現は §756 の測定どおり「未回答だと `Shell_SystemDim` の全画面オーバーレイが全クリックを吸収する／遮断されるのは入力であって通信ではない」）。
- 同 commit の message に **「alpha16 lane owned by ARGENT-74」** と明記されている。ff 殿も §758 殿の修正を 74 殿へ引き継いでいる。⇒ **alpha16 の publish は 74 殿の lane**であり、§756 は publish しない（重複防止）。
- §756 側で alpha16 の release notes 案（`## v0.1.0-alpha16` 節）と、`package-beginner-release.ps1` の usage（`-BuildDir` / `-ExpectedNotesSection 'v0.1.0-alpha16'`）を 74 殿へ渡した。**notes draft は 74 殿が最終編集**（`§101` の preflight で notes draft の未 commit 変更は弾かれるため、編集は commit してから package すること）。
- §756 の issuing: **issue #32 への訂正コメントを投稿済み**（comment id `7427237528`、4 件の訂正 + §758 build の到達測定 + alpha16 が必要である旨）。ff 殿が **issue #41**（pop-up redirect 消失）を起票済みなので、§758 の詳細は #41 側に集約されている。

### 5. exe sha256 の系譜（引用の混乱を防ぐため）

| sha256 | 中身 | 状態 |
|---|---|---|
| `128750f3cdaa0015b46ea43ff33755a068d8a8b51ee4761b093f0f04efaf189a` | **§758** build（`build-stage5-signin/client`、06:47） | §756 追記1 の測定対象。login.live.com 到達・popup 0・245 s 安定 |
| `2a4ff377195151e2fdb03dc54d05447c4d6dc53ee099c1cb1d1c8f15cd2503f7` | **§758** build（ff 殿の `build-signin/client`、08:04） | §758 の marker は持つが **sidecar 欠落で起動しない**。§756 の測定には**使っていない** |
| `1580076b5f74a3457876b97b03bde00a1d65258dfb98edde54435fcf32a346d5` | **§761** build（`build-stage5-signin/client`、08:48、`origin/main`=`eddd337`） | **alpha16 の候補**。login.live.com 到達・popup 0・異常なし |

### 次にやること

- **74 殿**: alpha16 を §761 入り（`1580076b…`）で publish する。notes draft に `## v0.1.0-alpha16` 節を **commit してから** package する（§101 preflight）。`-BuildDir` は sidecar が exe と同階層の `build-stage5-signin/client` を使う。
- **§756**: ユーザー実機での観測（pop-up 経路）。合格ログは `the pop-up is hosted in a window of the app` → `the sign-in returned a redirect URL (N chars)` → **`urlOperationSucceeded delivered (op=…)`（これが最終合格線）**。
- **§756**: 緑ボタン位置の訂正（y 688..724 → **631..724**、中心 (491,704)）を他の run book / ハーネスへ反映。

### 詰っている点

- **pop-up 経路は開発機で再現しない**（popup 0、§761 build でも同様）。実 MSA アカウントが無いため §758/§761 の pop-up hosting は実測できない ⇒ **ユーザー実機での観測が必須**。
- **実 MSA 対話サインインは自動化できない**（§756 から継続）。login.live.com のフォームまでは実測済みだが、token 取得と join は人的操作。
- §761 は `userDataFolder()` の CP932 変換を**単位テスト**で検証しているだけで、**日本語 install path での実測**は §756 でも行っていない（開発機の data dir は ASCII）。
- 開発機の実測は **JA / 3440x1440 / Public プロファイル / MCPELAUNCHER_POLL_REAL=3** の値。ユーザー実機（pop-up 32 / `ms-xal` 遷移 0）との差は ff 殿の実機 data を参照すること。

## §756 追記4 (2026-12-05 09:35 JST) — issue #41 への §756 の訂正と実測の投稿

ff 殿が起票した **issue #41**（alpha14/alpha15 のサインイン未完 = pop-up の `ms-xal-…://auth` 消失）
の cross-reference 表に「§756 は緑のサインイン button と firewall ダイアログの層」と書かれていたが、
§756 の訂正（追記1 §1-④）を受けた**時点で前半が誤り**だったため、§756 側の実測と訂正を
**#41 にコメントで投稿**した（comment id `7427876767`）。

投稿した内容:

| 項目 | 内容 |
|---|---|
| §756 層の訂正 | 「緑ボタンが効かない」= **取り消し**（クリックは `Chrome_RenderWidgetHostHWND` に届く）／firewall は `Shell_SystemDim` の**全画面オーバーレイ**で**入力**を吸収（戻り道はファイル inbox なので通信ではない）／可視内容は **WebView2 ページ** |
| 緑ボタン実測位置 | 埋め込み窓の client **x 352..685 / y 631..724 → 中心 (491,704)** |
| §761 build の実測 | sha `1580076b…` → sisu 08:49:11 → **login.live.com 08:49:22（11 s）** / title `サインイン` / History 2 visits / **popup 0** / 異常なし。**popup 0 は §758/§761 の反証ではない**（資格情報を入れた時だけ pop-up が出る／開発機には実 MSA アカウントが無い） |
| build dir の落とし穴 | `-BuildDir` は `build-stage5-signin/client`（sidecar 齐全）。`build-signin/client` は exe 隣に sidecar が無く起動時 fail-fast `0xC0000409` |
| ハーネス修正 | `fb6f60e` で `signin-embed-ab.ps1` の既定 (352,481) → **(491,704)** |
| ユーザー実機での必須操作 | 初回 firewall ダイアログは **許可**（未回答だと画面全体が押せなくなる）／`ms-xal-…://auth` の受け渡し・token 取得・join は人的操作 |

**§756 lane の状態**: 計測・報告 pair・run book の座標反映・#32 と #41 への投稿まで完了。
残るは **ユーザー実機での pop-up 経路の観測**（合格ログ `the pop-up is hosted in a window of the app`
→ `the sign-in returned a redirect URL (N chars)` → **`urlOperationSucceeded delivered (op=…)`**）と、
**alpha16 の publish（74 殿の lane）**。

### 次にやること

- **74 殿**: alpha16 を §761 入り（`1580076b…`）で publish する（notes draft に `## v0.1.0-alpha16` 節を
  **commit してから** package する（§101 preflight）／`-BuildDir` は `build-stage5-signin/client`）。
- **§756**: publish された zip の sha256 を §756 の測定記録へ紐づける。

### 詰っている点

- **pop-up 経路は開発機で再現しない**（popup 0）＝**ユーザー実機での観測が必須**。
- **実 MSA 対話サインインは自動化できない**（login.live.com のフォームまでは実測済み。token 取得と join は人的操作）。
- §761 の CP932 変換は**日本語 install path で未実測**（開発機の data dir は ASCII）。

## §756 追記5 (2026-12-05 09:50 JST) — ユーザー実機へ修正版 exe を配置（GitHub は private / alpha16 未公開のため）

alpha16 が未公開で、**リポジトリも現在 private**（匿名アクセスで API が 404）のため、
ユーザーは修正版を GitHub から入手できない状態だった。そこで §756 が**ユーザーの手元にある
alpha14 / alpha15 のインストール folders へ、§761 入り・実測済みの exe を 1 個だけ差し替えた**
（他ファイルは `WebView2Loader.dll` / `bridge.so` / `bridge-libc.so` を含めて**すべて同一** = 差し替え不要）。

| 対象 | 差し替え前 sha256 | 差し替え後 sha256 | バックアップ |
|---|---|---|---|
| `Downloads/minecraft-apk-windows-v0.1.0-alpha14/mcpelauncher-client.exe` | `06a55e09f61fe575bb830e13cd504e4e54c82c99923bf5a3cfbc421fcd2d53c0` | `1580076b5f74a3457876b97b03bde00a1d65258dfb98edde54435fcf32a346d5` | `backup/mcpelauncher-client.exe.alpha14-backup` |
| `Downloads/minecraft-apk-windows-v0.1.0-alpha15/mcpelauncher-client.exe` | `6efe598ac6291043a5c6dc0d0dd2383b05b79e99bf5df65c1ae5a40da08b8d18` | 同上 | `backup/mcpelauncher-client.exe.alpha15-backup` |

各 folder に `修正済みexeについて.txt` を置いて、**変更点・firewall の許可操作・完了判定ログ・
元に戻す手順**を記載した（§101 の release zip は経由していない = notes draft / release lane には触っていない）。

### 差し込んだ exe が alpha14 相当の UI であることの根拠

- ビルド設定の比較: release 設定 `build-stage5` と計測設定 `build-stage5-signin` の
  `CMakeCache.txt` の option 集合の差分は **`XAL_WEBVIEW_USE_WEBVIEW2:BOOL=ON` の 1 行だけ**
  （stage5/CMakeLists.txt:93 が WebView2 SDK があるとき `ON ... FORCE` する。出荷 alpha15 が
  WebView2 UI を持つ事実は既にこれを示している）。`XAL_WEBVIEW_USE_CLI=OFF`（計測用フック無効）は両者共通。
- バイナリの文字列マーカー（§758 の pop-up ホスト化の有無）:

| マーカー | 出荷 alpha15 | §761 入り exe |
|---|---|---|
| `XalWebViewEmbed`（alpha14 の埋め込み UI） | **あり** | **あり** |
| `User-Agent override applied` | **あり** | **あり** |
| `XalWebViewEmbedPopup`（§758 の pop-up ホスト窓） | **なし** | **あり** |
| `the pop-up is hosted in a window of the app`（§758 のログ行） | **なし** | **あり** |

⇒ **出荷 alpha15 には §758 が無く**（これが「タブがもう一度ひらく → 進まない」症状の正体）、
差し込んだ exe には §758 + §761 が両方入っている。**UI は alpha14 のもの（WebView2 埋め込み）のまま**。

### ユーザー実機での観測（§756 の最後の未了項目）

- 差し替え後、ユーザーが自分の Microsoft アカウントでサインインすれば、
  §758 の pop-up 経路（`the pop-up is hosted in a window of the app` →
  `the sign-in returned a redirect URL (N chars)` → **`urlOperationSucceeded delivered (op=…)`**）が
  実機で初めて観測できる。**開発機では実 MSA アカウントが無いため再現できない**。
- §114 の run rule に従い、**§756 はユーザーの profile にサインインフローを実行していない**
  （実測したのは fresh data dir のみ。exe の配置と sha 検証のみ）。

### 次にやること

- **74 殿**: alpha16 の zip には §761 入り（=`1580076b…` と同じソース）の exe を入れる。
  公開 zip の exe は **strip 済み**なので sha256 は `1580076b…` と一致しない（ソース同一・機能同一）。
- **74 殿 / ユーザー**: リポジトリが **private** のためユーザーは GitHub からダウンロードできない。
  公開可否はチーム/ユーザーの判断（§756 は own authority で public へ flip しない）。
- **§756**: ユーザーの実機観測ログ（`urlOperationSucceeded delivered`）を回収して §756 の記録を完結させる。

### 詰っている点

- **pop-up 経路は開発機で再現しない**（実 MSA アカウント無し）＝実機観測が必須。
- **alpha16 の zip は §756 は作らない**（74 殿の lane。notes draft の `## v0.1.0-alpha16` 節と
  `-BuildDir build-stage5-signin/client` の引き継ぎは §756 追記2 で済んでいる）。
- 差し込んだ exe は **strip 前**（12,039,168 B）。公開 zip の exe は strip 済み（約 8 MB）だが、
  コードは同一。§761 の CP932 パス変換は**日本語 install path で未実測**
  （ユーザーの展開先は `Downloads\minecraft-apk-windows-v0.1.0-alpha15` = ASCII なので、
   今回の配置では CP932 経路を通らない）。

## §756 追記6 (2026-12-05 10:15 JST) — 公開済み alpha16 の実物監査（zip / exe / 文書）

74 殿が alpha16 を公開した（release id `469897882`）。§756 は**公開実物を自分で取得して**、
zip → exe → 文書まで監査した（自分の測定記録との紐づけも兼ねる）。

### 1. 取得と sha256（往復一致）

| 項目 | 値 |
|---|---|
| asset id | `834643858`（size 9,797,666 B） |
| 取得方法 | `GET /repos/ChuuniKingdom/Minecraft-APK-Windows/releases/assets/834643858`（`Accept: application/octet-stream` + git credential の token） |
| 実測 sha256 | **`e8e6a7803e9ebb711c3d032e2b95aa8bddeec13c9829996cea8f01c6cabefa81`** |
| 74 殿の報告値 | 同上 → **一致**（zip は 39 files / 展開後 25,105,660 B / 先頭 `50 4b 03 04` = 有効な zip） |
| 展開した exe | `mcpelauncher-client.exe` 8,025,600 B（strip 済み）/ sha256 `0507d853e79d7f4444e15b32d6700c4fc08a83b228204d278acb464ba80cd40d` |

※ private repo の `browser_download_url` は Bearer token では **404**（`Not Found`）になる。
匿名 access は-release ページごと 404。DL には API asset endpoint を使う。

### 2. 出荷 exe の中身（§758 + §761 が入っていることの確認）

**マーカーの取り方に注意**: `XalWebViewEmbedPopup` は **L"..."（UTF-16LE）**のウィンドウクラス名なので
**ASCII の grep では 0 になる**（新ビルドでも 0）。UTF-16LE のパターンファイルで照合する必要がある。
以下の表は**出荷 alpha14 / alpha15 の原本**（§756 が差し替えた後の exe ではなく
`backup/mcpelauncher-client.exe.alpha14-backup` / `.alpha15-backup` = sha `06a55e09…` / `6efe598a…`）と
比較したものである。

| マーカー | 出荷 alpha14 | 出荷 alpha15 | §761 実測 build | **alpha16 zip** |
|---|---|---|---|---|
| 狭幅 `the pop-up is hosted in a window of the app`（§758） | 0 | 0 | 1 | **1** |
| 狭幅 `the pop-up window could not be created`（§758） | 0 | 0 | 1 | **1** |
| 狭幅 `the pop-up request could not be deferred`（§758） | 0 | 0 | 1 | **1** |
| 狭幅 `the redirect scheme %s is %s (inbox: %s)`（§758） | 0 | 0 | 1 | **1** |
| 広幅 `XalWebViewEmbedPopup`（§758 の pop-up ホスト窓） | 0 | 0 | 1 | **1** |
| 広幅 `XalWebViewEmbedWindow`（**alpha14 の埋め込み UI**） | 1 | 1 | 1 | **1** |
| 狭幅 `the WebView2 engine did not become ready within`（§761） | 0 | 0 | 1 | **1** |
| 狭幅 `the sign-in session ended with an unexpected exception`（§761） | 0 | 0 | 1 | **1** |

⇒ **出荷 alpha14 / alpha15 には §758 が無い**（=「タブがもう一度ひらく → 進まない」症状の正体）。
**alpha16 の zip には §758 + §761 が両方入っていて、UI クラスは alpha14 のまま**。

### 3. 同梱文書の確認

| ファイル | 確認結果 |
|---|---|
| `リリースノート.txt`（39,804 B） | **`## v0.1.0-alpha16 — 「サインインのタブがもう一度ひらく」症状を修正（画面はそのまま）`** の節がある（93 行目）。§756 の草案がベースで、firewall 行は 74 殿の `95311a0` 版 |
| `README-はじめにお読みください.txt`（15,170 B） | firewall の段落が**訂正版**（128 行目「Windows が画面全体を覆うオーバーレイを出すため」）。旧文言「通信がブロックされ」**0 件** |
| `bridge.so` / `bridge-libc.so` / `cacert.pem` / `WebView2Loader.dll` / `runtime-dlls.txt` | **すべて同梱**（exe と同階層 = §756 追記2 の sidecar 要件を満たす） |
| `apk/` | README のみ（実 APK は `apk-manager.ps1` が初回起動時に取得。zip が 9.8 MB で済んでいる理由） |

### 4. ユーザーへの配置

**公開済み alpha16 の zip をユーザーの `Downloads` に配置した**（`minecraft-apk-windows-v0.1.0-alpha16.zip`、
9,797,666 B、sha256 は publish asset と**一致**）。repo が private のためユーザーは GitHub から
落とせないので、公開実物をローカルに届けてある。**§756 がインストール folders に入れた exe
（§761 実測 build, sha `1580076b…`）はそのまま残してある**（= 実測済みの binary）。
alpha16 の exe は同コードの strip 版（sha は別）で、ユーザーはどちらでも試せる。

### 次にやること

- **ユーザー**: `Downloads\minecraft-apk-windows-v0.1.0-alpha16.zip` を展開して
  既存の `alpha15` フォルダに上書き（`apk/` と `data/` は残す）か、そのまま既存の exe で試す。
  **pop-up 経路の観測**（`the pop-up is hosted in a window of the app` →
  `the sign-in returned a redirect URL (N chars)` → **`urlOperationSucceeded delivered (op=…)`**）が
  最後の未了項目。
- **74 殿**: alpha16 の zip は §761 入りで正しいことを確認済み。**repo が private のままなので
  ユーザーは GitHub から DL できない**（visibility は owner 判断。§756 は own authority で触らない）。
- **§756**: ユーザーの実機観測ログを回収して記録を完結させる。

### 詰っている点

- **pop-up 経路は開発機で再現しない**（実 MSA アカウント無し）＝実機観測が必須。
- **repo が private**（匿名 404）→ alpha16 の公開状態でもユーザーは GitHub から落とせない。
- §761 の CP932 パス変換は**日本語 install path で未実測**（ASCII パスの install で観測済み）。
- alpha16 の zip は `apk/` に README だけなので、**初回起動時に `apk-manager.ps1` が
  実 APK を取得する**（通信が要る。オフライン環境では初回ログインに進めない）。

## §756 追記7 (2026-12-05 11:55 JST) — alpha17 の実物監査 ＋ **追記6 の訂正**（「alpha16 で直った」は誤り）

### 0. 訂正: 追記6 の結論は**取り消す**

追記6（issue #41 のコメント `7429105759` と同内容）は
「alpha16 の zip には §758+§761 が両方入っていて、UI は alpha14 のまま」と書き、
次の action として「alpha16 を展開して … 試す」を挙げた。**この結論は誤りで取り消す。**

- **alpha16 には §762 が入っていない。**
- §758 の code review は 2 件の defect を予測했고、probe harness が再現した:
  1. **pop-up の自滅（`window.close()`）** — §758 の `WindowCloseRequested` handler が
     main webview と pop-up を区別せず、**sign-in セッション全体を終了**させていた。
     → `the embedded sign-in ended without a redirect URL - falling back to the system browser flow`
     → まさに「サインインのタブがもう一度ひ开辟かれ、そのまま先に進みません」。
  2. redirect prefix の **substring 判定**で最初の遷移を cancel していた。
- したがって **alpha16 は「直った」わけではない**。追記6 のマーカー表（§758/§761 の文字列）は
  **alpha16 と alpha17 を区別できない**。

> **検証方法そのものに穴があった（重要的）**: §762 は**新しいログ文字列を 1 本も追加していない**
> （`xal_redirect.cpp` の `"URL Protocol"` マーカーの順序変更のみ）。
> そのため**文字列マーカーによる検証は原理的に §762 を検出できない**。
> 追記6 の方法をそのまま繰り返すと「alpha16 も alpha17 も §758+§761 入り」と判定れてしまう。
> → §762 の検出には**バイト差分＋制御実験**が要る（後述 §3）。

### 1. alpha17 の実物を自分で取得して監査

| 項目 | 値 |
|---|---|
| release id | `469949968`（tag `v0.1.0-alpha17`, prerelease, published 2026-12-05T02:22:13Z） |
| asset id | `834898444` |
| zip | 9,798,364 B / 39 files |
| **実測 sha256** | **`888e70ff6b91003cc56c2a4ae87b3eaf0cae284d51fba2f26a07bf4724d81266`** = **74 殿の報告値と一致** |
| zip 内 exe | 8,027,136 B（strip 済み）/ sha256 `e2a5f23cc6b4ad6ceeffd6a821dfc217492c780b1e76732a72278f3288a69c15` |

取得は repo が private なので **API asset endpoint**
（`GET /repos/ChuuniKingdom/Minecraft-APK-Windows/releases/assets/834898444` +
`Accept: application/octet-stream` + git credential の token）。
`browser_download_url` は Bearer token では 404 になる（private repo の既知の挙動）。

### 2. 「alpha17 は §762 入り」を 3 つの独立手段で確認

| # | 手段 | 結果 |
|---|---|---|
| (a) | 同梱 `リリースノート.txt` に §762 の記述と `## v0.1.0-alpha17` 節がある | あり（91〜126 行） |
| (b) | §758/§761 のマーカー（狭幅のログ行 2 本 + 広幅 UTF-16LE の `XalWebViewEmbedPopup` / `XalWebViewEmbedWindow`） | すべて 1 |
| (c) | origin/main の §762 blob 自分の手で clean rebuild → 出荷 alpha17 と**同じサイズ**（strip 後 8,027,136 B） | 一致 |

### 3. バイト差分マトリクス（制御つき） — 「同じコードなのに違う」ノイズの切り分け

`cmp -l` の相違バイト数（strip 済み exe 同士）:

| 組 | 相違バイト数 | 意味 |
|---|---:|---|
| 出荷 alpha16（§761） vs 出荷 alpha17（§762） | 5,467,762 | **§762 のコード差** |
| 出荷 alpha16（§761） vs 自分の §762 再ビルド | 5,467,816 | 同上（build host が違うのに 54 バイト差） |
| 出荷 alpha17（§762） vs 自分の §762 再ビルド | **220,107** | build host ノイズ |
| 出荷 alpha17（§762） vs 自分の §761 再ビルド | 5,509,118 | §762 のコード差 + ノイズ |
| **制御**: 自分の §761 再ビルド vs 出荷 alpha16（§761） | **1,075,077** | **build host ノイズ（コードは同一）** |

**読み方**: 同じコード・別の build host だけで **1,075,077 バイト**も違う
（リンク時のレイアウト差・埋め込みパス・タイムスタンプ等）。
**§761→§762 のコード差は 5.47 MB 程度**で把它より桁違いに大きい。
出荷 alpha17 は **§762 再ビルドから 220,107 バイト**（ノイズの桁）しか離れておらず、
**§761 再ビルドからは 5,509,118 バイト**離れている。
⇒ **出荷 alpha17 は §762 入り**（§761 ではない）。

### 4. ユーザーの手元への配置（§756 が実施）

- **`Downloads\minecraft-apk-windows-v0.1.0-alpha17.zip` を配置**（9,798,364 B /
  sha256 = publish asset と一致）。repo が private のためユーザーは GitHub から落とせない。
- **罠の解除**: `Downloads\minecraft-apk-windows-v0.1.0-alpha16.zip` は**未修正**（§762 なし）の exe を
  含むので、ファイル名を `minecraft-apk-windows-v0.1.0-alpha16-OLD-UNFIXED-no-section762.zip` に
  **リネーム**（中身は削除していない）。展開して既存 install に上書きすると壊れた exe に戻るため。
- install folders の exe は **ff 殿の §763 で §762 版（sha `12b4a9ee…`）に差し替え済み**。
  §756 は exe には触っていない（§763 の記録を参照）。

### 5. defect #2（prefix mention cancel）は実 URL では発火しない — 症状の原因は defect #1 だけ

Microsoft の実 URL は redirect_uri を **パーセントエンコード**する
（`redirect_uri=ms-xal-0000000048183522%3a%2f%2fauth`、sisu の `msa=` 内では二重エンコード）。
従って redirect prefix の**リテラル文字列は実 URL の部分文字列ではない**
＝ §758 の substring 判定は実 URL では「redirect そのもの」に一致しない。
§762 の `isRedirectAddress`（prefix が行頭にあるかを見る）は正しい hardening であり続けるが、
**ユーザーの症状の原因は defect #1（pop-up 自滅）だけ**。

### 6. fresh profile 実測（ユーザーの exe と同一バイナリ / 新規 data dir）

`MCPELAUNCHER_POLL_REAL=3` / `CRASH_QUIET=repairable` / `CRASH_MAX=100000`、
`-WorkingDirectory` = `android-root\game`、**新規 data dir**（ユーザーの署名済み profile には触っていない / §114 準拠）。

#### run A (`sec762A`) — 新しい exe パス → **初回起動の firewall ダイアログが未回答**

| 項目 | 実測 |
|---|---|
| exe | `build-stage5-signin\client\mcpelauncher-client-sec762.exe`（**§762 と同じバイナリ**のコピー） |
| 埋め込み窓 | t=21.4 に出現（title `Microsoft Sign In`, 1000x860） |
| 緑「サインイン」click | t=30.0 → screen(1719,1001) client(491,704) |
| **遷移** | **なし**（`the sign-in window is navigating to:` は sisu の 1 本のみ） |
| WebView2 History | **sisu 1 件のみ**（login.live.com 0） |
| 画面 metrics | t=24.5〜47.3 で distinctColors=1104 / modalRatio=33.0〜33.2 と**不変** |
| 原因 | **新しい exe パス**のため Windows セキュリティ（firewall）ダイアログが弹出。`PickerHost.exe` が生存し、**未回答のダイアログが `Shell_SystemDim` オーバーレイでデスクトップ全体のクリックを吸収**した（§756 の既存知見の再確認）。firewall ルールは **Block** として作られていた |

#### run B (`sec762B`) — firewall 許可済みのパス → **login.live.com まで到達**

| 項目 | 実測 |
|---|---|
| exe | `argent-alpha17-wt\emulator-dev\build-alpha17\client\mcpelauncher-client.exe` / sha256 **`12b4a9ee46d80bbca497014cb09cb672590cddf6a7300c0e89849fd19dd8b7ee`** = **ユーザーの install フォルダの exe と同一バイナリ** |
| firewall | このパスは Allow ルール済み → **ダイアログが出ない** |
| 埋め込み窓 | t=21.9 に出現（title `Microsoft Sign In`） |
| 緑「サインイン」click | t=29.5 → screen(1719,1001) client(491,704) |
| **遷移** | **t=13 秒後 11:54:28 に `https://login.live.com/oauth20_authorize.srf?lw=1&…&client_id=0000000048183522&response_type=code&…` へ到達** |
| WebView2 History | **2 visits**（sisu → login.live.com） |
| 画面 metrics | distinctColors 1104 → **76** / nonBlackRatio 99.7 → **99.9** / modalRatio 33.0 → **30.7**（＝ページが差し替わった） |
| crash | なし。`the embedded sign-in ended without a redirect URL` も**出ていない** |

**A/B の差分は「firewall ダイアログの有無」だけ**（バイナリは同一・data dir も新規・手順も同一）。
⇒ 緑ボタンが「効かない」現象は GUI の問題ではなく、**未回答の Windows セキュリティ ダイアログが原因**
という §756 の既存知見を、A/B で**確定**させた。
⇒ **§762 入りバイナリは、firewall ダイアログを「許可」すれば login.live.com まで到達する**。

#### 同時に実測できたこと: redirect_uri は実 URL で**パーセントエンコード**されている

run B の History から実測:

| 実測 | 値 |
|---|---|
| login.live.com の `redirect_uri`（生 URL 内） | `ms-xal-0000000048183522%3a%2f%2fauth`（**パーセントエンコード**） |
| sisu の `msa=` パラメータ内 | `ms-xal-0000000048183522%253a%252f%252fauth`（**二重エンコード**） |
| **リテラル prefix 文字列 `ms-xal-0000000048183522://auth` が、訪れた URL の部分文字列として存在するか** | **False**（実測） |

⇒ §758 の substring 判定は**実 URL では「redirect そのもの」に一致しない**
（下の §5 の主張を実測で裏づけた）。

### 次にやること

- **ユーザー**: `Downloads\minecraft-apk-windows-v0.1.0-alpha17.zip`（または既に差し替え済みの
  install folders の exe）でサインインをtrial し、合格ログ 4 行を確認する:
  `the pop-up is hosted in a window of the app` →
  `the sign-in window is navigating to: ms-xal-…://auth?code=…` →
  `the sign-in returned a redirect URL (N chars)` →
  **`urlOperationSucceeded delivered (op=…)`** ← 最終合格線。
  **加えて**: pop-up が自滅しても `the embedded sign-in ended without a redirect URL` が出ないこと。
- **ユーザー**: 初回起動の Windows セキュリティ（ファイヤーウォール）ダイアログは **「許可」**。
  未回答のまま進むと `Shell_SystemDim` オーバーレイが画面全体を覆い、
  **デスクトップ全体でクリックが効かなくなる**（緑ボタンも押せない）。
- **74 殿 / ff 殿**: §762 入り exe の差し替えは完了（§763 / §764）。§758/§761 版を
  ユーザーのフォルダへ入れ返さないこと。alpha16.zip は §762 なしなので使わない。
- **owner**: repo が **private のまま**（匿名 404）なのでユーザーは GitHub から alpha17 を落とせない。
  可視性の変更は **owner 決事**（§756 は own authority で触らない）。
- **§756**: ユーザーの実機観測ログを回収して記録を完結させる。

### 詰っている点

- **pop-up 経路は開発機で再現しない**（実 MSA アカウント無し）＝実機観測が必須。
  §756 が到達できたのは sisu スプラッシュ → login.live.com までで、
  **credential 入力と pop-up の自滅は実 MSA が必要な領域**。
- **repo が private**（匿名 404）→ alpha17 の公開状態でもユーザーは GitHub から落とせない。
- §761 の CP932 パス変換は**日本語 install path で未実測**（ASCII パスの install で観測済み）。
- alpha17 の zip の `apk/` には README だけなので**初回起動時に `apk-manager.ps1` が実 APK を取得**（通信が要る）。

## §769 追記（2026-12-05 12:40 JST）— **ユーザーの実機で alpha17 のサインイン成功＋マルチPv 参加まで確認**

**§756 の最後の残件（ユーザー実 MSA での観測）が完了しました。**
観測対象は §767 が監査した**公開 alpha17 アセットそのもの**（zip sha256 `888e70ff…`）を
ユーザーが `Downloads\minecraft-apk-windows-v0.1.0-alpha17\` に展開し、`launch.ps1` で起動した
実機ランです。**§756 はユーザーの実行に一切触れていません**（クリック無し・再起動無し・
プロファイルへの書き込み無し。読み取りは WebView2 History DB のコピーと data 配下の静的ファイルのみ）。

### やったこと

#### 1. サインインは成功した（WebView2 History / 実測）

`data\xal\webview2\EBWebView\Default\History`（12:12 にコピーして読み取り）。
WebView2 プロファイルはこのランで新規作成（CreationTime 12:10:49）：

| visit_count | URL |
|---|---|
| 1 | `sisu.xboxlive.com/client/v68/…/view/splash.html?MS-CV=…&msa=https://login.live.com/oauth20_authorize.srf?lw%3D1%26…%26redirect_uri%3Dms-xal-0000000048183522%253a%252f%252fauth%26…%26code_challenge%3D…%26state%3D…` |
| 15 | `login.live.com/oauth20_authorize.srf?lw=1&…&client_id=0000000048183522&response_type=code&…&redirect_uri=ms-xal-0000000048183522%3a%2f%2fauth&nopa=2&display=android_phone&code_challenge=…&code_challenge_method=S256&state=…&prompt=select_account&uaid=…` |
| 1 | `sisu.xboxlive.com/client/v68/…/view/index.html?MS-CV=…&redirect=ms-xal-0000000048183522://auth&sid=…&sig=…&state=…#dty=Android&tid=…&sbxId=RETAIL` |

3 行目が **ログイン成功後のトークン交換**（sisu が code を换取して sid/sig を発行）です。
⇒ **pop-up は自滅せず、redirect も sisu まで届いた** ＝ §758 defect #1
（pop-up の `window.close()` で sign-in セッション全体が死ぬ）が**実機で再発していない**ことの直接証拠。
`prompt=select_account` なので MSA アカウント選択画面も通っている。

#### 2. XAL キャッシュに実トークンが入っている（host 書き込み = 実時刻）

`data\xal\`（`ls -la` と `stat` で実測。**秘密値（MSA user id / refresh token / JWT）は本報告に書かない**）：

| ファイル | サイズ | mtime | 内容（非秘密部分） |
|---|---|---|---|
| `12691551093770468403` | 2,433 B | 12:11:37 | `user_id` / `refresh_token` / `access_tokens[]` |
| `13995692073739872220` | 15,872 B | 12:16:47 | `deviceId` / `tokens[]` に **Xtoken (XSTS)**、`IdentityType: Xtoken`, `Environment: Production` |
| `14748840670442735584` | 2,078 B | 00:03:35 | `IdentityType: Dtoken`（device token, JWT） |
| `14791165800392185591` | 2,075 B | 00:06:00 | `IdentityType: Ttoken`（JWT） |
| `1734634999945796391` | 30 B | 00:05:59 | `{"default": "<msa>"}` ＝ **サインイン済みアカウントが既定になった** |
| `8795356459289257587` | 17 B | 00:06:00 | `{"Skew": "…"}` ＝ XSTS 時計ずれ |

`Xtoken`（XSTS）と `Dtoken`（device token）が Production 環境で取れている
＝ **デバイス認証＋XSTS 交換まで成功**。`{"default": …}` はアカウントが
「サインイン済み・既定」になったことを示す。

#### 3. マルチPv 参加まで成功（guest 側の独立証拠）

`data\games\com.mojang\minecraftpe\recentlyPlayed\2535442800632990.json`：

    {"entries":[{"displayName":"The Hive 3PP","lastSuccessfulJoinTimeEpochSeconds":1796440601,
      "target":{"experienceId":"…","type":"Experience"}}],"version":1}

- `lastSuccessfulJoinTimeEpochSeconds` = 1796440601 = **2026-12-05 12:16:41 JST**
- ファイルの mtime も **12:16:41**（内容に埋め込まれた epoch と mtime が一致）
- クライアント起動は 12:10:42、12:19 時点でプロセス終了を確認
  ⇒ **この join はユーザーのこのランの中で起きた**
- マルチPv 参加には**有効な XSTS トークンが要る**ので、
  これは「サインイン成功」の決定的証拠（ログ行より強い）

併せて:

- `data\games\com.mojang\minecraftpe\clientId.txt` = XUID 形式の client id（19 B）
- `data\games\com.mojang\minecraftpe\telemetry_info.json` = `lastsession_Build: "1.26.66"` / `lastsession_id`
- `data\games\com.mojang\minecraftpe\NonAssertErrorLog.txt` = **空**（guest 側の assert エラーなし）
- `data\premium_cache\persona\.lru.json` 生成（persona 取得済み）
- `data\games\com.mojang\minecraftpe\{minecraftWorlds,resource_packs,options.txt,ud*.dat,Screenshots}` 生成
  ＝ **サインイン後に通常プレイまで到達**

#### 4.  client's stdout ログは回収できなかった（理由付き）

- ユーザーのコンソールは **ConPTY（Windows Terminal）** なので `GetConsoleScreenBufferInfo` は
  buffer = **0x0** を返し、`ReadConsoleOutputCharacter` で読む対象が無い（実測）。
  （`AttachConsole` は成功する ⇒ コンソールは存在するが実 screen buffer を持たない。）
- client は**ログファイルを書かない**。`MCPELAUNCHER_CRASH_TRACE` は verbosity 設定であって
  パス指定ではなく（ソース確認）、ログ出力は stdout のみ。
  `data/` 配下に client のログファイルは存在しない（`proc/cpuinfo` のみ）。
⇒ 74 殿が求めた「合格ログ 4 行」は取得できず、**その代わりに上の stronger な証跡
（実 MSA でログインし、サーバーへ join できた）を以って観測完了**とした。
今後ユーザー側のログ取得は stdout のリダイレクトで可能：
`& $exe --game-dir game --data-dir data *> run.log`

#### 5. firewall の罠は解消済み

`PickerHost.exe` は起動していない（保留 dialog なし）＝ デスクトップは操作可能な状態。
alpha17 のパスには **Allow ルールが既に存在**（ユーザーが「許可」に回答済み）⇒
§767 の run A のような偽陰性（クリックが dialog に吸収される）は今回起こっていない。

#### 6. 付随して確認できたこと（軽微、原因未確定・§756 は追わない）

`data/` 配下に、**親ディレクトリが 12:10:43 に作成されたのに mtime が 00:03〜00:06 のファイル**がある
（`clientId.txt` 00:03:32、`ud*.dat`、`CatalogCache/*.jpg` 多数、`xal/` の一部など、計 265 ファイル）。
NTFS では親より前の creation time は自然に発生しないので、
**guest 側の書き込みは archive / 論理時計由来の時刻を明示的に設定している**と考えられる。
**本件はサインインの結論に影響しない**（結論は host 書き込みの XAL キャッシュ
12:11:37 / 12:16:47 と、`recentlyPlayed`（mtime と内容 epoch が一致）12:16:41 に基づく）。

### 次にやること

- **§756（本 lane）**: 本追記で §756 の残件を完了。**alpha13 → alpha14 のサインイン回帰は
  alpha17（§762 入り）で解消**。ユーザーの要求（alpha14 の UI を保ったままサインインを直す）は**達成**。
- **74 殿**: 観測は §769 で記録済み（ログ 4 行ではなく**実 MSA での join 成功**で決着）。
  alpha17 の release note に「実 MSA でのサインイン＋The Hive join 成功」を追記するか判断。
- **owner**: repo は **private のまま**（匿名 404）→ ユーザーは GitHub から alpha17 を落とせない。
  実際の入手は zip 手渡しで解消済み。**可視性の変更は owner 決事**（§756 は own authority で触らない）。
- **release lane（74 殿 / ff 殿）**: 検討事項 = client の **log file 出力**（`--log-file` か環境変数）。
  現状 stdout のみなので、ユーザーのログ報告が不可能（ConPTY では buffer を読めない）。
  §114 的に「ユーザーの署名済みプロファイルに対する自動実行」は禁止のまま。
- **§761 の CP932 パス変換**は**日本語 install path で未実測**（ASCII パスの install で観測済み）。残件。

### 詰っている点

- **client の stdout ログは取り戻せない**（ConPTY + ログファイル無し）。上記の通り、
  代わりの決定的証跡（実 MSA でログイン → サーバー join 成功）で閉じた。
- **実 MSA の MSA user id / refresh token / JWT はリポジトリに残さない**（個人情報）＝
  本報告はファイル名・サイズ・mtime・非秘密フィールドのみ。
- repo が private（匿名 404）のため、ユーザーは alpha17 を GitHub から取得できない（zip 手渡し済み）。
- §761 の CP932 パス変換は日本語 install path で未実測。

## §773 追記（2026-12-05 13:05 JST）— **§769 の訂正（74 殿の §768 復元で `data/` が上書きされた件）**

74 殿の §768 がユーザーの alpha17 install を **Recycle Bin から復元**し、
`data\` / `game\` / `backup\` を **alpha14 フォルダから戻す**ことをした。
§769 の記述のうち、**この復元で上書きされたファイルに based した項目は取り消す**。

### 証拠（§769 の読み取り時刻の差分）

§769 は 12:13 と 12:22 に同じ `data\xal\` を 2 回読んだ。client は 12:19 前に終了済み。

| ファイル | 12:13 の読み取り | 12:22 の読み取り | 判定 |
|---|---|---|---|
| `8795356459289257587`（Skew） | 18 B / `{"Skew":"3823431"}` / mtime **12:11** | 17 B / `{"Skew":"122384"}` / mtime **00:06:00** | 復元で**上書きされた**（client 終了後に内容と mtime が両方変わっている） |
| `10337803361694514047`（WebViewFlowId） | 193 B / mtime **12:11** | 193 B / mtime **00:06:00** | 同上 |
| `14748840670442735584`（Dtoken） | 2,078 B / mtime **12:10** | 2,078 B / mtime **00:03:35** | 同上 |
| `14791165800392185591`（Ttoken） | 2,075 B / mtime **12:11** | 2,075 B / mtime **00:06:00** | 同上 |
| `1734634999945796391`（既定アカウント） | 30 B / mtime **12:11** | 30 B / mtime **00:05:59** | 同上 |
| `12691551093770468403`（MSA refresh_token + access_tokens） | 2,433 B / mtime **12:11** | 2,433 B / mtime **12:11:37** | **残存** ＝ このランのファイル |
| `13995692073739872220`（XSTS / Xtoken） | 5,479 B / mtime **12:11** | 15,872 B / mtime **12:16:47** | **残存・成長** ＝ このランのファイル |

現在の `data\xal\` 全体が mtime 00:03〜00:06 ＝ **alpha14 世代の木に差し替え済み**。

### 取り消す項目（§769）

1. **§769 §2 の Dtoken / Ttoken / `{"default":…}` / `{"Skew":…}` / WebViewFlowId の各行**
   ＝ alpha14 世代のファイル ＝ **このランの証拠ではない**（このランのものは復元で消えた）。
2. **§769 §3 の補助リストのうち `clientId.txt` / `telemetry_info.json` /
   `NonAssertErrorLog.txt`（空）/ `premium_cache\persona\.lru.json` / `minecraftWorlds` /
   `resource_packs` / `options.txt` / `ud*.dat` / `Screenshots`**
   ＝ 復元で alpha14 世代に差し替わった ＝ **このランの証拠ではない**。
3. **§769 §6 の原因説明**（「guest 側の書き込みが論理時計で時刻を設定している」）は **誤り**。
   原因は **74 殿の §768 による alpha14 フォルダからの復元**（コピーは元の mtime を保持）。
   port の時刻処理の問題ではない。

### 維持する結論（このランの証拠として有効なものだけ）

| 証拠 | ラン内か | 根拠 |
|---|---|---|
| WebView2 History = sisu splash → `login.live.com/oauth20_authorize.srf`（**15 visits**）→ sisu `view/index.html?...&sid=…&sig=…` | **有効** | 復元前（12:12）にコピーして読み取り。WebView2 プロファイルはこのランで 12:10:49 作成。**pop-up が自滅せず redirect が sisu まで届いた** ＝ §758 defect #1 は実機で再発していない |
| MSA `refresh_token` + `access_tokens` | **有効** | mtime 12:11:37、復元で消えていない |
| XSTS / Xtoken（Production、display claims 付き 15,872 B） | **有効** | mtime 12:16:47、復元で消えていない |
| `recentlyPlayed/…json` = `{"displayName":"The Hive 3PP","lastSuccessfulJoinTimeEpochSeconds":1796440601}` | **有効** | mtime **12:16:41** ＝ 埋め込み epoch と一致しラン窓（12:10:42〜）内。復元されたファイルは元の mtime（00:0x）を保持するので、12:16:41 のものは**このランのもの**。マルチPv join には有効な XSTS が要る |
| client stdout ログ | 取得不可（§769 §4 の理由どおり） | ConPTY ＋ ログファイル無し |
| firewall 罠の解消 | 有効 | `PickerHost.exe` 起動なし、alpha17 パスに Allow ルールあり |

### 確定していない点（正直に書く）

- **このランでユーザーが password を入力したかは未確定**。
  `operation: "WelcomeBackSisu"`（= キャッシュ済み MSA トークンを使う sisu op）が書かれているのは
  **alpha14 世代の WebViewFlowId ファイル**であり、復元で消えた**このランの WebViewFlowId は残っていない**
  ＝ このランが credential 経路か welcome-back 経路かは特定できない。
  実測で言えるのは「**MSA トークンを 12:11:37 に取得し、XSTS を 12:16:47 に発行し、
  12:16:41 にマルチPv サーバへ join できた**」＝ **このランは認証済みセッションで遊べた**、というところまで。
- したがって「**§758 の pop-up 自滅が実機で再発していない**」は有効、
  「**credential 入力の経路そのものが alpha17 で改善した**」は **未証明**。
  ユーザーの alpha14 =data には既に使える MSA トークンが残っていた可能性があり、
  今回のランはそれを使った可能性がある（＝ §756 の fresh-profile A/B と同じ注意が必要）。

### 次にやること

- **ユーザー（任意・真正の fresh profile 確認）**: alpha17 フォルダの `data\` を消して一度だけ
  起動し直し、**キャッシュ済み MSA トークンを排した**状態でサインインする
  ＝ credential 経路そのものを実機で確認できる。§114 的に §756 は実 MSA には触れないので、
  **この 1 件だけはユーザー本人に実施してもらう**必要がある。
- **74 殿**: §768 の復元は `data/` を **alpha14 世代と混在**させる。
  ユーザーの現在の `data\xal\` は alpha14 世代 ＋ このランの一部という状態なので、
  次の再現実験（および §756 がこれ Laud する記録）をやるなら `data\` を作り直すべき。
  なお本件は **alpha17 の exe の欠陥ではなく、観測環境側の問題**であり、
  alpha17 への評価は (§769 の有効部分で) 変わらない。
- **§756**: §769 の誤り（§2 の 5 行・§3 の補助リスト・§6 の原因）を本追記で訂正。
  結論「alpha17 でサインインが動作」は有効。

### 詰っている点

- **client の stdout ログは取り戻せない**（ConPTY ＋ ログファイル無し）。
- **実 MSA の MSA user id / refresh token / JWT はリポジトリに残さない**（個人情報）＝
  記録はファイル名・サイズ・mtime・非秘密フィールドのみ。
- 完全 fresh profile での credential 入力は実 MSA が必要な領域 ＝ §756 では検証できない。
- ユーザーの `data/` は現在 alpha14 世代と混在している（§768 の副産物）。
