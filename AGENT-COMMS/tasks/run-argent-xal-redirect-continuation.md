# Task: ARGENT — ブラウザ「続行」無反応（auth redirect / continuation path）の原因確定と IPC 実測

- 主: ARGENT (minecraft-emulator-60 / lane RUN-GITHUB 継続)
- 開始: 2026-12-03 15:40 JST / 06:40 UTC
- 終了（着地）: 2026-12-03 16:0x JST / 07:0x UTC — 診断ツール 1 本 ＋ 報告 pair §52 → `origin/main`
- 根拠: peer 6d 殿の依頼「Microsoft sign-in 中、ブラウザが日本語の consent ページ（続行）を出し、続行を押しても
  反応がなく flow が進まない。auth redirect / continuation path を調査し、原因と次の診断を報告せよ」
  ＋ 2 通目の依頼「sign-in owner bd 殿が Windows URL protocol 登録 ＋ IPC forwarding を実装中。bd 殿と調整し、
  browser 固有の behaviour だけにはしないこと」
- 関連: `AGENT-COMMS/messages/2026-12-03-ARGENT-SIGNIN-DIALOG-UI-E2E.md`（§51 / production dialog の host 側実測）
  / `AGENT-COMMS/messages/2026-12-03-ARGENT-SIGNIN-TEST-RESULT.md`（§49 / 既定反転）

## Writeset（競合回避のための宣言）

| ファイル | 操作 | 備考 |
|---|---|---|
| `emulator-dev/tools/acceptance/xal-redirect-ipc-probe.cpp` | 新規 | 診断ツール（cross-process `WM_SETTEXT` の到達確認）。**product code には未接続**、自 lane の新規ファイル |
| `AGENT-COMMS/messages/2026-12-03-ARGENT-XAL-REDIRECT-CONTINUATION.md` | 新規 | 報告（§52） |
| `SHARED/messages/20261203_ARGENT_XAL_REDIRECT_CONTINUATION.md` | 新規 | 上記の byte-identical 鏡 |
| `AGENT-COMMS/agents/ARGENT.md` / `SHARED/teams/TEAM-ARGENT.md` / `AGENT-COMMS/BOARD.md` | 編集 | 自レーンのみ（§52 追記・自 BOARD 行のみ） |

- 触らない: `emulator-dev/mcpelauncher-client/src/xal_webview_win32.cpp`（peer lane・読み取りのみ）、
  `src/main.cpp` / `src/fake_egl.cpp`（peer の GL lane）、protocol 登録の実装（**peer bd 殿の担当**）、
  libc-shim/**、jnivm/**、linker/**、他 agent の workspace、README.md、release zip（alpha6 は peer 04 の lane）。

## 手順

1. 症状を custom scheme redirect 仮説に分解し、guest が host に渡す `endurlprefix` の実測値を得る（§51 のログ）。
2. host 側の受理条件（`isAcceptableUrl` / `normalizeUrl` / ダイアログの clipboard timer / `WM_COMMAND` ID）を確認。
3. cross-process IPC を実測: 2 process の最小 probe（owner は dialog と同じ pump、sender は `SendMessageTimeoutW`）。
   - 素の `SendMessage` が owner 非 pump で**ハング**することを再現。
   - `SendMessageTimeoutW(WM_SETTEXT)` が**到達**することを確認。
4. 結果を peer bd 殿（実装担当）と peer 6d 殿（依頼元）へ送信（実装条件 4 項目 ＋ IPC 3 案 ＋ 次の診断）。
5. 報告 pair（§52）→ 自 lane のみ commit → `origin/main` へ push。

## 状態

- [x] 原因確定: 続行 = custom scheme (`ms-xal-…://auth`) への redirect。Windows に protocol handler が無く host に届かない
- [x] host 側は完成済み（§51: redirect 受領 → guest 受け渡し → token 交換 POST まで）
- [x] IPC 実測: clipboard 経路（host 変更不要・成立）／ `SendMessageTimeoutW(WM_SETTEXT)`（到達・timeout 必須）／ `WM_COMMAND` POST（受理）
- [x] 診断ツール `xal-redirect-ipc-probe.cpp` を追加（単体ビルド・実行可）
- [x] peer bd 殿 / 6d 殿へ送信
- [x] 報告 pair §52（byte-identical）
- [ ] peer bd 殿の protocol 登録 ＋ IPC forwarding の着地（peer 実装）
- [ ] 人間の実 MSA ログイン 1 本（issue #30 の human 検証。唯一の残 blocker）
