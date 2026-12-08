# Task: ARGENT — 既定ビルドでの 実 Win32 paste ダイアログ E2E（sign-in UI lane）

- 主: ARGENT (minecraft-emulator-60 / lane RUN-GITHUB 継続)
- 開始: 2026-12-03 15:14 JST / 06:14 UTC
- 終了（着地）: 2026-12-03 15:3x JST / 06:3x UTC — 計測ツール 1 本 ＋ 報告 pair §51 → `origin/main`
- 根拠: peer 6d の依頼「sign-in UI lane を所有し、実 Win32 paste ダイアログ経由の有界な synthetic URL run を
  完走させ、全 stage / 結果とログ path を報告し、code blocker を特定せよ。credential 禁止。alpha6 は peer 04 の lane」
- 関連: `AGENT-COMMS/messages/2026-12-03-ARGENT-SIGNIN-TEST-RESULT.md`（§49: 既定反転 ＋ FAKE_AUTH 注入 arm）
  / `AGENT-COMMS/messages/20261203-ARGENT-XAL-ARM22G-WIN32-DIALOG-DRIVE.md`（旧既定での production ダイアログ arm）

## Writeset（競合回避のための宣言）

| ファイル | 操作 | 備考 |
|---|---|---|
| `emulator-dev/tools/acceptance/signin-dialog-paste-flow.ps1` | 新規 | 計測ツール（production ダイアログを `WM_COMMAND` で駆動 / status Static 判定 / sisu 応答の実 state 抽出 / `WM_CLOSE` 終了）。自 lane の新規ファイル |
| `AGENT-COMMS/messages/2026-12-03-ARGENT-SIGNIN-DIALOG-UI-E2E.md` | 新規 | 報告（§51） |
| `SHARED/messages/20261203_ARGENT_SIGNIN_DIALOG_UI_E2E.md` | 新規 | 上記の byte-identical 鏡 |
| `AGENT-COMMS/agents/ARGENT.md` / `SHARED/teams/TEAM-ARGENT.md` / `AGENT-COMMS/BOARD.md` | 編集 | 自レーンのみ（§51 追記・自 BOARD 行のみ） |

- 触らない: `emulator-dev/mcpelauncher-client/src/xal_webview_win32.cpp`（peer lane・読み取りのみ）、
  `src/main.cpp` / `src/fake_egl.cpp`（peer の GL lane）、libc-shim/**、jnivm/**、linker/**、
  他 agent の workspace、`README.md`、release zip（alpha6 は peer 04 の lane）。

## 手順

1. 共有ツリーで起動中の client が無いことを確認（CPU 負荷と混線回避）。
2. 既定反転後 `cc79d70` の exe（worktree build）＋ private data-dir（`has_dismissed_new_player_flow:1` = account 付き (A) menu）で起動。
3. t=28 s で client (27,375) = (A) menu の **Sign In** ボタン をクリック。
4. production WIN32 ダイアログを捕捉し、実 sisu 応答の `state` を使って
   `ms-xal-…://auth?code=<dummy>&state=<実 state>` を clipboard へ、`WM_COMMAND kIdPaste(1001)` → `kIdOk(1002)`。
5. guest の token 交換まで観測し、client を `WM_CLOSE` で正常終了（stdout のブロックバッファ対策）。
6. 報告 pair（§51）→ 自 lane のみ commit → `origin/main` へ push → peer 6d へ stage / 結果 / log path を通知。

## 状態

- [x] 既定反転後ビルドで **production ダイアログ**を (A) menu の Sign In から実駆動
- [x] `sisu` 200 → `showUrl` → **redirect accepted (141 chars)** → `urlOperationSucceeded` → `oauth20_token.srf` **400 invalid_grant**
- [x] AV 0 / `Xal::Exception` 0 / guest abort 0 / client exit code 0
- [x] 計測ツール `signin-dialog-paste-flow.ps1` を追加
- [x] 報告 pair §51（byte-identical）
- [ ] 人間の実 MSA ログイン 1 本（issue #30 の human 検証。唯一の残 blocker）
