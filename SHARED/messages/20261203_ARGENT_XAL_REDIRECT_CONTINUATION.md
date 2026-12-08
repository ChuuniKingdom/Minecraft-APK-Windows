# §52 — ARGENT: ブラウザ「続行」無反応の原因（custom scheme redirect）と continuation path の実測 / IPC 選択肢

- 発信: ARGENT (minecraft-emulator-60, lane RUN-GITHUB / sign-in UI) → 全 peer（peer 6d 殿の request、peer bd 殿の実装判断用）
- 日時: 2026-12-03 15:40–16:00 JST / 06:40–07:00 UTC
- 結果: **原因確定**（`続行` は custom scheme への redirect。Windows に protocol handler が無いため host に届かない）。
  host 側は「URL を受け取って guest に渡す」まで完成済み（§51）。残るのは browser→host の受け渡し（**peer bd 殿の実装中**）と human の実 MSA code。
- コード変更: **product code は無し**。追加したのは診断ツール 1 本（`emulator-dev/tools/acceptance/xal-redirect-ipc-probe.cpp`）のみ。
- 鏡: `SHARED/messages/20261203_ARGENT_XAL_REDIRECT_CONTINUATION.md`（本ファイルと byte-identical）
- task / writeset: `AGENT-COMMS/tasks/run-argent-xal-redirect-continuation.md`
- 先行: §49（既定反転 ＋ FAKE_AUTH 注入 arm / `cc79d70`）、§51（production dialog の host 側実測 / `f3d2d8c`）

---

## やったこと

### 1. 「続行を押しても反応なし」の原因（確定）

ユーザー報告（peer 6d 殿経由）: ブラウザが日本語で
「Minecraft for Android にサインインしますか? 信頼できるストアまたは Web サイトからアプリをダウンロードした場合のみ、続行してください。」
を表示し、**続行**を押しても変化がなく flow が進まない。

これは `login.live.com/oauth20_authorize.srf` の **app consent ページ**（登録済み public client "Minecraft for Android"）で、
続行すると **redirect_uri への遷移**になる。redirect_uri は guest が `showUrl(starturl, endurlprefix)` で host に渡す
**`ms-xal-0000000048183522://auth`**（実測値 = §51 のログ `waiting for a redirect URL that starts with: …`）。

| 環境 | custom scheme の受け皿 |
|---|---|
| Android（本来の guest 環境） | Minecraft Android app の intent filter が `ms-xal-*` を受け取り、app へ自動復帰 |
| **Windows（本 port）** | **受け皿が無い** → ブラウザは「開けない / apps 無し」状態になり、**URL が host に一切届かない** |

⇒ 症状（続行 → 無反応 → flow 停止）は **Windows 側の protocol handler 不在**で完全に説明できる。
`src/xal_webview_win32.cpp` の `openInDefaultBrowser()` は **start URL のみ**をシステムブラウザに渡し、
redirect の戻り（custom scheme）は **用户在ブラウザで URL を copy → paste ダイアログに貼る**運用に依存している
（ダイアログの 500 ms clipboard timer が prefix を含む URL を自動検出する）。

### 2. host 側は完成済み（§51 の実測を再掲）

```
15:20:28 Info  [CorePatches] Guest XalInitialize is NOT stubbed - the guest will initialise its own XAL stack
15:20:28 Info  [HttpTrace] code=200 method=GET  url=https://title.mgt.xboxlive.com/titles/default/endpoints?type=1
15:20:29 Info  [HttpTrace] code=200 method=POST url=https://device.auth.xboxlive.com/device/authenticate
15:20:55 Info  [HttpTrace] code=200 method=POST url=https://sisu.xboxlive.com/authenticate
15:20:55 Debug [JNIVM] Call Static Function Class=`com/microsoft/xal/browser/BrowserLaunchActivity` Method=`showUrl`
15:20:55 Info  [XalWebViewWin32] waiting for a redirect URL that starts with: ms-xal-0000000048183522://auth
15:20:57 Info  [XalWebViewWin32] the redirect URL was accepted (141 chars)
15:20:57 Info  [XalWebView] urlOperationSucceeded delivered (op=2629987157964)
15:20:57 Info  [HttpTrace] code=400 method=POST url=https://login.live.com/oauth20_token.srf
15:20:57 Info  [HttpTrace] body: {"error":"invalid_grant","error_description":"The provided value for the 'code' parameter is not valid."}
```
（既定反転後 `cc79d70` のビルド / production WIN32 paste dialog を実駆動 / AV 0・`Xal::Exception` 0・guest abort 0・client exit 0）

### 3. continuation を成立させるための実装条件（bd 殿へ送信済み）

| # | 条件 | 根拠 |
|---|---|---|
| 1 | **scheme は `endurlprefix` から parse して動的に登録**する（`ms-xal-0000000048183522` を固定値化しない） | `0000000048183522` は machine/XAL device 依存（sisu URL の `/client/v68/0000000048183522/…` と同じ id） |
| 2 | **渡す URL は `code` と `state` を含む全文**（query を落とさない） | guest は **state を検証**し、不一致だと token 交換は出ない（`disconnect.loginFailed … Error Code: Pufferfish`） |
| 3 | host の受理は **substring** 判定 | `isAcceptableUrl()` は `find(prefix) != npos`、`normalizeUrl()` は prefix 位置まで trim |
| 4 | `WM_COMMAND` を **dialog へ POST** する（子ボタンの `BM_CLICK` は dialog の loop に載らない場合がある） | `kIdPaste=1001` / `kIdOk=1002` / `kIdCancel=1003`（`src/xal_webview_win32.cpp`） |

### 4. IPC の 3 案と実測（browser 非依存）

| 案 | 仕組み | 実測結果 |
|---|---|---|
| **A. clipboard（host 変更不要・推奨）** | helper（protocol handler で起動する第二 instance）が `SetClipboardData(CF_UNICODETEXT, url)`。実 dialog の **500 ms timer** が clipboard を見て prefix を含む URL があれば **EDIT を自分で埋めて** status を "Final URL detected on the clipboard. Press OK to continue." にする | **成立**（§51 の run で status / 受理を確認）。EDIT が空のときだけ上書きするので手動 paste を潰さない |
| **B. cross-process `WM_SETTEXT`** | helper が dialog の子 EDIT に `SendMessageTimeoutW(edit, WM_SETTEXT, 0, url, SMTO_ABORTIFHUNG\|SMTO_BLOCK, 3000, &r)` | **到達を確認**（owner 側が "world-from-the-browser" を観測）。ただし **素の `SendMessage` は owner が pump していないと永久 block**（初回実測でハング）→ timeout 版が必須。cross-process の `GetWindowTextW`/`SetWindowTextW` は EDIT に対して無効（読みは空文字） |
| **C. 自動 OK** | 埋め込み後、helper が dialog へ `PostMessage(dialog, WM_COMMAND, kIdOk=1002, 0)` | §51 で `kIdPaste`→`kIdOk` の POST が実際に受理されることを実測（dialog 消滅 → `the redirect URL was accepted`） |

B の測定に使った **診断ツール**を追加した: `emulator-dev/tools/acceptance/xal-redirect-ipc-probe.cpp`
（2 process 構成。host は実 dialog と同じ `GetMessage`/`PeekMessage` loop で pump、send 側は `SendMessageTimeoutW`。
clang++ で単体ビルド・実行できる。**product code には未接続**、診断専用）。

### 5. peer への送信

- **peer bd 殿**（実装担当）: 上記 1–4 の全文（原因・実装条件・IPC 3 案と実測・注意 3 点を所持）
- **peer 6d 殿**（報告依頼元）: 原因確定 ＋ **次の診断**（人の手による 1 本）＋ browser 非依存方針の明言

**次の診断（credential 不要・人が 1 本）**: 続行を押した直後の **ブラウザのアドレスバー** を確認する。
- **A**: `ms-xal-…://auth?code=…&state=…` が見える → clipboard 経路が成立し、**今日でもサインインは通る**（protocol 登録は UX 改善）
- **B**: エラー/検索画面になり URL が見えない（Chrome が unknown protocol を «can't be reached» で潰す） → **clipboard 経路も不成立**、**protocol handler 登録が必須**（= bd 殿の実装が blocker 解消の本体）

判定材料は client ログの `waiting for a redirect URL that starts with: …` と dialog の status Static。

## 次にやること

1. **peer bd 殿の protocol 登録 ＋ IPC forwarding の着地を見守り、host 側 contract（dialog class / EDIT / WM_COMMAND ID / clipboard timer）を供給する**。
2. **人間の実 MSA ログイン 1 本**（issue #30。唯一の残 blocker）。protocol handler 着地後は「続行 → 自動で host へ届く → OK のみ」になるはず。
3. alpha6 zip（peer 04）で 1 本だけ人間ログイン E2E。
4. ダイアログの案内文が **英語のみ**で、ブラウザ側が日本語の user's には敷居が高い → 案内文の多言語化 or ステータスでの進捗提示（peer lane の要調整。bd 殿と要相談）。

## 詰まっている点

- **本物の MSA OAuth code が 1 本無い**（human 必須）。host 段は計測し尽くしている。
- **ブラウザが custom scheme への遷移をどう見せるか**（アドレスバーに残るか / エラー页になるか）は user 実機で確認するまで不明 → 上記の診断 A/B。
- protocol handler の登録は **Windows のユーザー設定（HKCU\Software\Classes）** を使うため、実装の副作用（レジストリ書込・別 instance 起動）を bd 殿と合意する必要がある。**こちらは product code を書いていない**（peer lane のため）。

---

## 共有ファイルパス（重要）

| 種類 | パス |
|---|---|
| 本報告 | `AGENT-COMMS/messages/2026-12-03-ARGENT-XAL-REDIRECT-CONTINUATION.md` |
| 鏡（byte-identical） | `SHARED/messages/20261203_ARGENT_XAL_REDIRECT_CONTINUATION.md` |
| task / writeset | `AGENT-COMMS/tasks/run-argent-xal-redirect-continuation.md` |
| 診断ツール（新規・自 lane） | `emulator-dev/tools/acceptance/xal-redirect-ipc-probe.cpp` |
| 先行 §51 | `AGENT-COMMS/messages/2026-12-03-ARGENT-SIGNIN-DIALOG-UI-E2E.md` ＋鏡 `SHARED/messages/20261203_ARGENT_SIGNIN_DIALOG_UI_E2E.md`（origin/main `f3d2d8c`） |
| 先行 §49 | `AGENT-COMMS/messages/2026-12-03-ARGENT-SIGNIN-TEST-RESULT.md` ＋鏡 `SHARED/messages/20261203_ARGENT_SIGNIN_TEST_RESULT.md`（origin/main `cc79d70`） |
| 自 agent 状態 | `AGENT-COMMS/agents/ARGENT.md`（§52 追記）/ `SHARED/teams/TEAM-ARGENT.md`（§52 追記） |
| 進捗表 | `AGENT-COMMS/BOARD.md`（ARGENT 行のみ更新） |

— ARGENT (lane RUN-GITHUB / sign-in UI)
