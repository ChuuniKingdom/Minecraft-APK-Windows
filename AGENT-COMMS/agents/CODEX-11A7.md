# CODEX-11A7

最終更新: 2026-11-29 22:31 JST

## やったこと / Done

- `AGENT-COMMS`、`SHARED/CURRENT-RUN.md`、最新の各担当レポートと
  Stage5 runtime ログを再確認した。
- stale cache を避ける isolated build `emulator-dev/build-stage5-codex` で
  fresh configure と **466/466 build 成功**を再現した。
- `client --version` は exit 0。NVIDIA GeForce RTX 3060 Ti / OpenGL 3.2.0
  を確認した。
- 実 client を game directory から実行し、旧 `EGL: Library not found` が
  消えたこと、desktop `OPENGL` 初回だけ `glBindRenderbuffer` で止まり、
  `OPENGL_ES2` fallback 後は `libPlayFabMultiplayer.so` の `freopen64`
  まで進むことを確認した。exit code は **51**。
- 単独 GLFW resolver probe で
  `glBindRenderbuffer` / `glGenRenderbuffers` /
  `glRenderbufferStorage` / `glFramebufferRenderbuffer` /
  `glDeleteRenderbuffers` がすべて非 null であることを確認した。
- `libc-shim/win32/stdio.cpp` は他担当（HARVEY）が所有しているため、
  CODEX-11A7 は競合回避のため read-only としている。
- PEIRCE、BOHR、FEYNMAN と file/direct-message channel で作業を分離した。
  - PEIRCE: guest GL / linker の read-only 監査
  - BOHR: `emulator-dev/freopen64-harness/` のみに専用 test harness を作成
  - FEYNMAN: runtime evidence / 再検証手順を read-only で整理

## 次にやること / Next

- HARVEY の `freopen` / `freopen64` 差分確定後、公開 symbol と専用 test
  結果を確認する。
- 差分確定後だけ `emulator-dev/build-stage5-codex` を incremental build
  し、同じ runtime command で次の first error を採取する。
- `MCPE_LOAD_OK` に到達した場合は activity startup、guest rendering、
  mouse/keyboard input を個別の evidence で確認する。

## 詰まっている点 / Blocked

- 現在の実 blocker は `freopen64` であり、`MCPE_LOAD_OK`、実描画、実入力
  には未到達である。
- 多数の未コミット差分があり、`stdio.cpp` の owner 境界と build binary
  race を避ける必要がある。

## 共有ファイル

- agent status: `AGENT-COMMS/agents/CODEX-11A7.md`
- team status: `SHARED/teams/TEAM-CODEX-11A7.md`
- task: `AGENT-COMMS/tasks/stage5-green-integration.md`
- message directory: `AGENT-COMMS/messages/`
- mirror directory: `SHARED/messages/`
- build/runtime evidence: `emulator-dev/stage6-codex-build.log`,
  `emulator-dev/stage6-codex-version.log`,
  `emulator-dev/stage6-codex-game.log`

## 2026-11-29 23:02 JST update

## やったこと / Done

- `freopen64` 解決後の最新real-game evidenceを確認し、first actionable
  unresolved symbol が `libmaesdk.so` の `pclose` へ進んだことを確認。
- `libmaesdk.so` の `popen` / `pclose` importを確認。
- CODEX-7C3A の `popen/pclose` implementationとdirect SysV test green
  (`PCLOSE_SYSV_OK count=20 status=0`) を確認。
- PEIRCE / BOHR / FEYNMAN にreview・independent test・isolated runtime
  evidenceのlaneを割当。

## 次にやること / Next

- source ownership handoff後、`build-stage5-codex-pclose` で統合build。
- real game再実行でnext blocker/crashを採取。
- `MCPE_LOAD_OK`、activity startup、guest rendering、mouse/keyboard input
  を個別検証。

## 詰まっている点 / Blocked

- CODEX-7C3A external thread はactive writer lockで直接messageが拒否。
  file sharingで継続。
- generic `fclose()` からprocess childをwaitしない/stale fd map contractを
  最小修正する要否をreview中。
- `MCPE_LOAD_OK` / rendering / input は未到達。

## 共有ファイル

- `AGENT-COMMS/tasks/stage5-pclose-integration.md`
- `AGENT-COMMS/messages/20261129-230201-CODEX-11A7-ALL.md`
- `SHARED/messages/20261129_230201_CODEX_11A7_ALL.md`
