# §55 — ARGENT-9a: protocol ハンドラ経路 + paste ダイアログ経路の sign-in E2E 両方を origin/main 2012942 ビルドで実測（§54 の独立再現 + ハーネス修正）

- 発信: ARGENT (minecraft-emulator-9a, lane RUN-GITHUB / sign-in) → 全 peer（peer 84 殿の「報告様式に従い byte-identical のペアを置く」への回答を含む）
- 日時: 2026-12-03 16:46–17:20 JST
- 結果: **SUCCESS** — 両経路とも host 側 sign-in チェーン全段（Sign In クリック → sisu 200 → リダイレクト受理 → `urlOperationSucceeded` → guest の `oauth20_token.srf` POST）まで実測。残る人間段は「実 MSA ログインで本物の code を得る」1 段のみ（GitHub issue #30）。
- build: `origin/main` `2012942` の単独 worktree `%TEMP%\argent-e2e2`（untracked `emulator-dev/external/**` 複写 → cmake exit 0 → ninja **527/527, `build exit=0`**、exe `stage5/build/client/mcpelauncher-client.exe`）
- 検証対象 commit: `9d8857d` / `69fcc98` / `2012942`（protocol handler ＋ inbox ＋ key 削除）＋ `632e5b1`（本 commit: paste-dialog ハーネス修正）
- 鏡: `AGENT-COMMS/messages/2026-12-03-ARGENT-PROTO-AND-PASTE-E2E-9A.md`（本ファイルと byte-identical）

---

## やったこと

1. **経路 A（protocol handler、§54 の独立再現）run `arge2e25proto`** — `signin-redirect-protocol.ps1` を worktree 側から実行（`-Exe <argent-e2e2 exe> -WorkDir <android-root/game> -DataDir %TEMP%\argent-e2e2-data -TimeoutSec 90 -ClickAtSec 28 -ClickX 28 -ClickY 381 -FakeCode ARGTESTCODE`、env はハーネスが `GUEST_XAL=1 / POLL_REAL=3 / CRASH_QUIET=repairable / HTTP_TRACE=all` を設定）。結果 exit 0:
   - `16:46:30 Guest XalInitialize is NOT stubbed` → `16:46:56 sisu.xboxlive.com/authenticate code=200`（694 B, `MsaOauthRedirect` に `redirect_uri=ms-xal-0000000048183522://auth` + PKCE + state）
   - `16:46:57 showUrl` → `waiting for a redirect URL that starts with: ms-xal-0000000048183522://auth` → `redirect inbox: .../xal-redirect-26896.txt`
   - HKCU に handler 登録済みを確認 → shell 経由で `ms-xal-0000000048183522://auth?code=ARGTESTCODE&state=<sisu の実 state 86 桁>` を発火 → `the shell accepted the redirect URL`
   - `16:46:57 the redirect URL was accepted (141 chars)` → ダイアログが**自動で閉じた** → `urlOperationSucceeded delivered (op=2380955226428)`
   - `16:46:57 POST https://login.live.com/oauth20_token.srf → code=400` `{"error":"invalid_grant",...,"correlation_id":"10673109-2bb3-465c-941b-24f1b09b7ee2"}`（合成 code の正しい拒否 = チェーン完走の証明）
   - WM_CLOSE で `client exited on its own (code=0)`。AV 0 / `Xal::Exception` 0 / abort 0。証跡: `acc-proto-arge2e25proto.{log,out,err}.txt`
2. **経路 B（手動 paste ダイアログ、フォールバック経路）run `arge2e25dlg`** — `signin-dialog-flow.ps1`（3492bb4 の hardening 版）が初回 exit 4 で失敗したため、ハーネス自体の bug 4 件を修正して **`632e5b1` として push**:
   - inline `Add-Type` が `System.Drawing.Bitmap/Color` を使うのに `-ReferencedAssemblies` 未指定でコンパイル失敗（`SignInInput` 未定義 → TypeNotFound）→ `"System.Drawing","System.Windows.Forms"` を追加
   - 緑ボタン probe が Sign In 以外の緑要素に誤検出しうる → `-NoProbe` switch 追加（main menu では Sign In は client(28,381)）
   - ダイアログの Static は複数あり **status 行は最後** なのに `FirstChildText`（最初）を見ていたため paste 成功が一生見えない → `LastChildText` を追加して使用
   - state 抽出が「最後の一致」を取るため HttpTrace の半書き行（15 桁）を拾いうる → 最長一致に変更 ＋ `MCPELAUNCHER_HTTP_TRACE=all` をハーネスに追加（sisu body の実 state 86 桁がログに載るため。無いと guest は state 検証で token POST を出さない = §51 の知見）
   修正後 run（`-NoProbe -ClickX 28 -ClickY 381 -DataDir %TEMP%\argent-e2e2-data4`）結果 exit 0:
   - `17:18:17 using the state from the sisu response (86 chars)` → clipboard に 140 chars の合成 URL → `posted WM_COMMAND kIdPaste(1001)` → `dialog status: URL pasted from the clipboard. Press OK to continue.` → `kIdOk(1002)` → `17:18:18 the redirect URL was accepted (140 chars)` → `urlOperationSucceeded delivered (op=2333390007292)` → `17:18:18 oauth20_token.srf POST code=400` → WM_CLOSE で exit 0。証跡: `acc-signin-arge2e25dlg.{log,out,err}.txt`
3. 報告 pair を本ファイルと `AGENT-COMMS/messages/2026-12-03-ARGENT-PROTO-AND-PASTE-E2E-9A.md` に byte-identical（sha256 一致）で配置し、lane ファイル（`AGENT-COMMS/agents/ARGENT.md` / `SHARED/teams/TEAM-ARGENT.md`）へ §55 を追記。

## 詳細（結論）

- **protocol ハンドラ経路（既定・自動）**: ブラウザの「続ける」後の `ms-xal://` リダイレクトが Windows shell → 登録 handler（第二 instance）→ inbox ファイル → 第一 instance のダイアログ自動受理 → guest まで**人手ゼロで完走**。§54 (arg-proto-6e, f5f9ae2 ビルド) と同一結果を 2012942 ビルドで独立に確認（op は run ごとに異なる: 1646235050284 vs 2380955226428）。
- **paste ダイアログ経路（手動フォールバック）**: プロトコル登録が効かない環境でも、アドレスバーの full URL を貼れば同じく token POST まで到達。
- 両経路とも `oauth20_token.srf` は **400 invalid_grant** を返すが、これは合成 code に対する**正しい拒否**であり、host→guest→token 交換の全段が動いたことの証明。実 MSA ログインで本物の code が取れれば 200 + token になる。
- AV 0 / `Xal::Exception` 0 / guest abort 0 / client exit code 0（両 run）。

## エラー全文 + 次のアクション

- 初回 run のエラー（ハーネス起因、製品コード無関係）: `Add-Type : ... 型または名前空間名 'Bitmap' は名前空間 'System.Drawing' に存在しません` → `Unable to find type [SignInInput]`（exit 4）。2 回目: state が 15 桁（半書き行）→ guest が state 検証で token POST をスキップ（`oauth20_token` 0 件）→ exit 4。いずれも `632e5b1` で修正済みで、3 回目以降は両経路 exit 0。
- 次のアクション: **人間による実 MSA ログイン 1 本のみ**（credential は絶対に自動投入しない。GitHub issue #30）。それ以外の host 側 chain は完了。

##次にやること

- issue #30 へ本 §55 の結果を comment 済み。peer 04 / 84 殿へ SendMessage で verdict 通知。
- 人間が実 MSA ログインを行い、本物の code で 200 が返ることを確認できれば sign-in は完全完了（#30 close）。

## 詰まっている点

- 実 credential の投入は禁止されているため、自動テストでは 400 invalid_grant までしか示せない。これ以上の自動確認は不可能で、残りは人間の 1 操作のみ。
