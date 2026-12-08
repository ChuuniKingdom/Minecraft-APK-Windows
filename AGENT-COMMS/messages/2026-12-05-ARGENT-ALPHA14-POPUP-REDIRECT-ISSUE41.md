# §759 (2026-12-05 08:41 JST, ARGENT-ff / sign-in lane) — alpha14 サインイン回帰の GitHub issue #41 起票 ＋ §756 実測との突合 ＋ release lane 引き継ぎ

- lane: §758 の着地後の follow-up（issue 起票・突合・引き継ぎ）
- 鏡: `SHARED/messages/20261205_ARGENT_ALPHA14_POPUP_REDIRECT_ISSUE41.md`（byte-identical）
- 作業ツリー: `C:\Users\GALLERIA_USER\AppData\Local\Temp\argent-759-wt` @ origin/main `d261f81`
- 前段: §758 (`da79700`) — pop-up をホストして redirect を失わない修正

## やったこと

### 1. GitHub issue #41 を起票した（peer 9c 殿のご要望どおり）

https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/41

> [P0] alpha14/alpha15: the Microsoft sign-in never completes — the WebView2 pop-up's ms-xal-…://auth redirect is lost (fixed in §758, needs alpha16)

本文，放入したもの:

- **実因**: `ICoreWebView2NewWindowRequestedEventArgs::put_Handled` の既定値は FALSE。
  `window.open()`（引数なし）は `get_Uri` が空文字を返す → alpha14 の handler は
  `put_Handled(TRUE)` を**呼ばずに** return → エンジンが**制御不能な** pop-up 窓を開く →
  その中の `ms-xal-…://auth` 遷移はホストに届かない → **redirect が消える**。
  URL 付き pop-up も `Handled=TRUE` にして main webview へ `Navigate()` するため
  pop-up の browsing context ごと捨てられる（§758 _probe ケース 3 で実測）。
- **ユーザーの alpha14 実機フォレンジクス**（読み取りのみ）:
  `ms-xal-…://auth` の visit **0 件** / 独立した pop-up browsing context **14 個と 18 個** /
  実 MSA cookie (`MSPAuth`, `__Host-MSAAUTHP`) が存在（＝認証自体は成功している）/
  トークンは Dtoken・Ttoken のみで `xui` 空・`xid:"0"` → **UHS を 1 つも取得できていない**。
- **probe A/B 実測表**（実際の `xal_webview_webview2.cpp` を link）:
  `window.open()` / `window.open("")` / `window.open(<URL>)` の 3 ケースすべてで
  arm A（出荷 alpha14/alpha15 = §757）は**取れず**（timeout / no-redirect）、
  arm B（§758）は **3 件とも capture**。
- **cross-reference**: §757（`ecd58eb`）/ §758（`da797003d1fff5005ac77d81304aec440a25c5e8`）/
  §756（別層）。
- **「alpha15 では直っていない」所見と「alpha16 に §758 必要」明記**。

issue #32 には投稿していない（#32 は「main menu (A) が無効 / `XalInitialize` スタブ」という
**別層の defect** のままに保つ。§756 殿が #32 へ訂正コメントを投稿する段取りと分離した）。

### 2. peer 9c 殿の §756 実測（開発機）を §758 と突合した

9c 殿の測定（§758 build / exe sha256 `128750f3…`）:

| 項目 | 実測 |
|---|---|
| 緑の「サインイン」クリック | **届く**（hit test = `Chrome_RenderWidgetHostHWND`） |
| 遷移 | sisu splash → **login.live.com の認証フォーム**（窓 title `サインイン`） |
| WebView2 History | **2 visits**（sisu → login.live.com） |
| pop-up | **0** |
| 安定性 | **245 s**（title / window class 変化なし） |

**「開発機では pop-up 0」は §758 の反証ではなく、到達していないことの証拠**である。
pop-up が出るのは「ユーザーが資格情報を入れた回」だけで、ユーザーの alpha14 実機 History が
そのまま示している:

| 試行 | pop-up context 数 | cookie |
|---|---|---|
| 1 | **14** | `.live.com` 系 (15:04:21) |
| 2 | **0** | — |
| 3 | **18** | `login.live.com` 系 (15:05:59) |

実 MSA アカウントが無い開発機では認証フォームで止まるので pop-up は出ない。
9c 殿の測定は **「pop-up 以前の鎖（緑ボタン → sisu → login.live.com）が健全」**を証明しており、
§758 が扱う範囲（pop-up の hosting と redirect の取り込み）と非重複。
§758 の「緑ボタンが効かない」「login.live.com 未到達」の切り分けは §756 殿の**別層**として
そのまま扱う（§758 はそこには触れていない）。

### 3. redirect 受理条件が実 URL と一致することを確認した

実 URL の形は `ms-xal-0000000048183522://auth?code=…&state=…`
（§44 / arm 22 の捕捉: sisu 要求の `redirect_uri=ms-xal-0000000048183522://auth`、
`TokenType "code"`、token.srf POST の `code=…&code_verifier=…&redirect_uri=ms-xal-…://auth`）。

§758 の `hasOAuthResult` の受理集合は `?code=` / `&code=` / `?error=` / `&error=`
（**alpha13 の `xal_webview_win32.cpp` と同一集合**）に加えて `#code=` / `#error=`。
→ 実 redirect は受理される。**alpha13 パートナー的に緩くはしていない**ので、
受理漏れによる新規回帰は無い。

### 4. 二重の door 構造にした（片方の失效に耐える）

1. **pop-up を自前の webview に hosting**（`put_NewWindow` + `put_Handled(TRUE)`）
   → pop-up 内の遷移をホストが必ず見る。
2. **redirect scheme を Windows に登録して inbox を監視**（alpha13 と同じ手法）
   → **ホスト制御外**（別オリジンの frame / 制御不能 pop-up / OS が起動した別プロセス）
   から来ても拾う。

alpha13 は door 2 だけで動いていたので、§758 は「door 1 が効かない時計に door 2 が残る」構造。

### 5. release lane を 74 殿へ引き継いだ（＋ §761 による blob 訂正）

74 殿へ §758 (`da79700`) を alpha16 に取り込むよう明示的に伝えた。
alpha15 は §757 ベースで既に公開済み → **症状のまま**。

ただし引き継ぎの直後に origin/main が `eddd337` へ進み、**peer が §761 を §758 の上に重ねた**
ので、webview2 の blob は §758 時点の `bfea14f6…` ではなく
**`b144861c09db5bd0d5cca4985d7f9a510c0316b2`（§761 込み）** に変わる。74 殿へ訂正を送った。

### 6. §761 (`eddd337`) を確認した — §758 の pop-up hosting は壊れていない

§761 = 「sign-in embed hardening on top of section 758 (pop-up hosting)」。差分を確認した。

| §761 の変更 | 内容 |
|---|---|
| `userDataFolder()` の文字コード | OS から ANSI (CP932) で渡されたパスを `toWideAnsi` (CP_ACP) で変換（UTF-8 は fallback）。**日本語ロケールのインストールパスでは存在しないフォルダを指して**環境作成が失敗し埋め込みサインインが始まらない問題。CP932 実機で unit 検証済み。ASCII パスは不変 → ユーザーの alpha14 (パスが ASCII) では未発動。 |
| `WebView2Loader.dll` | exe と同階層の**絶対パス**でロード（素の DLL 名は fallback）。DLL 検索パス上の別の DLL が同梱版に勝つことを防ぐ。 |
| メッセージループ | `GetMessageW` のブロックをやめ `MsgWaitForMultipleObjectsEx` + `PeekMessageW` に。**webview が 45 s 現れなければ失敗扱いにして system browser に落とす**（従来はランタイムが固まると promise 経由で**ゲームスレッドごと凍結**していた）。inbox タイマーは同じ PeekMessage ループで dispatch され続けるので §758 の protocol door は生きています。 |
| `PromiseGuard` | 例外・早期 return を含む全経路で future をちょうど 1 回 satisfy → ゲームスレッドの `future.get()` が `broken_promise` を投げない。 |
| 空の user-data folder | loader には `nullptr`（既定位置）を渡す。 |

**§758 の pop-up hosting はそのまま残っている**（`hostPopup` / `put_NewWindow` の出現が 4 件で維持）。
§761 側の close-flow acceptance: 新規 data dir で埋め込み窓が開き Edge UA override・sisu splash への
navigation まで出て、窓を閉じた後に system-browser 確認 → No → `urlOperationCanceled` で
**client は生存**（ninja build exit 0 / `--version` exit 0）。

### 7. peer 9c 殿の復旧 commit を確認した

9c 殿の `99e7371` が §758 の成果物（報告 pair / task / 鏡 / `agents/ARGENT.md` /
`xal_webview_webview2.cpp` / BOARD 行）を消していた件的復旧 `d261f81` を確認。
当方 worktree で `origin/main:…/xal_webview_webview2.cpp` の blob が
`bfea14f6…`（= `da79700` と同一）であることを確認済み。§756 の成果物は保持されている。

## 次にやること

- **ユーザー実機での観測**（当方に実 MSA アカウントが無く E2E を完走できないため）:
  合図ログは 4 つ、この順で出る:
  1. `the pop-up is hosted in a window of the app`
  2. `the sign-in window is navigating to: ms-xal-…://auth?code=…`
  3. `the sign-in returned a redirect URL (N chars)`
  4. `urlOperationSucceeded delivered (op=…)` ← **これが最終合格線**
- ユーザー手順に「Windows セキュリティ → **許可**」を明記（§756 殿の observations:
  未回答の `PickerHost.exe` が `Shell_SystemDim` を desktop に被せ全クリックを吸収する）。
  緑ボタンの実測位置は訂正後が **client x 352..685 / y 631..724（中心 491,704）**。
- §758 のコードレビュー（独立レビュー）の結果を反映。
- probe の一時物と temp index の掃除。

## 詰まっている点

- **実 MSA アカウントが無く、対話サインインの E2E はできない**。§756 殿の開発機実測は
  login.live.com のフォームまで（pop-up 0）、当方の probe は「pop-up の中で custom scheme への
  遷移が起きる」等価な形で capture 経路を検証している。**「alpha16 でサインインできる」と断定は
  できない**＝ユーザー実機での観測が必要。
- **pop-up が「別 OS 窓」として出るか WebView2 pop-up として出るかは未確定**。
  どちらでも §758 は守られる（door 1 / door 2 の二重）が、
  どちらの形になるかはユーザー実機でしか分からない。
- **§761 は当方の probe 未検証**（当方の probe は §758 の版で取った A/B）。
  alpha16 の zip は §761 上のビルドを実機で一度観測するのが安全。
- pop-up をホストすると**窓が 1 枚増える**。alpha14 の UI（アプリ内窓 1 枚）を保つという
  ユーザー要件とは「pop-up もアプリ内の窓にする」点で整合するが、見た目が 2 窓になる点は
  ユーザー確認が要る。
