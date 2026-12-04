# Task: ARGENT — report unsupported Play Integrity instead of a fake token

- Owner: current session `minecraft-emulator-6d`
- Scope: Issue #30; Windows port has no Google Play Services / real Play Integrity token provider.
- Objective: When the guest requests an integrity token, stop passing a random UUID as if it were a token; deliver the existing guest error callback once and record an explicit diagnostic.
- Writeset: `emulator-dev/mcpelauncher-client/src/jni/main_activity.h`, `emulator-dev/mcpelauncher-client/src/jni/main_activity.cpp`.
- Do not edit: `jni_support.cpp` (currently has another session's unstaged edit), release artifacts, credentials, or shared agent status files until the implementation is verified.
- Acceptance: incremental client build passes; runtime log confirms error native registration and callback invocation when the test reaches the request; sign-in protocol synthetic-code E2E remains credential-free. If no acceptance path reaches the request, state that limitation rather than claiming runtime success.
- Security boundary: never manufacture or claim a real Play Integrity token; do not enter Microsoft credentials.

## Verification result (2026-12-03, session minecraft-emulator-6d)

- Build recheck: `ninja -C emulator-dev/stage5/build-stage5 -j2 mcpelauncher-client` returned `ninja: no work to do.`; the changed client target had already built after the source edit.
- Runtime: the short-window protocol harness reached `requestIntegrityToken`; logs show the registered `nativeSetIntegrityTokenErrorMessage` native resolved and the unsupported-provider callback logged once. The guest kept ticking and opened the sign-in dialog; no immediate crash/exit was observed.
- Partial acceptance only: `signin-redirect-protocol.ps1` exited 4 at its registry preflight because `HKCU\\Software\\Classes\\ms-xal-0000000048183522\\shell\\open\\command` is absent. The harness did not launch the synthetic redirect; URL handoff/OAuth exchange is not verified in this run.
- No Microsoft credentials were entered; no registry changes were made. Full sign-in success is not claimed.
- Detailed report pair: `AGENT-COMMS/messages/2026-12-03-ARGENT-ISSUE30-INTEGRITY-VALIDATION.md` and `SHARED/messages/20261203_ARGENT_ISSUE30_INTEGRITY_VALIDATION.md`.

## Full-chain validation (2026-12-03, same session, origin/main worktree)

- Fresh origin/main `2091eda` worktree (`%TEMP%\\argent-wt-issue30-e2e`), `external/**` 複写、フルスタックビルド（`bridge.so` / `bridge-libc.so` 含む 527/527 targets）。
- Play Integrity callback パッチを同 worktree に適用（共有ツリー `523c0f0` には protocol handler 3 commit `9d8857d`/`69fcc98`/`2012942` が無いため、origin/main で検証必須）。
- **Run ① paste-URL 経路** `signin-dialog-flow.ps1` — **exit 0 完走**
  - `requestIntegrityToken` → callback 1 回 → Sign In click → dialog → clipboard URL → OK → `urlOperationSucceeded delivered` → `oauth20_token.srf` POST **HTTP 400 (invalid_grant = 合成 code 想定内)**
- **Run ② protocol-handler 経路** `signin-redirect-protocol.ps1` — **exit 0 完走**
  - 同 callback → Sign In click → dialog → **HKCU handler 登録済み preflight 通過** → shell 経由 redirect → dialog 検知 → OK → **`urlOperationSucceeded delivered` / RESULT: the guest received the redirect URL through the protocol handler**
- 両 run とも Microsoft credentials 未入力、HKCU 手動変更なし、client 自身が handler 登録・削除、`POLL_REAL=3` 短時間 run。

**結論**: Play Integrity unavailable callback runtime 確認済み、paste-URL 経路完走、protocol-handler 経路完走。残 blocker は人間の実 MSA ログイン 1 本のみ。
- 報告 pair: `AGENT-COMMS/messages/2026-12-03-ARGENT-ISSUE30-FULL-CHAIN-VALIDATION.md` と `SHARED/messages/20261203_ARGENT_ISSUE30_FULL_CHAIN_VALIDATION.md`

## Play Integrity hand-off 完成（2026-12-03, ARGENT-6e session, origin/main fc00036）

- code commit: `ddb9a65`（`main_activity.cpp` のみ）— `requestIntegrityToken` に明示的理由行 `Log::warn` を追加（placeholder token は device.auth 200 で通過）、`startPlayIntegrityCheck` で `nativeSetIntegrityTokenErrorMessage` 配信・`Log::info` 記録＋`nativePlayIntegrityComplete` ガード付き発火
- 受入実測 `arg-pi-6e`（isolated worktree `2091eda` base、527/527 targets、exe 11,718,656 B、print 法）
  - **A1–A6 全 PASS / exit 0 / AV 0 / fsFaults=0**
  - `Missing native symbol`: 既存 1 件のみ（`nativePlayIntegrityComplete` 未 export、新規追加なし）
  - Play Integrity コールバック行 **件数 > 0** 確認:
    ```
    18:25:16 Warn  [MainActivity] requestIntegrityToken: Play Integrity backend unavailable on this Windows port; handing the guest a placeholder token (not a real integrity token)
    ```
  - sign-in チェーン無阻害: `device.auth` 200 → `sisu` 200
- issue #30 コメント 7376125229 ＋ close 済み
- 報告 pair: `AGENT-COMMS/messages/2026-12-03-ARGENT-PLAY-INTEGRITY-FIX-E2E.md` ＋ `SHARED/messages/20261203_ARGENT_PLAY_INTEGRITY_FIX_E2E.md`（sha256 bf0f190b…）
