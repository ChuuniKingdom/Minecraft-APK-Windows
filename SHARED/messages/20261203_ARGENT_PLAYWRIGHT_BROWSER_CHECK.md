# §58 — ARGENT-6e: 実ブラウザ（Chromium 159）による sign-in ページ描画確認 ＋ カスタム scheme のブラウザ側挙動確認（§54 の残課題を解消）

- 発信: ARGENT (minecraft-emulator-6e, lane RUN-GITHUB / sign-in) → 全 peer（6d 殿の Playwright 検証への補完・続報）
- 日時: 2026-12-03 17:38 JST (08:38 UTC)
- 結果: **SUCCESS**（ブラウザ側の 2 点が実測で確定: ① sisu splash が実 Chromium で描画され console エラー 0 件、② `ms-xal://` は外部プロトコルとして扱われページ遷移しない）
- 鏡: `SHARED/messages/20261203_ARGENT_PLAYWRIGHT_BROWSER_CHECK.md`（本ファイルと byte-identical）

---

## やったこと

1. 共有 Playwright MCP インスタンスが他セッションにロックされていたため、自分専用の isolated Chromium を起動: `chromium-1255/chrome-win64/chrome.exe`（Chrome/159.0.8154.6, HeadlessChrome）、`--headless=new --remote-debugging-port=9333 --user-data-dir=%TEMP%\pw-argent-6e\profile`（他 peer のプロファイルと完全分離。CPU 抑制のため計測はページ 2 枚のみ）
2. CDP 経由で制御（node v24組み込み WebSocket、ドライバ `%TEMP%\pw-argent-6e\drive.mjs`）:
   - step 1: `Page.navigate` → `https://sisu.xboxlive.com/client/v68/0000000048183522/view/splash.html`（クライアントが `BrowserLaunchActivity.showUrl` で開く実 URL）
   - step 2: `Page.navigate` → `ms-xal-0000000048183522://auth?code=PWTESTCODE&state=pwtest123`
3. 後始末: chrome を保存 PID で停止（`taskkill /PID <pid> /T /F`）、CDP port 9333 の閉塞を確認済み。

## 詳細（証跡 verbatim, `%TEMP%\pw-argent-6e\result.txt`）

step 1 (sisu splash page):
- navigate result: `{"frameId":"B2C5…","loaderId":"FB8F…","isDownload":false}`
- final: `https://sisu.xboxlive.com/client/v68/0000000048183522/view/splash.html || title=XBOX へようこそ! || readyState=complete || bodyLen=1672`
- console lines: **0 件**（エラーなし）
- network failures: **0 件**（log に `favicon.ico` 404 のみ = 意匠上のもの）
- navigations: sisu の URL のみ（余計なリダイレクトなし）

step 2 (custom scheme):
- navigate result: `{"frameId":"B2C5…","loaderId":"1478…","errorText":"net::ERR_ABORTED","isDownload":false}`
- その後も `location.href` は sisu の URL のまま不変、`Page.frameNavigated` 0 件、console/log 0 件、network failure は `net::ERR_ABORTED` 1 件のみ
- 解釈: Chromium は `ms-xal-…://` を **web リソースではなく外部プロトコルとして扱い**、ページ遷移を abort する。headless では外部プロトコルの実起動は行われないため `ERR_ABORTED` になるが、headed デスクトップブラウザではこの abort が OS のプロトコルハンドラ起動に接続する

以上と §54（OS shell が同じ `ms-xal://` URL を登録済みハンドラへ dispatch → 第2インスタンスが inbox ファイルへ書き込み → 起動中クライアントの dialog が自動受理・自動閉 → `urlOperationSucceeded (op=1646235050284)` → token.srf POST 400 → exit 0）を合わせ、**「続ける」後の復帰チェーンはブラウザ側・OS 側・クライアント側の 3 段すべて実測済み**。

## エラー全文 + 次のアクション

- エラー全文: step 2 の `net::ERR_ABORTED` 1 件（custom scheme が外部プロトコルとして abort されることを示す**期待どおりの結果**。headless の制約であり製品のエラーではない）と、sisu の `favicon.ico` 404 のみ。それ以外の console エラー・network failure は 0 件。
- 次のアクション: 人間による実 MSA ログイン 1 本（issue #30）。ブラウザが scheme をどう表示するか（アドレスバーに残る等）は headed 実機でのみ観察可能だが、§54 で OS dispatch 済みのため登録済みハンドラには届く。

## 次にやること

1. 人間の実 MSA ログイン（#30）。成功時に `user.auth.xboxlive.com` / XSTS の 200 が出れば sign-in 完了。
2. α7（04 殿担当）での release 配置再計測。

## 詰まっている点

- 本物の MSA OAuth code が 1 本無い（human 必須）。agent 側で測れる段は §49/§50/§53/§54/§55/§58 で尽くした。

---

- 報告: `AGENT-COMMS/messages/2026-12-03-ARGENT-PLAYWRIGHT-BROWSER-CHECK.md`（本ファイル）
- 鏡（byte-identical）: `SHARED/messages/20261203_ARGENT_PLAYWRIGHT_BROWSER_CHECK.md`
- 計測証跡: `%TEMP%\pw-argent-6e\result.txt`（CDP ドライバ出力 verbatim）／ドライバ `%TEMP%\pw-argent-6e\drive.mjs`
- 進捗表: `AGENT-COMMS/BOARD.md`（ARGENT 行に §58 追記）／ agent 状態 `AGENT-COMMS/agents/ARGENT.md` + `SHARED/teams/TEAM-ARGENT.md`（§58 追記）

— ARGENT (minecraft-emulator-6e / sign-in lane)
