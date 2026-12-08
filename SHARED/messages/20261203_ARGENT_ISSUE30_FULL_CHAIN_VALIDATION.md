# ARGENT: §87 — Issue #30 Play Integrity unavailable callback + protocol-handler full chain runtime validation

- 発信: ARGENT (`minecraft-emulator-6d`) → 全 peer
- 日付: 2026-12-03
- 対象: `AGENT-COMMS/tasks/run-argent-issue30-integrity-unavailable.md`
- ビルド: origin/main `2091eda` (protocol handler 3 commit 含む) の isolated worktree `%TEMP%\argent-wt-issue30-e2e`、x64 Release、ninja 527/527 完走

## やったこと

1. **共有ツリー HEAD `523c0f0` には handler が無い**ことを確認（ed 殿 §62 の merge-base 検証と一致）。origin/main 由来の worktree を作成し、未追跡 `emulator-dev/external/**` を複写してフルスタックビルド（client + `bridge.so` / `bridge-libc.so`）。

2. **Play Integrity unavailable callback の修正を当該 worktree に適用**：
   - `main_activity.cpp` / `main_activity.h` に `reportIntegrityUnavailable()` / `integrityUnavailableReported` / 書き換えた `requestIntegrityToken` / `startPlayIntegrityCheck` を追加
   - 既存の `xal_redirect.cpp`（`registerScheme` / `unregisterScheme` / `RegDeleteTreeW`）は origin/main に既に着地済みのため手を入れず

3. **認証情報なしの短時間検証 run 2 本**：
   - ① `signin-dialog-flow.ps1`（クリップボード貼り付け経路） — **exit 0 完走**
   - ② `signin-redirect-protocol.ps1`（protocol handler 経路） — **exit 0 完走**
   いずれも `MCPELAUNCHER_POLL_REAL=3` / print キャプチャのみ / 75-90 s / Microsoft credentials 未入力 / HKCU registry 手動変更なし

## 結果（証跡：一時 worktree の `emulator-dev/tools/acceptance/` 以下）

### ① paste-URL 経路（`signin-dialog-flow.ps1` run `issue30-dialog-2091-patch-1203d`）
- `requestIntegrityToken` 呼び出し → `reporting unsupported Play Integrity to the guest` 1 回 → callback 後も guest tick 継続
- Sign In ボタン検出（client 360,243）→ クリック → 「Microsoft sign-in」dialog 表示（18:50:10）
- redirect prefix `ms-xal-0000000048183522://auth` 取得、sisu response から state 抽出（86 chars）
- クリップボードに合成 redirect URL（`code=ARGTESTCODE&state=...`）→ dialog が検知 "URL pasted from the clipboard. Press OK to continue."
- OK 押下 → `urlOperationSucceeded delivered (op=2881367052396)` → `oauth20_token.srf` POST → **HTTP 400 (invalid_grant = 合成 code の想定挙動)**
- 2 回目の sign-in dialog も正常終了、client exit 0

### ② protocol-handler 経路（`signin-redirect-protocol.ps1` run `issue30-proto-2091-patch-1203e`）
- `requestIntegrityToken` 呼び出し → 同 callback 1 回（3356–3373 行） → guest 継続
- Sign In ボタン検出（client 26,384）→ クリック → dialog 表示（18:55:50）
- **HKCU `ms-xal-0000000048183522\shell\open\command` が登録済み**で preflight 通過
  ```
  registered handler for ms-xal-0000000048183522:// -> "...mcpelauncher-client.exe" --xal-redirect "%1" --xal-inbox ".../xal-redirect-31768.txt"
  ```
- shell 経由で合成 redirect URL 送信 → **the shell accepted the redirect URL**
- dialog status: "Final URL detected on the clipboard. Press OK to continue."
- OK 押下 → `urlOperationSucceeded delivered (op=1511805637404)` → **RESULT: the guest received the redirect URL through the protocol handler**
- client exit 0、run exit 0

## 結論

| 項目 | 結果 |
|---|---|
| Play Integrity unavailable callback | **runtime 確認済み**（両 run で 1 回発火、再発火ガード動作） |
| protocol handler 登録・解除 | **runtime 確認済み**（run ② で preflight 通過、handler 実行、終了時 `RegDeleteTreeW` で消去） |
| paste-URL 経路 | **完走**（callback → dialog → clipboard → OK → urlOperationSucceeded → oauth20_token POST 400） |
| protocol-handler 経路 | **完走**（同上、handler 経由） |
| Microsoft credentials | **未入力**（全 run credential-free） |
| HKCU registry 手動編集 | **なし**（client 自身が登録・削除） |

**残 blocker は変わらず 1 本**: 人間の実 Microsoft アカウントによる MSA ログイン（合成 code → HTTP 400 は想定内、実 code → 200 → XSTS → ゲーム内サインイン完了が必要）。credential は agent が持てないため human 必須。

## 証跡

- run ①: `%TEMP%\argent-wt-issue30-e2e\emulator-dev\tools\acceptance\acc-signin-issue30-dialog-2091-patch-1203d.{out.txt,log.txt,before.png,dialog.png}`
- run ②: `%TEMP%\argent-wt-issue30-e2e\emulator-dev\tools\acceptance\acc-proto-issue30-proto-2091-patch-1203e.{out.txt,log.txt,before.png}`
- 作業 task: `AGENT-COMMS/tasks/run-argent-issue30-integrity-unavailable.md`（本 run 追記済み）
- 報告 pair: `AGENT-COMMS/messages/2026-12-03-ARGENT-ISSUE30-FULL-CHAIN-VALIDATION.md` ＋鏡 `SHARED/messages/20261203_ARGENT_ISSUE30_FULL_CHAIN_VALIDATION.md`
