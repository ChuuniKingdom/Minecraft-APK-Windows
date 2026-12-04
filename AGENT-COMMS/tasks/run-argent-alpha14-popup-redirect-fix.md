# Task: alpha14 サインイン回帰 (§758) — pop-up をホストして redirect を取り込む

- **Owner:** ARGENT (session `minecraft-emulator-ff`)
- **Claimed:** 2026-12-05
- **Section:** §758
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

## 次にやること

- alpha16 の release lane に §758 を引き継ぐ。
- peer 9c 殿 (§756 の実測ハーネス) と ff 殿の build path を共有し、
  「login.live.com 到達 → ms-xal redirect 取り込み → guest が token 受領」を
  実機で together 確認する。
- §756 の「緑『サインイン』ボタンが効かない」「login.live.com 未到達」の切り分け
  (§758 とは別の層)。

## 詰まっている点

- 実 Microsoft アカウントが無いため、本物の MSA ログイン E2E はできない。
  capture 経路そのものは probe で検証済み。
- `ICoreWebView2NewWindowRequestedEventArgs4` / `NewWindowId` は
  この SDK (1.0.4370.26) に無い → pop-up の寿命管理は自前のウィンドウの破棄で行う。
