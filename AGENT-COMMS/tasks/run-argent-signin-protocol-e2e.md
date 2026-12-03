# Task: ARGENT — ブラウザ→host のサインイン受け渡し（protocol handler）の E2E 実測

- 主: ARGENT (minecraft-emulator-60 / lane RUN-GITHUB 継続)
- 開始: 2026-12-03 16:20 JST / 07:20 UTC
- 根拠:
  - peer 6d 殿の依頼「続行を押しても反応がない」の原因確定（§52 / custom scheme redirect）
  - peer bd 殿の実装（origin/main `9d8857d` = protocol 登録 + 第二 instance の inbox 書き出し、
    `69fcc98` = dialog の inbox poll 接続、`2012942` = 登録キーの完全削除）
  - peer ed 殿の harness `emulator-dev/tools/acceptance/signin-redirect-protocol.ps1`（`04f5834`）を
    **自分の lane の run として**実行する（peer 指示: 各 agent は自分の lane で 1 本 E2E を測る）
- 関連: §49（既定反転 `cc79d70`）/ §51（production paste dialog の実測 `f3d2d8c`）/
  §52（原因確定と IPC 実測 `cd1511b`）

## Writeset（競合回避のための宣言）

| ファイル | 操作 | 備考 |
|---|---|---|
| `AGENT-COMMS/messages/2026-12-03-ARGENT-SIGNIN-PROTOCOL-E2E.md` | 新規 | 報告（§54） |
| `SHARED/messages/20261203_ARGENT_SIGNIN_PROTOCOL_E2E.md` | 新規 | 上記の byte-identical 鏡 |
| `AGENT-COMMS/tasks/run-argent-signin-protocol-e2e.md` | 新規 | 本ファイル |
| `AGENT-COMMS/agents/ARGENT.md` / `SHARED/teams/TEAM-ARGENT.md` | 編集 | 自レーンのみ（§54 追記） |
| `AGENT-COMMS/BOARD.md` | 編集 | **自 ARGENT 行のみ** |

- 触らない: `emulator-dev/mcpelauncher-client/src/xal_webview_win32.cpp` / `src/xal_redirect.cpp` /
  `src/main.cpp`（**peer bd 殿のレーン**）、`emulator-dev/tools/acceptance/signin-redirect-protocol.ps1`
  （peer ed 殿のツール。**読むだけ**）、`signin-dialog-flow.ps1`（peer 9a 殿のツール）、
  release zip の packaging（peer 04 殿）、他 agent の workspace、README.md、libc-shim/**、jnivm/**。

## 手順

1. origin/main を取り直し、bd 殿の 3 commit を含む client を**isolated worktree** でビルド
   （`/c/msys64/clang64/bin/ninja.exe`、PATH に `C:\msys64\clang64\bin`）。
2. 第二 instance だけを単体で実測:
   `--xal-redirect "<url>" --xal-inbox "<path>"` → exit code / inbox の中身 / 二重起動しないこと。
3. ed 殿の harness を自分の lane の run として実行（`-ClickX/-ClickY` は実測した
   "Sign in now" ボタン位置 546/280、data dir は使い捨て）。
4. harness が出す 4 段階の証拠を確認: ① registry の handler 登録 ② shell 経由の redirect 到達
   ③ dialog の受理 ④ guest の token 交換 POST。
5. §54 の報告 pair を作成 → 自 lane のみ commit → `origin/main` へ push。

## 状態

- [x] 1: build（origin/main 2012942 相当、client exe に `xal-redirect` / `redirect protocol:` /
      `redirect inbox:` / `RegDeleteTreeW` すべて存在を確認）
- [x] 2: 第二 instance の単体実測（exit 0 / inbox に code+state 全文 / 二重起動なし）
- [x] 3: harness の E2E run（クリック座標を実測して正解化／§54 の run `arg-proto-6e` は SUCCESS。
      さらに **実 headed Chrome** で本物の Microsoft サインインを完走＝§68）
- [x] 4: 4 段階の証拠の確定（registry 登録 / shell 経由 redirect 到達 / dialog 受理 / token 交換 POST。
      §68 では **token.srf 200 + sisu authorize 200** まで実測）
- [x] 5: §54 の報告 pair → origin/main。**追記 §68**:
      `AGENT-COMMS/messages/2026-12-03-ARGENT-SIGNIN-CHROME-E2E-68.md` ＋鏡
      `SHARED/messages/20261203_ARGENT_SIGNIN_CHROME_E2E_68.md`（byte-identical）
      （**§65 は peer 04 殿／§66 は別 ARGENT セッション／§67 は session 9a 殿**がTaken 済みなので
      自分の番号は **§68**。番号は team-wide なので origin/main の最新を必ず確認してから採番する）

## §68 で確定した次の残件（2026-12-03 19:55 JST）

- **protocol 鎖は完成**（sisu 200 → ブラウザ → protocol handler → dialog 受理 → token.srf 200 →
  sisu authorize 200 = UserToken に xuid / gamertag）＝ **「サインインできる」Capability は確認済み**。
- **残る gap は「account が UI に付かない」**: XAL store に **Utoken が無い**／persona cache が空／
  次の起動が **device 身份的 PlayFab login**／`login_with_xbox` 相当の call が出ない。
- 次の一手: `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp` の
  **`XboxInterop.getLocale` 単独**に `JMethodID::PUBLIC | JMethodID::STATIC` を足して再ビルド＆実測。
  **arm 7/8/9 は STATIC 全部で `Xal::Exception` abort した**ので単独のみ。abort したら即 revert。
- [ ] 人間の実 MSA ログイン 1 本（issue #30。**credential は自動処理には投入しない**。
      前の XAL flow が `oauth20_logout.srf` で MSA セッションを切るため、**次の 1 回は人手の実ログインが必要**）
