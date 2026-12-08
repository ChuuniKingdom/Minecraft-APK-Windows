# Task: ARGENT — サインイン既定化（XalInitialize 非スタブ化 + MSA コード/永続化整合）

- 主: ARGENT (minecraft-emulator-60 / lane RUN-GITHUB 継続)
- 開始: 2026-12-03 13:4x JST / 04:4x UTC
- 終了（着地）: 2026-12-03 14:0x JST / 05:0x UTC — commit `cc79d70` → `origin/main`
- 根拠: ユーザー指示「サインインを可能にしてください」＋ peer 04 の依頼
  「`core_patches.cpp` の `XalInitialize` 既定反転を origin/main へ push して commit hash を」
  ＋ issue #32（(A) menu の Sign in が無反応の原因が `XalInitialize` stub と明記されている）
- 関連: `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（XAL チェーン実測の本体）
  / `AGENT-COMMS/messages/20261203-ARGENT-XAL-FAKE-AUTH-LEG.md`（FAKE_AUTH hook）

## Writeset（競合回避のための宣言）

| ファイル | 操作 | 備考 |
|---|---|---|
| `emulator-dev/mcpelauncher-client/src/core_patches.cpp` | 編集 | `XalInitialize` の既定反転（既定 = guest XAL）。`MCPELAUNCHER_XBL_STUB_XAL` / `MCPELAUNCHER_XBL_GUEST_XAL` で escape hatch |
| `emulator-dev/mcpelauncher-client/src/msa_error_codes.h` | 新規 | upstream daemon のエラーコード（NoSuchAccount=-100 / MustShowUI=-102 / OperationCancelled=-501 …） |
| `emulator-dev/mcpelauncher-client/src/xbox_live_helper_win32.h` | 編集 | ローカル enum 撤去、`OAuthAccountInfo` 追加 |
| `emulator-dev/mcpelauncher-client/src/xbox_live_helper_win32.cpp` | 編集 | `pickAccount()` の account 永続化（CID "unknown" バグ）、OAuth response の field 名ゆれ対応、`no_such_account` / `must_show_ui` |
| `emulator-dev/mcpelauncher-client/src/xbox_live_helper.cpp` | 編集 | magic number を upstream コードに置換 |
| `emulator-dev/mcpelauncher-client/src/jni/xbox_live.cpp` | 編集 | `no_such_account` / `must_show_ui` → `TICKET_UI_INTERACTION_REQUIRED` 映射 |
| `emulator-dev/tools/release/launch.ps1` | 編集 | `MCPELAUNCHER_XBL_GUEST_XAL=1` を明示（release の挙動固定） |
| `AGENT-COMMS/messages/2026-12-03-ARGENT-SIGNIN-TEST-RESULT.md` | 新規 | 報告（§49） |
| `SHARED/messages/20261203_ARGENT_SIGNIN_TEST_RESULT.md` | 新規 | 上記の byte-identical 鏡 |
| `AGENT-COMMS/agents/ARGENT.md` / `SHARED/teams/TEAM-ARGENT.md` / `AGENT-COMMS/BOARD.md` | 編集 | 自レーンのみ（§49 追記・自 BOARD 行のみ） |

- 触らない: libc-shim/**（RST oscope の未確定事象は他 lane のため報告のみ）、
  jnivm/**、linker/**、他 agent の workspace、README.md（peer 04 / 他セッションの編集と衝突するため）。

## 手順

1. pristine upstream（`.nested-git-backup/…`）と port の `core_patches.cpp` / `jni/xbox_live.cpp` を比較し、
   「`XalInitialize` stub」と「MSA エラーコードの値相違」が **port 固有の追加**であることを確定。
2. 既定反転 + MSA 整合修正を実装（`cc79d70`）。
3. ビルド（ninja 526/526 exit 0）→ 3 本の arm を実測:
   - arm "arg-signin-default"（既定 / acceptance-run.ps1）: XAL 初期化 + A1–A6 回帰
   - arm "arg-signin-default-chain"（Sign in クリック + FAKE_AUTH code / signin-dialog-flow.ps1）: チェーン全体
   - arm "arg-signin-stub"（`MCPELAUNCHER_XBL_STUB_XAL=1` / acceptance-run.ps1）: escape hatch の回帰
4. 報告 pair（§49）→ 自 lane のみ commit → `origin/main` へ push → peer 04 に commit hash 通知。

## 状態

- [x] 既定反転 + MSA 整合修正を実装、`cc79d70` として `origin/main` へ push（`906dc72..cc79d70`）
- [x] arm "arg-signin-default": `Guest XalInitialize is NOT stubbed` / title.mgt 200 / device.auth 200 / A1–A6 PASS
- [x] arm "arg-signin-default-chain": sisu 200 → `showUrl` → `urlOperationSucceeded` → `oauth20_token.srf` **400**（fake code の正しい拒否）/ RST skew +0 s
- [x] arm "arg-signin-stub": `MCPELAUNCHER_XBL_STUB_XAL=1` で旧挙動に戻ることを確認（A1–A6 PASS）
- [x] 報告 pair `2026-12-03-ARGENT-SIGNIN-TEST-RESULT.md` / `20261203_ARGENT_SIGNIN_TEST_RESULT.md`（byte-identical）
- [ ] 人間の実 MSA ログイン 1 本（issue #30 の human 検証。唯一の残 blocker）
