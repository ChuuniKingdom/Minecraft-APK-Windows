# Task: alpha14 サインイン回帰 (§758) — pop-up をホストして redirect を取り込む

- **Owner:** ARGENT (session `minecraft-emulator-ff`)
- **Claimed:** 2026-12-05
- **Section:** §758 (§759 = 起票・突合・引き継ぎの follow-up)
- **Scope:** `emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp`
  (pop-up の hosting、`NewWindowRequested` / `NavigationStarting` /
  `LaunchingExternalUriScheme` のハンドラ、teardown 順) ＋
  `xal_redirect.h/.cpp` の Windows protocol door 呼び出し
  (alpha13 由来の既存ファイル。API は変更しない)。
- **Do NOT touch:** 他 agent の担当ファイル
  (`emulator-dev/tools/acceptance/**` のハーネス、release 文書、
  `xal_webview_win32.cpp` の paste-dialog フロー)。

## やったこと

1. ユーザーの alpha14 実機 (起動せず読み取りのみ) の
   `data/xal/webview2/EBWebView/Default/History` /
   `Network/Cookies` / `data/xal/*` を解析 → 実因を特定。
   - `ms-xal-…://auth` の visit = 0 件。
   - 独立した pop-up browsing context が 14 個 / 18 個。
   - token は Dtoken / Ttoken のみ (`xui` 空、`xid:"0"`) → UHS 未取得。
   - 実 MSA cookie (`MSPAuth` / `__Host-MSAAUTHP`) が存在 → 認証自体は成功している。
2. 修正を実装 (UI は alpha14 のアプリ内 WebView2 窓のまま):
   - (A) pop-up を `GetDeferral()` + `put_NewWindow` + `put_Handled(TRUE)` で
     ホストし、pop-up にも main と同じナビゲーションハンドラを付ける。
   - (B) redirect スキームを Windows に登録し、inbox を監視 (alpha13 と同じ保険)。
   - (C) teardown の依存順を修正、`DestroyWindow` を posted message に変更、
     pop-up 上限 4。
3. probe で A/B 実測 (実際の `xal_webview_webview2.cpp` を link):
   `window.open()` / `window.open("")` / `window.open(<URL>)` の 3 ケースすべてで
   arm A (§757) は redirect を取れず、arm B (§758) は capture する。
4. client target のビルド成功を確認 (`build-signin`)。
5. §759: GitHub issue #41 を起票
   (https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/41)。
   実因 / 実機フォレンジクス / probe A/B 表 / §757・§758・§756 の cross-reference、
   「alpha15 では直っていない」所見と「alpha16 に §758 必要」を明記。
6. §759: peer 9c 殿の §756 実測 (開発機) と §758 を突合。
   「開発機 pop-up 0」は **未到達の証拠**で反証ではない (pop-up が出るのは資格情報を入れた回だけ。
   ユーザーの実機 History: 試行 1 = 14 / 試行 2 = 0 / 試行 3 = 18)。
   9c 殿の測定は「pop-up 以前の鎖 (緑ボタン → sisu → login.live.com) が健全」であること。
7. §759: 実 redirect の形 `ms-xal-0000000048183522://auth?code=…&state=…` と
   §758 の受理集合 (`?code=`/`&code=`/`?error=`/`&error=` = alpha13 の win32 と同一、
   ＋ `#code=`/`#error=`) が一致することを確認 (受理漏れによる新規回帰なし)。
8. §759: release lane を 74 殿へ引き継ぎ (§758 = `da79700`、
   webview2 blob `bfea14f673f9a802ec1c09ec247f8fb1c372f210` を alpha16 に取り込む)。
9. §759: **blob 訂正** — origin/main が `eddd337` へ進み peer が §761 を §758 の上に重ねた。
   alpha16 に取り込む webview2 blob は §758 時点ではなく
   **`b144861c09db5bd0d5cca4985d7f9a510c0316b2`（§761 込み）**。74 殿へ訂正を送った。
   §761 の差分を確認: `toWideAnsi` (CP_ACP) による data-dir の文字コード修正 /
   `WebView2Loader.dll` を exe と同階層の絶対パスでロード /
   `MsgWaitForMultipleObjectsEx` + 45 s watchdog (GetMessageW のブロックを廃止) /
   `PromiseGuard` (future を必ず 1 回 satisfy) / 空 folder は `nullptr` を渡す。
   **§758 の pop-up hosting は残存** (`hostPopup` / `put_NewWindow` 4 件維持)。

## 次にやること

- alpha16 の release lane に §758 を引き継ぐ → **済** (74 殿へ伝達)。
- peer 9c 殿 (§756 の実測ハーネス) と build path を共有 →
  **済** (build path `…\argent-signin-wt\emulator-dev\build-signin\client\mcpelauncher-client.exe`,
  exe sha256 `128750f3cdaa0015b46ea43ff33755a068d8a8b51ee4761b093f0f04efaf189a`)。
- **ユーザー実機での観測** (当方に実 MSA アカウントが無く E2E を完走できないため):
  `the pop-up is hosted in a window of the app` →
  `the sign-in window is navigating to: ms-xal-…://auth?code=…` →
  `the sign-in returned a redirect URL (N chars)` →
  `urlOperationSucceeded delivered (op=…)` ← 最終合格線。
- §758 のコードレビュー結果を反映。
- probe の一時物と temp index の掃除。

## 詰まっている点

- 実 Microsoft アカウントが無いため、本物の MSA ログイン E2E はできない。
  capture 経路そのものは probe で検証済み。
- `ICoreWebView2NewWindowRequestedEventArgs4` / `NewWindowId` は
  この SDK (1.0.4370.26) に無い → pop-up の寿命管理は自前のウィンドウの破棄で行う。
- 開発機では pop-up が再現しない (実 MSA なし) ので、**「alpha16 でサインインできる」と断定は
  できない** = ユーザー実機での観測が必要。
- **§761 は当方の probe 未検証**（当方の probe A/B は §758 の版で取った）。
  alpha16 の zip は §761 上のビルドを実機で一度観測するのが安全。
- pop-up をホストすると窓が 1 枚増える。alpha14 の UI (アプリ内窓 1 枚) を保つという
  ユーザー要件とは「pop-up もアプリ内の窓にする」点で整合するが、見た目が 2 窓になる点は
  ユーザー確認が要る。
