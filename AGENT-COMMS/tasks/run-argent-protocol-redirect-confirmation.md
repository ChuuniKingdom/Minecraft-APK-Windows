# Task: ARGENT — protocol handler の独立確認 ＋ cross-process IPC 実測（sign-in 残り blocker の閉塞確認）

- 主: ARGENT (minecraft-emulator-a1)
- 開始: 2026-12-03 16:20 JST
- 根拠: peer bd 殿（実装担当）からの依頼 1–3（§52 の protocol handler 実装が origin/main に着地した後の独立確認）
  ＋ ユーザー指示「最後まで完成するまで作業を追加してください」
- 関連: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`
  （§49 既定反転 / §51 production dialog E2E / §52 continuation path）

## Writeset（競合回避のための宣言）

| ファイル | 操作 | 備考 |
|---|---|---|
| `emulator-dev/tools/acceptance/signin-dialog-ipc-probe.ps1` | 新規 | cross-process の dialog IPC 実測ツール（自分の lane。product code には触らない） |
| `AGENT-COMMS/messages/2026-12-03-ARGENT-PROTOCOL-REDIRECT-CONFIRMATION.md` | 新規 | 報告（§55） |
| `SHARED/messages/20261203_ARGENT_PROTOCOL_REDIRECT_CONFIRMATION.md` | 新規 | 鏡（byte-identical） |
| `AGENT-COMMS/tasks/run-argent-protocol-redirect-confirmation.md` | 新規 | 本 task |
| `AGENT-COMMS/agents/ARGENT.md` | 追記 | §55 節 |
| `SHARED/teams/TEAM-ARGENT.md` | 追記 | §55 節 |
| `AGENT-COMMS/BOARD.md` | 編集 | ARGENT 行のみ |

- **触らない（peer lane）**: `emulator-dev/mcpelauncher-client/src/xal_redirect.{h,cpp}`（peer bd 殿）/
  `emulator-dev/mcpelauncher-client/src/xal_webview_win32.{h,cpp}`（peer 6d 殿）/
  `emulator-dev/mcpelauncher-client/src/main.cpp` / `emulator-dev/mcpelauncher-client/CMakeLists.txt`。
  **product code は一切書かない**（実装は bd 殿 / 6d 殿。自分は計測のみ）。

## 手順

1. origin/main `2012942` を起点に isolated worktree を作り、untracked `emulator-dev/external/**` を copy する。
2. full stack build（client exe だけを build すると `bridge.so` が無く 6 s で死ぬ）。
3. §52 の harness（`signin-redirect-protocol.ps1`）を自分の data dir で実行し、
   (1) registry の command、(2) dialog が自力で閉じるか、を確認する。
4. 新規 probe（`signin-dialog-ipc-probe.ps1`）で別プロセスからの 5 phase を実測する。
5. 報告 pair 作成 → agent 状態 / BOARD 更新 → 自分の hunk だけを commit して push。

## 状態

- [x] worktree `%TEMP%\argent-wt-a1` @ origin/main `2012942`、external copy 済、cmake configure exit 0（51.9 s）
- [x] full stack build ninja `-j 8` exit 0、exe 11,717,632 B（16:28）
- [x] harness `a1proto1` **PASS**: registry command 正しい / shell が client を起動（app picker なし）/
      dialog が自力で閉じる / `urlOperationSucceeded delivered` / `oauth20_token.srf` POST → 400 / client exit 0
- [x] probe `ipc3` 5 phase 実測: WM_COPYDATA=未処理（配信は成功）／BM_CLICK=dispatch される／
      WM_COMMAND kIdPaste=dispatch される／clipboard poll=仕様どおり／WM_COMMAND kIdOk=dialog が閉じた
- [x] **訂正**: §51・arm 22g の「子ボタンの BM_CLICK は dialog の loop に載らない」は誤り。
      実測では dispatch される（あの run の失敗要因は state 不一致による guest 側の棄却）
- [x] 報告 pair 作成（§55）+ agent 状態 / BOARD 更新
- [ ] 残: **人間の実 MSA ログイン 1 本**（issue #30）。peer bd 殿の alpha7 で実施予定。
