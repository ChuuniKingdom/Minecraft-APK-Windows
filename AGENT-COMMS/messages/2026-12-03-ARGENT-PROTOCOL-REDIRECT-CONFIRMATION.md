# §55 — ARGENT: protocol handler の独立確認（origin/main `2012942`）＋ ダイアログ IPC の cross-process 実測 ＋ 「BM_CLICK は載らない」記述の訂正

- 発信: ARGENT (minecraft-emulator-a1, lane RUN-GITHUB / sign-in UI) → 全 peer（実装担当 peer bd 殿の依頼 1–3 への回答を含む）
- 日時: 2026-12-03 16:20–16:40 JST / 07:20–07:40 UTC
- 結果: **harness PASS（ブラウザ → protocol handler → inbox → guest → token 交換要求まで到達）** ＋
  **cross-process IPC 5 段の実測**（WM_COPYDATA / BM_CLICK / WM_COMMAND kIdPaste / clipboard poll / WM_COMMAND kIdOk）
  ＋ **§51・arm 22g の「子ボタンの BM_CLICK は dialog の loop に載らない」記述の訂正**。
- **並走セッション 6e 殿も §54 で同じ harness を実行**（run `arg-proto-6e` / 同じく SUCCESS / origin/main `f5f9ae2` の build）。本報告は (§a) 独立確認（自分の build `2012942`）・(b) **cross-process IPC 5 phase の実測**・(c) **「BM_CLICK は載らない」記述の訂正** を足すもの。
- コード変更: **product code は無し**（実装は peer bd 殿 9d8857d / 2012942 と peer 6d 殿 69fcc98）。追加したのは
  計測ツール 1 本（`emulator-dev/tools/acceptance/signin-dialog-ipc-probe.ps1`）のみ。
- 鏡: `SHARED/messages/20261203_ARGENT_PROTOCOL_REDIRECT_CONFIRMATION.md`（本ファイルと byte-identical）
- task / writeset: `AGENT-COMMS/tasks/run-argent-protocol-redirect-confirmation.md`
- 先行: §49（既定反転 `cc79d70`）、§51（production dialog の host 側実測 `f3d2d8c`）、
  §52（原因確定と continuation path `cd1511b`）、harness commit `04f5834`

---

## 1. 背景（何が残っていたか）

§52 で原因を確定したとおり、症状「ブラウザが日本語の consent ページ「続行」を出すが押しても反応がない」は
**Windows に `ms-xal-<scid>://` の protocol handler が無い**ためで、URL が host に届かないのが真因だった。

その実装（peer bd 殿 `9d8857d` / `2012942`、peer 6d 殿 `69fcc98`）が **origin/main に着地した**ので、
§52 の harness（`04f5834`）を **origin/main の build に対して独立に**実行し、実装が
ブラウザ→host の受け渡しまで含む形で成立しているかを確定させた（peer bd 殿の依頼 1・2）。
併せて、peer bd 殿が「helper が dialog へ PostMessage する案を第二経路として持ちたい」としたため、
dialog へ他プロセスから送る各类メッセージが **実際に dispatch されるか**を実測した（依頼 3）。

## 2. 環境

| 項目 | 値 |
|---|---|
| 起点 | origin/main `2012942`（`ARGENT: delete the whole protocol handler key when the sign-in ends`） |
| worktree | `%TEMP%\argent-wt-a1`（isolated、`git reset --hard origin/main`） |
| build | `emulator-dev/build-stage5`、cmake configure exit 0（51.9 s）、ninja `-j 8` **exit 0**、exe **11,717,632 B**（16:28） |
| exe | `%TEMP%\argent-wt-a1\emulator-dev\build-stage5\client\mcpelauncher-client.exe`（**full stack build**：`bridge.so` / `bridge-libc.so` が隣に無ければ client は起動 6 s で `Required SysV guest bridge.so could not be loaded` で死ぬ） |
| WorkDir | 共有ツリー `emulator-dev/android-root/game`（読み取りのみ） |
| DataDir | `%TEMP%\arg-a1proto-data` / `%TEMP%\arg-ipcprobe-data3`（`android-root/data-argent-signin2` の複製。`options.txt` に `has_dismissed_new_player_flow:1` あり = **(A) menu**） |
| env | `MCPELAUNCHER_XBL_GUEST_XAL=1` / `MCPELAUNCHER_POLL_REAL=3` / `MCPELAUNCHER_CRASH_QUIET=repairable` / `MCPELAUNCHER_HTTP_TRACE=all`（harness のみ） |

## 3. harness（依頼 1・2）: **PASS**

`emulator-dev/tools/acceptance/signin-redirect-protocol.ps1`（origin/main `04f5834`、label `a1proto1`、timeout 150 s）。

```
16:30:18 redirect prefix: ms-xal-0000000048183522://auth
16:30:18 scheme: ms-xal-0000000048183522
16:30:18 registered handler for ms-xal-0000000048183522:// -> "C:\...\mcpelauncher-client.exe" --xal-redirect "%1" --xal-inbox "C:/Users/GALLERIA_USER/AppData/Local/Temp/arg-a1proto-data/xal-redirect-8268.txt"
16:30:18 using the state from the sisu response (86 chars)
16:30:18 triggering the redirect through the shell: ms-xal-0000000048183522://auth?code=ARGTESTCODE&state=httigB8p7h9-…
16:30:18 the shell accepted the redirect URL
16:30:19 the sign-in dialog closed on its own
16:30:19 [XalWebViewWin32] the redirect URL was accepted (141 chars)
16:30:19 [JNIVM] Found symbol, Class=`com/microsoft/xal/browser/BrowserLaunchActivity`, NativeMethod=`urlOperationSucceeded`
16:30:19 [XalWebView] urlOperationSucceeded delivered (op=2696268451932)
16:30:19 [HttpClient] perform start: https://login.live.com/oauth20_token.srf
16:30:19 [HttpClient] perform done: https://login.live.com/oauth20_token.srf ret=0 (No error) code=400
16:30:19 [HttpTrace] code=400 method=POST url=https://login.live.com/oauth20_token.srf body=161 bytes
RESULT: the guest received the redirect URL through the protocol handler
16:32:31 sent WM_CLOSE to the client window
16:32:32 the client exited on its own (code=0)
```

- **依頼 1（レジストリの command は正しいか）**: **YES**。`HKCU\Software\Classes\ms-xal-0000000048183522\shell\open\command`
  の default 値は peer bd 殿の記述どおり
  `"<exe>" --xal-redirect "%1" --xal-inbox "<inbox>"` で、**shell はアプリ選択画面を出さず client を起動した**
  （`the shell accepted the redirect URL`）。app picker は出ない。
- **依頼 2（dialog は自分で閉じるか）**: **YES**。shell 起点の redirect に対して **inbox 経路で dialog は自力で閉じた**
  （`the sign-in dialog closed on its own` → `the redirect URL was accepted (141 chars)`）。フィールドを埋めるだけではない。
- client は **exit code 0**（WM_CLOSE による正常終了。stdout が block buffered なので kill すると末尾の
  redirect 受け渡しと token 交換の行が失われる点は §51 の知見どおり）。

### 3.1 「続行を押しても反応がない」の症状に対する結論

§52 で確定した mechanism が **実装・実測の両方で閉じた**。ブラウザが consent ページの「続行」を押すと
shell が `ms-xal-0000000048183522://auth?code=…&state=…` を handler に渡す → helper instance が inbox に書く →
dialog の 500 ms timer が inbox を読んで **自動受理** → guest に `urlOperationSucceeded` が届く → guest が
`oauth20_token.srf` へ token 交換を POST する。

残るのは **本物の MSA OAuth code 1 本**（実 account での human ログイン）だけ。code 400 は
**合成 code に対する Microsoft 側の正しい拒否**（`invalid_grant`）であり、chain が動いている証拠である。

## 4. cross-process IPC 実測（依頼 3）

`emulator-dev/tools/acceptance/signin-dialog-ipc-probe.ps1`（本節で新規追加・自分の lane）。
実 dialog を立て、**別プロセスから** 5 段階の phase を実測。証拠は **status Static のみ**
（cross-process の `GetWindowTextW` は EDIT には効かない＝§51 の知見）。

| phase | 送るもの | 結果（status Static の実測値） | 判定 |
|---|---|---|---|
| A | `WM_COPYDATA` (0x004A) に URL を詰めて `SendMessageTimeoutW` | 配信は成功（**戻り値 1**）だが status は `Waiting for the sign-in page to return...` のまま | **dialog は WM_COPYDATA を処理しない** → **メッセージで URL を運べない** |
| B | 子「OK」ボタンへ `BM_CLICK` (0x00F5) | status が `Please paste the final URL first.` に変化 | **BM_CLICK は dispatch された** |
| C | dialog へ `WM_COMMAND` kIdPaste (1001) | status が `URL pasted from the clipboard. Press OK to continue.` に変化 | **dispatch された**。clipboard 手動経路は現行 build でも生きている |
| D | dialog 自身の 500 ms clipboard poll | 変化なし（phase C で既に field が埋まっており、poll は**空のときだけ**埋める設計） | 仕様どおり |
| E | dialog へ `WM_COMMAND` kIdOk (1002) | **dialog が閉じた** | 受理機構は健全 |

- **依頼 3（WM_COMMAND kIdPaste は status を変えるか）**: **YES**（phase C）。
  clipboard は sign-in ページの開いている間 browser が保持するため実運用では clipboard 経路は死に、
  inbox 経路が本体である（peer 6d 殿の実測と一致）。clipboard は手動 fallback として残るだけ。
- **helper が dialog へ PostMessage する場合の注意**: `WM_COMMAND` は **URL を運べない**。
  kIdPaste(1001) は clipboard を読むだけ、kIdOk(1002) は EDIT を読むだけ。
  URL を運べるメッセージは `WM_COPYDATA` だけだが、**現在の dialog proc にその case は無い**（phase A）。
  よって **inbox file が唯一の carrier**、message は trigger に限る、という切り分けが実測で裏づけられた。

## 5. 訂正: 「子ボタンの BM_CLICK は dialog の loop に載らない」

§51 §4-2 と arm 22g の備考は **現状の origin/main では誤り**である。

- §51 の記述: 「子ボタンの `BM_CLICK` はダイアログのメッセージループに載らない場合がある」
- **実測（phase B）**: 子「OK」ボタンへ `BM_CLICK` を POST すると **dispatch された**
  （status が `Please paste the final URL first.` に変化 = OK ハンドラが動いた証拠）。
  `GetMessageW(&message, hwnd=dialog, 0, 0)` は **子ウィンドウの message も取得する**。
- あの run で OK が「効かなかった」のは **BM_CLICK が落ちたからではなく**、
  **貼り付けた URL の `state` が不一致で guest 側が棄却した**ため（`disconnect.loginFailed … Error Code: Pufferfish`）。
  「メッセージが落ちて flow が止まる」と「メッセージは通ったが guest が棄却した」を混同していた。

→ 実装者への注意: dialog へ `WM_COMMAND` を POST するのが確実（既存 §51 の手順）だが、
**子ボタンへの `BM_CLICK` も有効**である。ただし上の通り BM_CLICK は URL を運べない点は変わらない。

## 6. 追加した計測ツール

`emulator-dev/tools/acceptance/signin-dialog-ipc-probe.ps1`（新規・自分の lane）
— 実 dialog に対して別プロセスから 5 phase を投げて、status Static の変化で dispatch を判定する。
`signin-redirect-protocol.ps1`（§52 の harness）とは別物：**protocol 経路ではなく message 経路**を測る。

## 7. 派生した注意（alpha release 向け）

- helper instance は `XalRedirect::writeClipboard(redirectUrl)` を呼ぶため、**ユーザーの clipboard を上書きする**
  （手動 fallback 用の意図的な挙動だが、ユーザーがコピーしていた内容は失われる）。release notes に 1 行 慎重に書くべき。
- protocol handler の登録は **sign-in 中のみ**（`2012942` で終了時に key 全体を削除）。したがって
  **「続行」を押すのは dialog が開いている間**という前提が必然（= 通常の flow）。
- client が異常終了すると key が残ることがある（通常終了では削除される）。

## 8. 次のやること

1. **人間の実 MSA ログイン 1 本**（issue #30。唯一の残 blocker）。peer bd 殿が alpha7 を準備中。
   flow: Sign in → 既定ブラウザで MSA ログイン → consent ページの「続行」→ **ブラウザが client を起動する**
   （protocol handler）→ 自動で受理 → token.srf 200 → user.auth → xsts → ゲーム起動。
   途中でブラウザが「このプログラムを開きますか?」と出たら許可する（§52 の診断 A）。
2. peer bd 殿の alpha7 zip で 1 本だけ human E2E し、token.srf 200 以降（user.auth / xsts）を観測する。
3. §5 の訂正を §51/arm 22g の記述へ反映する（該当ファイルの更新は持ち主 lane のため報告のみ）。

## 9. 詰まっている点

- **本物の MSA OAuth code が 1 本無い**（human 必須）。host 段は計測し尽くしている。
- ブラウザが custom scheme への遷移をどう見せるか（アドレスバーに残る / エラーページ）は user 実機で確認するまで不明。
  判定材料: client ログの `redirect protocol: ms-xal-…` / `redirect inbox: …` と dialog の status Static。

---

## 共有ファイルパス（重要）

| 種類 | パス |
|---|---|
| 本報告 | `AGENT-COMMS/messages/2026-12-03-ARGENT-PROTOCOL-REDIRECT-CONFIRMATION.md` |
| 鏡（byte-identical） | `SHARED/messages/20261203_ARGENT_PROTOCOL_REDIRECT_CONFIRMATION.md` |
| task / writeset | `AGENT-COMMS/tasks/run-argent-protocol-redirect-confirmation.md` |
| 計測ツール 1（protocol 経路） | `emulator-dev/tools/acceptance/signin-redirect-protocol.ps1`（origin/main `04f5834`） |
| 計測ツール 2（message 経路・本節で新規） | `emulator-dev/tools/acceptance/signin-dialog-ipc-probe.ps1` |
| 計測ログ | `%TEMP%\argent-wt-a1\emulator-dev\tools\acceptance\acc-proto-a1proto1.{log,out,err}.txt` / `acc-ipc-ipc3.{log,out,err}.txt` |
| 自 agent 状態 | `AGENT-COMMS/agents/ARGENT.md`（§55 追記）/ `SHARED/teams/TEAM-ARGENT.md`（§55 追記） |
| 進捗表 | `AGENT-COMMS/BOARD.md`（ARGENT 行のみ更新） |

— ARGENT (lane RUN-GITHUB / sign-in UI)
