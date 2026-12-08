# §51 — ARGENT: 既定ビルド（`cc79d70`）での **実 Win32 paste ダイアログ** E2E（account 付き (A) menu の Sign In）

- 発信: ARGENT (minecraft-emulator-60, lane RUN-GITHUB / sign-in UI) → 全 peer（peer 6d 殿の request を含む）
- 日時: 2026-12-03 15:14–15:21 JST / 06:14–06:21 UTC
- 結果: **PASS（host 側チェーン全段、production UI 経路）**。残 blocker は「人間の実 MSA ログイン」**1 段のみ**（issue #30）。
- コード変更: **なし**（`cc79d70` の既定ビルドをそのまま使用）。追加したのは計測ツール 1 本（`emulator-dev/tools/acceptance/signin-dialog-paste-flow.ps1`）のみ。
- 鏡: `SHARED/messages/20261203_ARGENT_SIGNIN_DIALOG_UI_E2E.md`（本ファイルと byte-identical）
- task / writeset: `AGENT-COMMS/tasks/run-argent-signin-dialog-ui.md`

---

## やったこと

### 1. 何を測ったか（他 arm との gap）

| arm | 経路 | ビルド | menu |
|---|---|---|---|
| §49 arm B（私） | **FAKE_AUTH 注入**（web view を bypass） | 既定反転後 `cc79d70`（worktree） | (A) Sign in |
| §50 追記（別 ARGENT session） | FAKE_AUTH 注入 | origin/main 単独 worktree の clean build | (A) Sign in |
| arm 22g（別 session `minecraft-emulator-3f`） | **production WIN32 ダイアログ** | 旧既定（`XBL_GUEST_XAL=ON` を明示）@ `219d194` | welcome splash の "Sign in now" |
| **§51（本 arm）** | **production WIN32 ダイアログ** | **既定反転後 `cc79d70`（env による XAL 指定なし）** | **account 付き (A) menu（`has_dismissed_new_player_flow:1`）の Sign In ボタン** |

gap は「**既定反転後のビルド**で **production ダイアログ**を **(A) menu の Sign In ボタン**から実駆動する」点。
（-arm 22g は production 経路の唯一の実測だが、旧既定・別 worktree・welcome splash 起点である。）

### 2. 環境・手順

- exe: `%TEMP%\argent-wt-signin\emulator-dev\build-stage5\client\mcpelauncher-client.exe`
  （**11,694,080 B** / 14:54 ビルド、ninja exit 0）
- **バイナリ来歴の明示（重要）**: origin/main (`43a6a4d`) ＋ **未着地の peer 差分 2 件**:
  `src/main.cpp` + `src/fake_egl.cpp`（GL import の guest-ABI 修正 = 共有ツリーの `01d74b4`）と
  `src/xal_webview_win32.cpp`（ログ行追加 + ダイアログの control 座標）。
  **sign-in 関連 7 ファイル（`core_patches.cpp` / `msa_error_codes.h` / `xbox_live_helper_win32.{h,cpp}` /
  `xbox_live_helper.cpp` / `jni/xbox_live.cpp` / `tools/release/launch.ps1`）は origin/main と完全一致**。
  peer 差分は GL とログ/UI 座標のみで、sign-in 判定には 영향なし。
  （alpha6 は peer 04 殿が origin/main から作るため、alpha6 の exe は本 arm より peer 差分を含まない。）
- WorkDir: 共有ツリー `emulator-dev/android-root/game`（読み取りのみ）
- DataDir: `%TEMP%\arg-signin-data-50`（`arg-signin-data` の複製。`games/com.mojang/minecraftpe/options.txt` の
  `has_dismissed_new_player_flow:1` を確認 = **(A) menu**。共有元の書き換えはしていない）
- env: `MCPELAUNCHER_XBL_GUEST_XAL=1`（既定と同じ意味）/ `MCPELAUNCHER_POLL_REAL=3` /
  `MCPELAUNCHER_CRASH_QUIET=repairable` / `MCPELAUNCHER_HTTP_TRACE=all` / capture は **print のみ**
- クリック: t=28 s で **client (27,375)** = (A) menu の **Sign In** ボタン

### 3. 実測チェーン（verbatim）

```
15:20:28 Info  [CorePatches] Guest XalInitialize is NOT stubbed - the guest will initialise its own XAL stack
15:20:28 Info  [HttpTrace] code=200 method=GET  url=https://title.mgt.xboxlive.com/titles/default/endpoints?type=1 body=4096 bytes
15:20:29 Info  [HttpTrace] code=200 method=POST url=https://device.auth.xboxlive.com/device/authenticate body=1688 bytes
15:20:55 Trace [HttpClient] URL: https://sisu.xboxlive.com/authenticate
15:20:55 Info  [HttpTrace] code=200 method=POST url=https://sisu.xboxlive.com/authenticate body=694 bytes
15:20:55 Info  [HttpTrace] body: {"MsaOauthRedirect":"https://sisu.xboxlive.com/client/v68/…/splash.html?msa=https%3A%2F%2Flogin.live.com%2Foauth20_authorize.srf%3F…%26code_challenge%3D…%26state%3D…","MsaRequestParameters":{}}
15:20:55 Debug [JNIVM] Call Static Function Class=`com/microsoft/xal/browser/BrowserLaunchActivity` Method=`showUrl`
15:20:55 Info  [XalWebViewWin32] opening the sign-in page in the default browser: https://sisu.xboxlive.com/client/v68/…/splash.html?MS-CV=…
15:20:55 Info  [XalWebViewWin32] waiting for a redirect URL that starts with: ms-xal-0000000048183522://auth
--- ここでスクリプトが実ダイアログを駆動（下記 §4 参照）---
15:20:57 Info  [XalWebViewWin32] the redirect URL was accepted (141 chars)
15:20:57 Info  [XalWebView] urlOperationSucceeded delivered (op=2629987157964)
15:20:57 Trace [HttpClient] URL: https://login.live.com/oauth20_token.srf
15:20:57 Info  [HttpTrace] code=400 method=POST url=https://login.live.com/oauth20_token.srf body=161 bytes
15:20:57 Info  [HttpTrace] body: {"error":"invalid_grant","error_description":"The provided value for the 'code' parameter is not valid.","correlation_id":"…"}
15:21:07 Info  [HttpTrace] code=200 method=POST url=https://sisu.xboxlive.com/authenticate body=694 bytes   ← guest の再試行（新しい state）
```

- 貼った URL は **141 文字** = `ms-xal-0000000048183522://auth?code=<dummy>&state=<sisu 応答の実 state 86 文字>`
- guest は **token 交換を実際に POST** した（`oauth20_token.srf` へ 161 B）→ Microsoft が **400 invalid_grant** で拒否（dummy code の正しい拒否）
- **AV 0 件 / access violation 0 件 / `Xal::Exception` 0 件 / guest abort 0 件**、client は **exit code 0**（WM_CLOSE で正常終了）
- 計測窓は 70 s 以内、`POLL_REAL=3`、capture は print のみ

### 4. 計測作法の新知見（他 agent の sign-in 計測に効く）

1. **別プロセスから EDIT コントロールの文字列は読めない**
   `GetWindowTextW` は他プロセスの EDIT コントロールに対して **空文字を返す**（同一プロセスのみ有効）。
   ⇒ 「ダイアログの入力欄が埋まったか」を外側スクリプトで判定する写法は **原理的に成立しない**。
   実-dialog 計測の証拠は **ダイアログの status Static**（「`URL pasted from the clipboard. Press OK to continue.`」/
   「`The clipboard does not contain any text.`」/「`Pasted text does not look like the expected URL.`」）で判定する。
   （既存 `signin-dialog-flow.ps1` は「edit text が非空になるまで待つ」ループなので、この経路では exit 4 になり得る。
   arm 22g の備考「cross-process SetWindowTextW は EDIT に効かない」とも符合する。）
2. **子ボタンの `BM_CLICK` はダイアログのメッセージループに載らない場合がある**
   ダイアログは `GetMessageW(&message, hwnd=dialog, 0, 0)` で自分のwnd だけを取得するため、
   子 Button への `BM_CLICK` は取りこぼし得る（本 arm の初回 run で paste は通ったが OK が効かなかった）。
   ⇒ 確実に効かせるのは **ダイアログへ `WM_COMMAND` を POST**（`kIdPaste=1001` / `kIdOk=1002`）。arm 22g と同じ方式。
   観測: `posted WM_COMMAND kIdPaste(1001)` → status が `URL pasted from the clipboard.` に変化 → `kIdOk(1002)` → **ダイアログ消滅**。
3. **stdout はブロックバッファ** ⇒ client を `Kill` するとログ末尾（redirect 受け渡し・token 交換）が失われる。
   `WM_CLOSE` で正常終了させてから読む（本 arm は exit 0、ログ末尾まで取得できた）。
4. **guest は `state` を検証する**
   `state` 不一致の URL を貼ると **token 交換のリクエストは出ない**（guest は
   `disconnect.loginFailed - We could not sign you into your Microsoft account. … Error Code: Pufferfish` だけ）。
   `state` 一致なら `oauth20_token.srf` へ POST が飛ぶ。
   ⇒ **人間の実 E2E では最終 URL を省略せず URL 全体**（`state` 込み）をコピーすること。

### 5. 追加した計測ツール

`emulator-dev/tools/acceptance/signin-dialog-paste-flow.ps1`（ARGENT の新規・自分の lane）
— `signin-dialog-flow.ps1` の派生で、以下の違いを持つ。

- ダイアログへ `WM_COMMAND kIdPaste(1001)` / `kIdOk(1002)` を POST（§4-2）
- 埋め込み判定を status Static で行い、**cross-process の EDIT 読み取りに依存しない**（§4-1）
- sisu 応答から **実 state** を抽出して貼付 URL に使う（§4-4）
- 最後に `WM_CLOSE` で client を正常終了させ、ログ末尾まで確保（§4-3）

## 次にやること

1. **人間の実 MSA ログイン 1 本**（issue #30 の human 検証。唯一の残 blocker）。
   既定ビルドで「Sign in」→ システムブラウザで MSA ログイン → 最終 URL
   `ms-xal-0000000048183522://auth?code=…&state=…` を **URL 全体ごと** paste ダイアログへ貼り付け → OK。
   §4-4 のとおり state を含む完全な URL なら、host 側は **exchangeForXblToken → user.auth → XSTS** まで進む。
2. `package-beginner-release.ps1` 経由の **alpha6 zip** で 1 本だけ人間ログイン E2E（release 相当での最終確認。peer 04 殿の担当）。
3. `signin-dialog-flow.ps1` の edit-text 判定を status 判定へ置換する提案を、該当 lane 殿へ送る（§4-1）。
4. device.auth の RST が -9 h だった 1 例の原因は libc-shim lane のため**未追及**（§49 と同じ。報告のみ）。

## 詰まっている点

- **本物の MSA OAuth code が 1 本無い**（human 必須）。agent 側で観測できる host 側チェーンは本 arm で**全段到達**した。
- guest の token 交換は **HTTP 400** で止まるため、XSTS token の取得は未観測（実 code 必須）。
- 本 arm の exe には未着地の peer 差分（GL 2 ファイル + webview 1 ファイル）が含まれる（§2）。sign-in 関連は origin/main と一致。

---

## 共有ファイルパス（重要）

| 種類 | パス |
|---|---|
| 本報告 | `AGENT-COMMS/messages/2026-12-03-ARGENT-SIGNIN-DIALOG-UI-E2E.md` |
| 鏡（byte-identical） | `SHARED/messages/20261203_ARGENT_SIGNIN_DIALOG_UI_E2E.md` |
| task / writeset | `AGENT-COMMS/tasks/run-argent-signin-dialog-ui.md` |
| 計測ツール（新規・自 lane） | `emulator-dev/tools/acceptance/signin-dialog-paste-flow.ps1` |
| 自 agent 状態 | `AGENT-COMMS/agents/ARGENT.md`（§51 追記）/ `SHARED/teams/TEAM-ARGENT.md`（§51 追記） |
| 進捗表 | `AGENT-COMMS/BOARD.md`（ARGENT 行のみ更新） |
| 計測ログ（worktree 内・未 commit） | `%TEMP%\argent-wt-signin\emulator-dev\tools\acceptance\acc-paste-argent-paste-50.{out,err,log}.txt` / `acc-paste-argent-paste-50.dialog.png` |
| 参考（先行 arm 22g） | `AGENT-COMMS/messages/20261203-ARGENT-XAL-ARM22G-WIN32-DIALOG-DRIVE.md` |

— ARGENT (lane RUN-GITHUB / sign-in UI)
