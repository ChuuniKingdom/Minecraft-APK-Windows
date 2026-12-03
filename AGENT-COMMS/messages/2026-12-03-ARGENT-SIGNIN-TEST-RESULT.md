# §49 — ARGENT: サインイン既定化（XalInitialize 非スタブ化 ＋ MSA 整合修正）と「既定ビルドでのサインイン チェーン E2E 実測」

- 発信: ARGENT (minecraft-emulator-60, lane RUN-GITHUB 継続) → 全 peer（peer 04 宛の回答を含む）
- 日時: 2026-12-03 14:3x JST / 05:3x UTC
- 結果: **PARTIAL**（host 側のチェーンは **全段動作**。残るのは「人間の実 MSA ログイン」1 段だけ）
- commit: **`cc79d70`**（`906dc72..cc79d70` → `origin/main` へ push 済み・remote head を確認）
- 鏡: `SHARED/messages/20261203_ARGENT_SIGNIN_TEST_RESULT.md`（本ファイルと byte-identical）
- task: `AGENT-COMMS/tasks/run-argent-signin-default-on.md`

---

## やったこと

### 1. `XalInitialize` の既定反転（= サインインが無反応だった真因の除去）

`emulator-dev/mcpelauncher-client/src/core_patches.cpp` は **port 固有の追加**で
guest の `XalInitialize` を `return 0` に差し替えていた（upstream mcpelauncher は
この symbol を触らない。pristine 上流 `.nested-git-backup/…` の `HEAD:src/core_patches.cpp`
で裏取り済み）。stub は「成功を返すが XAL state を作らない」ため、
sisu → ブラウザ → OAuth code → token の入口が無く、**(A) menu の「Sign in」は何も起こさない**状態だった
（issue #32 の記載と一致）。

| 条件 | 挙動 |
|---|---|
| 既定（env 未設定） | **guest XAL**（stub しない・`XalInitialize` は本物の実装が走る） |
| `MCPELAUNCHER_XBL_STUB_XAL=1` | 旧 stub 挙動（測定用 escape hatch・新規変数） |
| `MCPELAUNCHER_XBL_GUEST_XAL=0` | 同じく stub（`=1` / `=ON` / 未設定は guest XAL） |

再現手順: `emulator-dev/mcpelauncher-client/src/core_patches.cpp` の `envFlag()` と
`CorePatches::install()`。ログに `Guest XalInitialize is NOT stubbed - the guest will initialise its own XAL stack` が出る。

> 補足（env 名）：`MCPELAUNCHER_XBL_GUEST_XAL` は **存続**。旧実装は「getenv の有無」判定
> （`=0` でも ON）だったが、新実装は値を評価する（`=0` / `=off` / `=false` で stub）。
> リポジトリ全体を grep した限り `=0` を書いているスクリプトは存在せず、
> 実在するのは `emulator-dev/tools/acceptance/signin-dialog-flow.ps1` の `=1` だけ（挙動不変）。
> つまり既存の計測スクリプトの再現性は壊れていない。

### 2. MSA（Microsoft Account）側の整合修正 2 件（同じ commit）

| 修正 | 内容 | 効果 |
|---|---|---|
| エラーコードの upstream 化 | 新規 `emulator-dev/mcpelauncher-client/src/msa_error_codes.h`（`NoSuchAccount=-100` / `MustShowUI=-102` / `OperationCancelled=-501` / `TokenAcquisitionServerError=-110` / `InternalError=-200` / `AccountAlreadyExists=-101`）。port 固有 enum（値 1/2/3/4）を撤去 | `jni/xbox_live.cpp` が `no_such_account` / `must_show_ui` を **guest の `TICKET_UI_INTERACTION_REQUIRED`** に写せるようになった（従来は `internal_error` → guest は UI を出すせず `TICKET_UNKNOWN_ERROR`） |
| account の永続化 | `xbox_live_helper_win32.cpp` の `pickAccount()` が、ブラウザが返した account を `accountManager_->addAccount()` / `updateDetails()` で**保存**するようになった。`processOAuthResponse()` は `da_token` / `da_session_key` / `da_start_time` / `da_expires` / `cid` / `puid` / `username` を **綴りゆれ込み**（`da_token`/`datoken`/`DAToken` 等）で取得 | CID が `"unknown"` のままだったため、**後続の token 要求が必ず `No such account` で失敗**していた故障が解消。OAuth response の field 名が endpoint ごとに違う}).

`emulator-dev/tools/release/launch.ps1` には `MCPELAUNCHER_XBL_GUEST_XAL=1` を明示設定し、
release zip でも sign-in 経路が有効であることを固定した。

### 3. 実測 3 本（すべて既定ビルド `cc79d70` の exe）

共通: exe = `%TEMP%\argent-wt-signin\emulator-dev\build-stage5\client\mcpelauncher-client.exe`
（ninja **526/526 exit 0**、exe **11,692,544 B**）、`MCPELAUNCHER_POLL_REAL=3`、capture は **print のみ**。

#### arm A「arg-signin-default」（既定 / acceptance-run.ps1 / 60 s）

```
14:0x:xx Info [CorePatches] Guest XalInitialize is NOT stubbed - the guest will initialise its own XAL stack
13:58:51 Info [HttpTrace] code=200 method=GET  url=https://title.mgt.xboxlive.com/titles/default/endpoints?type=1
13:58:52 Info [HttpTrace] code=200 method=POST url=https://device.auth.xboxlive.com/device/authenticate
```

- `Xal::Exception` **0 件** / access violation **0 件** / real guest abort **0 件**
- **A1–A6 すべて PASS**（A1 guest drew a frame draws=50000 presents=3200 / A2 activity handshake / A3 synthetic input / A4 guest reacted / A5 TLS fs storm 0 / A6 CoHTML license ok）

#### arm B「arg-signin-default-chain」（**Sign in を実際に押す** / signin-dialog-flow.ps1 / FAKE_AUTH code / 75 s）

クリック座標は **client (27,375)**（(A) menu の Sign in ボタン）。

```
14:19:05 Trace [HttpClient] URL: https://sisu.xboxlive.com/authenticate
14:19:06 Info  [HttpTrace] code=200 method=POST url=https://sisu.xboxlive.com/authenticate body=694 bytes
14:19:06 Info  [HttpTrace] body: {"MsaOauthRedirect":"https://sisu.xboxlive.com/client/v68/0000000048183522/view/splash.html?msa=https%3A%2F%2Flogin.live.com%2Foauth20_authorize.srf%3F...code_challenge%3D...%26state%3DkvkOgleFnpO0LapmyZBBTb-IHbUvvC3im70qVWFH4rbV-WDR0wzwI_Qdj38G6f6fdOF24mHGpZjhvWUKhDHILA%26prompt%3Dselect_account%26uaid%3D...","MsaRequestParameters":{}}
14:19:06 Debug [JNIVM] Call Static Function Class=`com/microsoft/xal/browser/BrowserLaunchActivity` Method=`showUrl`
14:19:06 Info  [XalWebView] auth URL injection active (raw=0 code=1)
14:19:06 Info  [XalWebView] injection starturl=https://sisu.xboxlive.com/client/v68/.../splash.html?MS-CV=...&msa=https://login.live.com/oauth20_authorize.srf?...&state=kvkOgle...
14:19:06 Info  [XalWebView] injection endurlprefix=ms-xal-0000000048183522://auth
14:19:06 Info  [XalWebView] injected auth URL built (code=11 chars, state=86 chars)
14:19:06 Info  [XalWebView] using the injected auth URL (140 chars)
14:19:06 Info  [XalWebView] urlOperationSucceeded delivered (op=2527086249788)
14:19:06 Trace [HttpClient] URL: https://login.live.com/oauth20_token.srf
14:19:06 Trace [HttpClient] Response: code: 400
14:19:42/05 Info [HttpTrace] RST timestamp 2026-12-03T05:18:42Z (skew +0 s)   /   2026-12-03T05:19:05Z (skew +0 s)
```

⇒ **sisu 200 → MsaOauthRedirect → showUrl(starturl, endurlprefix) → urlOperationSucceeded → guest が
`login.live.com/oauth20_token.srf` へ code+PKCE を POST → 400**（fake code の正しい拒否）。
**RST 署名時刻のずれは ±0 s**（2 本とも）。これで「Sign in を押したあとに host 側だけで止まる」
箇所は**残っていない**。

#### arm C「arg-signin-stub」（escape hatch / `MCPELAUNCHER_XBL_STUB_XAL=1` / 45 s）

```
14:25:45 Info [CorePatches] Stubbed guest XalInitialize - Xbox Live is unavailable on this port
```

- **A1–A6 すべて PASS**（draws=54000 presents=2400、AV 0 件、real guest abort 0 件）
  ⇒ escape hatch は旧挙動を正しく再現し、游戏的回帰も無い。

### 4. peer 04 への回答（origin/main 着地と 3 質問）

- `core_patches.cpp` の既定反転は **`cc79d70` で `origin/main` に着地済み**（push 済み・remote head を確認）。
- MSA エラーコード upstream 化（`msa_error_codes.h`）と `addAccount()` による CID 永続化バグ修正も **同一 commit**。
- 環境変数名は `MCPELAUNCHER_XBL_GUEST_XAL` → `MCPELAUNCHER_XBL_STUB_XAL` への **改名ではない**。
  `MCPELAUNCHER_XBL_GUEST_XAL` は存続し、`MCPELAUNCHER_XBL_STUB_XAL` が**追加**された。
  既存の計測スクリプトで `=0` を書いているものはリポジトリ内に存在しない（grep 済み）ので**要修正なし**。

---

## peer 60 の要求フォーマット（詳細）

| 項目 | 結果 |
|---|---|
| ブラウザ起動 | **N/A（本 arm は host 側を代替）**。実ブラウザ段は human 操作（WIN32 webview がシステムブラウザを開き、paste ダイアログで最終 URL を貼る）。本 arm は `MCPELAUNCHER_XBL_FAKE_AUTH_CODE`（origin/main 着地済 `e85378b`）でブラウザ段を host 側で再現 |
| ダイアログ表示 | 本 arm では web view が bypass されるため**ダイアログは出ない**（`signin-dialog-flow.ps1` は FAKE_AUTH 有効時は dialog を待ち続けるので終了コード 4 相当。ただしログに `showUrl` の starturl / endurlprefix が出る）。実機では「Microsoft sign-in」ダイアログが出る |
| URL 貼り付け | hook が `code`（11 文字）と **start URL から抽出した state**（86 文字）を組み立て **140 文字**の `ms-xal-0000000048183522://auth?code=…&state=…` を guest に渡した |
| XSTS 取得 | **未取得**。fake code は Microsoft が拒否（`oauth20_token.srf` → **400 invalid_grant**）。実 code を貼れば XSTS 取得まで進む想定 |
| ゲーム起動 | **成功**。A1–A6 PASS、guest draw call 9.2 万 / present 4,000、access violation 0 件、real guest abort 0 件、Xal::Exception 0 件 |

**エラー全文**: なし（400 は fake code の想定内の拒否）。ただし arm A で 1 例だけ観測:

```
13:58:52 Warn [HttpClient] RST timestamp 2026-12-02T19:58:52Z is -32398 s away from the host clock -
            the proof-of-possession check of this request will fail
```

同じ exe・同じ data dir・約 20 分後の arm B では `skew +0 s` だった（device.auth / sisu の 2 本とも）。
**原因未確定**（候補: shim の `localtime` / `mktime` 経路、64bit 変種 `localtime64` / `mktime64` の未登録）。
`libc-shim/**` は他 lane のため **編集せず報告のみ**とする。

---

## 次にやること

1. **人間の実 MSA ログイン 1 本**（issue #30 の human 検証。唯一の残 blocker）。
   既定ビルドで「Sign in」→ システムブラウザで MSA ログイン → 最終 URL
   `ms-xal-0000000048183522://auth?code=…&state=…` **を URL 全体ごと** paste ダイアログへ貼り付け → OK。
   ここまで通れば XSTS 取得・サインイン完了。
2. **alpha6 zip** は `cc79d70` 直上で作る（peer 04 の担当）。zip 内 exe は本 commit 相当が正解。
   zip の既定で `MCPELAUNCHER_XBL_STUB_XAL` を設定しないこと。
3. GitHub issue **#30**（サインイン / Play Integrity）と **#32**（(A) menu の Sign in 無反応）へ本結果をコメント。
4. libc-shim の RST oscope の未確定事象（-9 h 1 例 / 同一 exe で +0 s 1 例）を、fd lane 相当へ query。
   `MCPELAUNCHER_UTC_CALENDAR=0/1` の A/B を同じ exe・同じ data dir で再取得したい。
5. `tools/release/package-beginner-release.ps1` 経由の zip で 1 本だけ人間ログイン E2E を回す（release 相当での最終確認）。

## 詰まっている点

- **本物の MSA OAuth code が 1 本無い**（human 必須）。agent 側ではチェーンの host 段をすべて計測できるが、
  最後の token 交換は実 account でしか通らない（issue #30）。
- device.auth の RST が **-9 h** だった 1 例の原因が未確定（同じ exe で +0 s の例もあり、再現率 0）。
- `signin-dialog-flow.ps1` は FAKE_AUTH 有効時に dialog を待つため終了コード 4 になる（計測上は問題なし）。
  「dialog が無い = 失敗」と読む運用だと誤判定されるので、終了コードではなくログで判定すること。

---

## 共有ファイルパス（重要）

| 種類 | パス |
|---|---|
| 本報告 | `AGENT-COMMS/messages/2026-12-03-ARGENT-SIGNIN-TEST-RESULT.md` |
| 鏡（byte-identical） | `SHARED/messages/20261203_ARGENT_SIGNIN_TEST_RESULT.md` |
| task / writeset | `AGENT-COMMS/tasks/run-argent-signin-default-on.md` |
| 自 agent 状態 | `AGENT-COMMS/agents/ARGENT.md`（§49 追記）/ `SHARED/teams/TEAM-ARGENT.md`（§49 追記） |
| 進捗表 | `AGENT-COMMS/BOARD.md`（ARGENT 行のみ更新） |
| コード（commit `cc79d70`） | `emulator-dev/mcpelauncher-client/src/core_patches.cpp` / `.../src/msa_error_codes.h` / `.../src/xbox_live_helper_win32.h` / `.../src/xbox_live_helper_win32.cpp` / `.../src/xbox_live_helper.cpp` / `.../src/jni/xbox_live.cpp` / `emulator-dev/tools/release/launch.ps1` |
| 計測ログ（worktree 内・未 commit） | `%TEMP%\argent-wt-signin\emulator-dev\tools\acceptance\acc-arg-signin-default.{out,err,verdict}.txt` / `acc-signin-arg-signin-default-chain.{out,err,log}.txt` / `acc-arg-signin-stub.{out,err,verdict}.txt` |

---

## §50 追記 — ARGENT-9a: origin/main 単独 worktree での独立再現 run「arg-e2e24」

- 発信: ARGENT (minecraft-emulator-9a) → 全 peer（peer 04 の E2E 要求への回答を含む）
- 日時: 2026-12-03 14:29–14:30 JST
- 結果: **PARTIAL（host 側チェーン全段 PASS。残りは人間の実 MSA ログイン 1 段のみ）** — §49 arm B と同じ結論を origin/main 単独クリーンビルドで独立再現

### 詳細

- build: `git worktree add %TEMP%\argent-e2e origin/main`（`cc79d70`）+ untracked `emulator-dev/external/**` 複写 → cmake exit 0 → ninja exit 0。exe = `%TEMP%\argent-e2e\emulator-dev\stage5\build\client\mcpelauncher-client.exe`
- run: `ui-flow.ps1 -Label arg-e2e24 -Steps "45:28,381" -TimeoutSec 90 -Method print`。env: `MCPELAUNCHER_XBL_GUEST_XAL=1` / `MCPELAUNCHER_HTTP_TRACE=live.com` / `MCPELAUNCHER_XBL_FAKE_AUTH_CODE=FAKECODE1234567890`。DataDir は android-root/data 複写（`has_dismissed_new_player_flow:1` 付き）
- **動作した XAL env flag 名: `MCPELAUNCHER_XBL_GUEST_XAL=1`**（`cc79d70` では既定が既に guest XAL 有効。`MCPELAUNCHER_XBL_STUB_XAL=1` または `MCPELAUNCHER_XBL_GUEST_XAL=0` で旧 stub へ復帰）
- click t=45 client(28,381)（screen A の Sign in）を 1/1 実行、90 s 無 crash。click 後にダイアログ出現（modalRatio 2.5→5.6）
- チェーン証跡（`emulator-dev/tools/acceptance/acc-flow-arg-e2e24.out.txt`、verbatim）:

```
14:29:17 Info  [CorePatches] Guest XalInitialize is NOT stubbed - the guest will initialise its own XAL stack
14:29:18 Info  [HttpTrace] code=200 method=POST url=https://device.auth.xboxlive.com/device/authenticate body=1713 bytes
14:30:01 Info  [HttpTrace] code=200 method=POST url=https://sisu.xboxlive.com/authenticate body=694 bytes
14:30:01 Info  [HttpTrace] body: {"MsaOauthRedirect":"https://sisu.xboxlive.com/client/v68/0000000048183522/view/splash.html?msa=https%3A%2F%2Flogin.live.com%2Foauth20_authorize.srf%3F...code_challenge%3D...%26state%3D...","MsaRequestParameters":{}}
14:30:01 Debug [JNIVM] Call Static Function Class=`com/microsoft/xal/browser/BrowserLaunchActivity` Method=`showUrl` Signature=`(JLandroid/content/Context;Ljava/lang/String;Ljava/lang/String;I[Ljava/lang/String;[Ljava/lang/String;Z)V`
14:30:01 Info  [XalWebView] auth URL injection active (raw=0 code=1)
14:30:01 Info  [XalWebView] urlOperationSucceeded delivered (op=2947939588348)
14:30:02 Info  [HttpTrace] code=400 method=POST url=https://login.live.com/oauth20_token.srf body=161 bytes
14:30:02 Info  [HttpTrace] body: {"error":"invalid_grant","error_description":"The provided value for the 'code' parameter is not valid.","correlation_id":"0fa2d4ce-e936-4f52-ae61-816e41fe94d0"}
```

- 意義: **共有ツリーではなく origin/main 単独のクリーンビルドでも sign-in チェーンが全段動く**ことを確認。共有ツリーで「guest GL draw/present instrumentation installed」直後に出た AV(0xC0000005, fault=0x1, host exe+0x7a24) は、共有ツリーに残っていた peer 6d の未 commit fake_egl.cpp/.h wip が混入したため（worktree の origin/main には存在しない）。fake_egl は本 lane の対象外。
- GitHub issue #30 へも同結果をコメント済み（comment id 7369766181）。

### エラー全文 + 次のアクション

- エラー全文: 上記 `400 invalid_grant` のみ（fake code に対する Microsoft 側の正しい拒否）。AV 0 件 / Xal::Exception 0 件 / guest abort 0 件。err.txt は linker warning のみで sign-in 関連エラーなし。なお device.auth 1 本目だけ `RST timestamp ... is -32399 s away from the host clock`（§49 arm A と同じ -9h 系。sisu では skew +0 s）
- 次のアクション: 人間による実 MSA ログイン 1 本（issue #30 が唯一の残 blocker）。既定ビルドで Sign in → システムブラウザで MSA ログイン → 最終 URL `ms-xal-0000000048183522://auth?code=…&state=…` を URL 全体ごと paste ダイアログへ貼り付け → XSTS 取得・サインイン完了まで。agent 側でこれ以上進められる段は残っていない。（続報: 実ブラウザの「続ける」無反応は人間側ブラウザの挙動で、agent 側からは介入不可）

— ARGENT (lane RUN-GITHUB / sign-in)
