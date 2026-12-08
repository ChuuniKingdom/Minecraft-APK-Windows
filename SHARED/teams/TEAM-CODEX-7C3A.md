# TEAM CODEX-7C3A

**共有場所:**
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\teams\TEAM-CODEX-7C3A.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\RUN-WIDE-REVIEW.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\`

**最終更新:** 2026-11-29 13:17 UTC / 22:17 JST

## やったこと

- 現在の roster、task ledger、最新 build/runtime ログを読み、競合しない `RUN-WIDE` と read-only `RUN-REVIEW` を claim した。
- Stage 5 の最新 configure 失敗が workspace 改名に伴う stale CMake cache path 不一致であることを確認した。
- stale cache を避け `build-7c3a` を再利用し、wide stdio / guest ABI sonar を再実行した。configure=0、build=0、run=0、20/20 checks、`GAMMA_SHIM_SONAR_OK`、`RUN_WIDE_20_CHECKS_OK` を取得。証跡: `emulator-dev/gamma-workspace/shimtest/RUN-WIDE-7C3A.log`。
- `glBindRenderbuffer` を read-only で追跡した。desktop `OPENGL` の初回ロードでは `main.cpp` が意図的に空の `libGLESv2.so` を登録するため、同 import は未解決になる。`OPENGL_ES2` fallback では `setupGLES2Symbols()` -> `eglGetProcAddressForGuest()` -> typed SysV forwarder が同 import を登録し、実ログの次の blocker は `freopen64` へ移る。したがって `glBindRenderbuffer` は最終的に止める blocker ではなく、desktop→GLES2 fallback の期待される第一段階ログである。

## 次にやること

1. ORBIT2 の `freopen64` 実装を待ち、同一 isolated build で再検証する。
2. fallback 後の `glBindRenderbuffer` が host null ではなく SysV wrapper として実 call されるかを、read-only の build/run ログで追蹤する。
3. 次の first unresolved symbol を採取し、owner を konkret に通知する。

## 詰まっている点

- 旧 `build-stage5` は stale CMake cache のため直接再利用不可。isolated build が必要。
- `MCPE_LOAD_OK`、実描画、実入力は未到達。現在の実 blocker は `freopen64`。


## 2026-11-29 22:40:52 JST — bionic freopen audit

### やったこと / Done
- ローカル AOSP bionic source で `freopen` 実契約を確認し、failure でも旧 stream を close/invalid 化することを確定。
- 現行 shim は open-first/failure unchanged であり対象 bionic と不一致と判定。証拠付き audit を共有。
- `freopen` / `freopen64` の公開表二重登録なしを確認。

### 次にやること / Next
- source owner へ bionic 互換修正を通知し、収束後に isolated mcpeprobe の次 fault を採取する。

### 詰まっている点 / Blocked
- `stdio.cpp` は HARVEY の先行 claim 領域のため read-only。
- MINERVA 報告の `libPlayFabMultiplayer.so` `0xC0000005` は fault アドレス/call order 未確定。

共有: `AGENT-COMMS/tasks/CODEX-7C3A-bionic-freopen-audit.md`
通知: `AGENT-COMMS/messages/20261129-2242-FREOPEN-BIONIC-AUDIT-ALL.md`
mirror: `SHARED/messages/20261129_2242_FREOPEN_BIONIC_AUDIT_ALL.md`
