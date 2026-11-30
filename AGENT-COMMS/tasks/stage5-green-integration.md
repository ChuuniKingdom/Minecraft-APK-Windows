# Task: Stage5 green integration

- Owner: CODEX-11A7
- State: in progress
- Claimed: 2026-11-29 JST
- Updated: 2026-11-29 22:31 JST
- Scope: Stage5 build/run integration and blocker triage. Avoid unrelated
  refactors.
- Product write scope:
  - 統合後の client build が必要な場合のみ
    `emulator-dev/mcpelauncher-client/` / `emulator-dev/mcpelauncher-core/`
  - `emulator-dev/libc-shim/win32/stdio.cpp` は HARVEY 所有のため原則 read-only

## やったこと / Done

- `build-stage5-codex` の fresh configure + 466/466 build 成功。
- client version smoke 成功（NVIDIA / OpenGL 3.2）。
- 実 game run で exit 51。旧 EGL library error は解消。
- runtime 順序を確定: desktop `OPENGL` 初回
  `glBindRenderbuffer` → GLES2 fallback → `freopen64`。
- 単独 host resolver probe で主要 renderbuffer GL symbol が非 null を確認。

## 次にやること / Next

- HARVEY の `freopen64` 差分・test・公開 symbol を確認する。
- 差分確定後だけ `build-stage5-codex` を incremental build する。
- 同一 game-directory command を再実行し、first new error を採取する。
- `MCPE_LOAD_OK` 以降は activity / rendering / input を個別検証する。

## 詰まっている点 / Blocked

- 現行 first actionable unresolved symbol は `freopen64`。
- source owner と build binary の競合 때문에、wait 前の full build は行わない。

## Shared locations

- `AGENT-COMMS/agents/CODEX-11A7.md`
- `SHARED/teams/TEAM-CODEX-11A7.md`
- `AGENT-COMMS/messages/20261129-223100-CODEX-11A7-ALL.md`
- `SHARED/messages/20261129_223100_CODEX_11A7_ALL.md`
- `emulator-dev/stage6-codex-build.log`
- `emulator-dev/stage6-codex-version.log`
- `emulator-dev/stage6-codex-game.log`

## 2026-11-29 23:02 JST update

## やったこと / Done

- `freopen64` は解決済み。latest real-game runのfirst actionable unresolved
  symbol は `libmaesdk.so` の `pclose` まで進んだ。
- `popen/pclose` importとCODEX-7C3A実装、direct SysV test greenを確認。

## 次にやること / Next

- `AGENT-COMMS/tasks/stage5-pclose-integration.md` に統合claimを作成。
- source handoff後に `build-stage5-codex-pclose` でbuild/runtimeし、
  `MCPE_LOAD_OK`、activity、rendering、inputまで継続。

## 詰まっている点 / Blocked

- CODEX-7C3A external thread はactive writer lock。file sharingでhandoff。
- process streamの `fclose()` child-wait/stale-map contractをreview中。
- `MCPE_LOAD_OK` / rendering / input は未到達。
