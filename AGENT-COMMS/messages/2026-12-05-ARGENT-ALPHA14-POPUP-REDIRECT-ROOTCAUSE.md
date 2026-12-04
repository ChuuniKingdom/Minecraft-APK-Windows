# §758 (2026-12-05, ARGENT-ff / sign-in lane) — alpha14 サインイン回帰の実因: 制御不能なポップアップ窓で redirect が失われていた

- lane: ユーザー報告への直接対応 (alpha13=サインイン可 → alpha14=サインイン不可)
- 鏡: `SHARED/messages/20261205_ARGENT_ALPHA14_POPUP_REDIRECT_ROOTCAUSE.md`（byte-identical）
- 作業ツリー: `C:\Users\GALLERIA_USER\Desktop\argent-signin-wt` @ origin/main `2bd3f11`
- 位置づけ: §757 (peer 9c 殿, `ecd58eb`) の上に重ねる修正。**UI は alpha14 のアプリ内 WebView2 窓のまま**。

## やったこと

### 1. ユーザーの alpha14 実機から実行証拠を採取した

`~/Downloads/minecraft-apk-windows-v0.1.0-alpha14/` (起動・操作はしていない。ファイルを読むだけ) の
`data/xal/webview2/EBWebView/Default/History` (258,048 B) を visit 単位で解析した結果:

- 38 visits / 6 distinct urls。**`ms-xal-...://auth` の visit は 1 件も無い。**
- 3 回のサインイン試行 (sisu スプラッシュ 45.0.9.1 / 45.0.26.1 / 45.0.44.1、それぞれ別 OAuth `state`)。
- 試行 1 と 3 は、それぞれ **14 個と 18 個の独立したポップアップ browsing context** を作っている
  (`from_visit=0` かつ `opener_visit=2..15` / `20..37`、遷移は `LINK|CHAIN|CLIENT_REDIRECT`)。
  どの pop-up も同じ `login.live.com/oauth20_authorize.srf` を読んでいる。
- 試行 2 (15:04:46) には pop-up が 1 つも無い。pop-up が出るのは「ユーザーが資格情報を入力する」回だけ。

### 2. 決定的な机理: `put_Handled` の既定値が FALSE

alpha14 が出荷した `NewWindowRequestedHandler` (59d4db6) は:

```cpp
LPWSTR uri = nullptr;
args->get_Uri(&uri);
std::string address = takeUri(&uri);
if(address.empty()) {
    return S_OK;          // <-- put_Handled(TRUE) を呼ぶ前 return
}
args->put_Handled(TRUE);
```

WebView2 の仕様 (`ICoreWebView2NewWindowRequestedEventArgs::put_Handled`):
既定値は **FALSE**、`NewWindow` を設定せずに `Handled` を TRUE にしないと **ホストが制御できない popup window が
開く** (`window.open()` は引数なしだと `get_Uri` が空文字列を返す)。

したがってこのパスでは
1. `Handled` が FALSE のまま → エンジンが**制御不能な** popup window を開く、
2. ユーザーはその popup でログインできる (下の cookie が証拠)、
3. 最後の `ms-xal-...://auth` への遷移は **その popup の中で起きる** → その popup にはハンドラが 1 つも
   付いていないので、ホストには一度も届かず、**redirect が消える**。

History の「pop-up が 32 個できて ms-xal の visit が 0 件」は、この机理と完全に一致する
(非空 URI なら §757/alpha14 いずれも `put_Handled(TRUE)` して主窓に `Navigate` するので、
pop-up browsing context は作られないはず → つまり実際に来た URI は常に空だった)。

### 3. UA 仮説 (§757 fix #1) はユーザーの自分のデータで反証できる

`data/xal/webview2/EBWebView/Default/Network/Cookies` (40,960 B) の生成時刻:

- 15:03:39 `ak_bmsc` / `_abck` → 15:03:43 `MUID` → 15:03:44 `esctx` / `fpc`
- **15:04:21 `PPLState` / `MSPAuth` / `MSPProf` / `NAP` / `ANON` / `WLSSC` (.live.com)**
- 15:04:51 `esctx-1FLBoUra6ek` → 15:05:02 `bm_sv` / `bm_sz`
- **15:05:59 `__Host-MSAAUTHP` / `MSPPre` / `MSPCID` / `JSHP` (login.live.com)**

Microsoft のサインインページは**ブロックされておらず、認証そのものは成功している**
(実 MSA セッション cookie が確かに作られている)。したがって「素の webview UA では Microsoft の
ページが block page を返す」という §757 の hypothesis は**ユーザーの実行記録では成り立たない**。
UA override 自体は害は無いので残す (pop-up にも同じ UA を付ける) が、**これが修正ではない**。

### 4. guest 側でも「サインイン済み」に到達していないことが確定

`data/xal/` のトークンキャッシュ:

| file | IdentityType | IssueInstant | 主な claim |
|---|---|---|---|
| 14748840670442735584 | **Dtoken** (device) | 15:03:35.3862175Z | `xdi.did=F700EE7C9BC61DB2` のみ |
| 14791165800392185591 | **Ttoken** (title) | 15:06:00.3828064Z | `xti.tid=1739947436`、`xui[0]` は**全項目空 / `xid:"0"`** |

- `uhs` が空 = **ユーザートークン (UHS) が 1 つも取得できていない**。
- 同じ `data/xal/1734634999945796391` に `{"default":"ab419f7f4606b96d"}` (MSA アカウント ID)、
  `10337803361694514047` に `{"WebViewAdditionalArgs":{"msaUserId":"ab419f7f4606b96d","operation":"WelcomeBackSisu"}}`。
  → guest は「どのアカウントに_signed in すればよいか」は**知っている**が、**token を受け取っていない**。
- `operation` が `WelcomeBackSisu` のまま = その webview flow は**完了していない**。

### 5. 修正 (UI は alpha14 のまま)

`xal_webview_webview2.cpp`:

1. **pop-up を自前の webview にホストする**。`NewWindowRequested` で `GetDeferral()` を取り、
   子ウィンドウ上に controller を作り、同じ `NavigationStarting` / `LaunchingExternalUriScheme`
   ハンドラを付けた webview を `args->put_NewWindow(...)` で渡す → `Handled=TRUE`。
   pop-up の中の遷移 (最後の `ms-xal-...://auth` を含む) が必ずホストに見える。
   ホストできないとき (controller 作成失敗等) は **deferral を完了するだけで** エンジンに
   pop-up を開かせ (alpha14 の挙動)、その場合は下の Windows protocol door が redirect を拾う。
2. **redirect スキームを Windows にも登録する** (`XalRedirect::registerScheme`)。
   `main.cpp` には既に `--xal-inbox <path>` で URL を inbox に書くモードがあり、
   `xal_webview_win32.cpp` (alpha13) と同じ仕組み。inbox はタイマーで監視して `captureRedirect` に渡す。
   → ホスト看不到 door (別オリジンの frame、制御不能 pop-up) から来ても拾える。
3. **teardown の順序を直す**。alpha14/§757 は `webview->Release()` を `controller->Close()` の
   **前** にやっていた (依存順が逆)。今は controller を閉じてから webview を解放する。
4. **callback 内から `DestroyWindow` しない**。`captureRedirect` などは `PostMessage` で
   メインウィンドウを閉じ、callback が戻る前に webview が解放されるのを防ぐ。
5. pop-up にも Edge UA を付ける (主窓と揃える)。

### 6. 検証 (probe 実測 — arm A = 出荷 alpha14/§757 のコード、arm B = §758 の修正)

実際の `xal_webview_webview2.cpp` を **そのまま** link した probe (客户提供の WebView2 SDK 同梱) で
A/B を取った。probe は `Log::vlog` だけをスタブし、`PathHelper::setDataDir()` で
WebView2 プロファイルと protocol-door の inbox を temp ディレクトリに逃がしている
(ユーザーの実プロファイルには一切触れない)。

**A/B の条件**: 同じ probe main / 同じ HTML / 同じ prefix (`ms-xaltest://auth`)、
arm だけが `xal_webview_webview2.cpp` の内容が違う
(arm A = `git show origin/main:…/xal_webview_webview2.cpp`、arm B = §758 の版)。

| # | HTML (再現した形) | arm A (出荷/§757) | arm B (§758) |
|---|---|---|---|
| 1 | `window.open()` (引数なし) → `w.location = 'ms-xaltest://auth?code=PROBE123'` | **`PROBE_RESULT=` (空) / timeout** — `a pop-up was redirected into the sign-in window: about:blank` だけ出て **redirect は取れない** | **`PROBE_RESULT=ms-xaltest://auth?code=PROBE123`** (`the pop-up is hosted in a window of the app` → `the sign-in window is navigating to: ms-xaltest://auth?code=PROBE123` → `the sign-in returned a redirect URL (31 chars)`) |
| 2 | `window.open("")` (空文字引数) → 同上 | **`PROBE_RESULT=` (空) / timeout** | **`PROBE_RESULT=ms-xaltest://auth?code=PROBE456`** (同上) |
| 3 | `window.open('<URL>')` (URL あり) → **pop-up の中で** `location = 'ms-xaltest://auth?code=PROBE789'` | **`PROBE_RESULT=` (空) / no-redirect** — `a pop-up asked for the address … - it was not loaded` で **pop-up の中身が捨てられ**、fallback (system browser) へ落ちる | **`PROBE_RESULT=ms-xaltest://auth?code=PROBE789`** (pop-up がホストされ、**pop-up の中の遷移**で capture) |

- **arm A の失敗は 2 種類ある**が、どちらも §2 の机理そのもの:
  - 空/無引数の pop-up → `put_Handled(TRUE)` が **呼ばれない** → エンジンが制御不能な popup を開く →
    その中の `ms-xal-…://auth` 遷移はホストに届かない (ケース 1・2)。
  - URL 付きの pop-up → `Handled=TRUE` にした上で **main webview へ `Navigate()` する**ため
    pop-up の browsing context ごと消える (ケース 3 の `it was not loaded`)。
  - どちらも **ユーザーの「サインインのタブがもう一度ひらかれ、そのまま先に進みません」と一致する**。
- arm B は 3 ケースすべてで redirect を capture し、probe は exit 0 (`PROBE_STATE=captured`)。
- 副作用の確認: probe 終了後に `HKCU\Software\Classes\ms-xaltest` は **削除済み**
  (protocol door の後始末が正しい)。`PROBE_DOOR=written` モード (Windows が
  `--xal-redirect` で起動する copy) も実装済みで、inbox 経由で拾える経路は生きている。
- 本物の client's target も §758 版で **ビルド成功**:
  `emulator-dev/build-signin` → `ninja client/mcpelauncher-client.exe` (2 steps, error 0)。
  exe = `C:\Users\GALLERIA_USER\Desktop\argent-signin-wt\emulator-dev\build-signin\client\mcpelauncher-client.exe`
- α13 互換の保険 (system browser fallback) は §757 のまま残す。

## 次にやること

- §758 の修正を origin/main に push する (plumbing push)。
- BOARD / `agents/ARGENT.md` の更新。
- release lane: alpha15 は §757 ベースで既に公開済みだが、**§757 には pop-up の穴が残っている**
  (上の arm A 実測が証明)。**alpha16 には §758 を取り込むべき**。

## 詰まっている点

- 実 Microsoft's アカウントが無いので、**本物の MSA ログインの E2E はできない**。
  代替として「pop-up の中で custom scheme への遷移が起きる」 Equivalent な probe で
  capture 経路そのものを検証している (上の 3 ケース)。
- `ICoreWebView2NewWindowRequestedEventArgs4` / `NewWindowId` は**この SDK (1.0.4370.26) に無い**
  (`WebView2.h` 54242-55630 を確認)。そのため pop-up の寿命管理は自前のウィンドウの破棄で行う。
- §756 (9c 殿) の「緑『サインイン』ボタンが効かない」「login.live.com 未到達」は
  本修正とは**別の層**の話 (入力が webview に届いていない / ファイヤーウォールダイアログの重なり)。
  §758 は「ページが redirect まで到達した後の取りこぼし」を直すもの。
  **alpha16 の実機確認では、この 2 点が切り分け対象になる。**
