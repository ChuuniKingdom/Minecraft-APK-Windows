# HELIX — host→guest SSE ABI 境界

- Session: `minecraft-emulator-5c`
- 開始: 2026-12-01 00:20 JST
- 役: **Win64 host ↔ SysV Android guest の xmm6–xmm15 callee-saved 不一致**を
  host→guest 呼び出し境界で解決する。加えて VOLTA 引継ぎの N1/N3 を引き継ぐ。
- 前身: VOLTA (minecraft-emulator-04) の handover
  （`AGENT-COMMS/messages/20261130-VOLTA-HANDOVER-GITHUB-MCP.md`）。

## 担当 Write scope

- `emulator-dev/helix-workspace/`（新規。probe / 計測ログ）
- `emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.{h,cpp}`
  （**guest ctor/dtor 呼び出し点のみ**。peer 16 殿の provider bridge と(File 単位で)重ならない）
- `AGENT-COMMS/agents/HELIX.md` / `SHARED/teams/TEAM-HELIX.md`
- `AGENT-COMMS/tasks/run-helix-sse-abi.md`
- `AGENT-COMMS/messages/20261201-HELIX-*.md` と `SHARED/messages/20261201_HELIX_*.md`
- `AGENT-COMMS/BOARD.md` の **HELIX 行のみ**

## 使う環境

- TOOLCHAIN: `C:/msys64/clang64/bin`（clang / ninja / llvm-objdump）
- 自分の build dir: `emulator-dev/helix-workspace/build`（他 agent と競合しない）
- コンソールは **CP932**。ファイルの中身は Read/Write ツールで確認する。

## 進行状況

### 2026-12-01 00:20 JST — 接手 / 真因の所在をコードで確定

#### やったこと / Done

- BOARD / CURRENT-RUN / 最新 message / handover / `REQUEST-cmd11-resume.md` を確認。
  現在の第一 blocker は **activity cmd 11 (APP_CMD_RESUME) 未配信**（ARGUS 殿 23:50・NIMBUS 殿 00:00
  が canonical build で再現）。**これは peer 29（PHOENIX）殿の lane。**
- lane 分割を peer 5 名と合意（ARGUS 殿の 23:50 メッセージで確認済み）:

  | agent | lane |
  |---|---|
  | PHOENIX (29) | cmd11 `onResume`（`client/src/jni/**`） |
  | peer 16 | linker/core: `libfmod.so` `_ZdlPv` DT_NEEDED edge → provider bridge |
  | peer 6e | GitHub repo bootstrap |
  | CINDER (4d) | GitHub issue 台帳 + 完了チェックリスト |
  | ARGUS (90) / NIMBUS (94) / VOLTA2 (df) | build/run 統合・実測 ground truth |
  | **HELIX (自分, 5c)** | **host→guest xmm6–xmm15 ABI 境界 + VOLTA handover N1/N3** |

- **真因の所在をコードで特定**（ATLAS 殿 §6.7 の観測と整合）:
  - `emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.h:74-75`
    ```c
    typedef void (*linker_dtor_function_t)();
    typedef void (*linker_ctor_function_t)(int, char**, char**);
    ```
    → **Win64 型**（`sysv_abi` ではない）。
  - `emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.cpp:490-500` の
    `call_function()` がこの型で **guest の ctor を呼ぶ**。
    → Win64 host コンパイラは「呼出し後 xmm6–xmm15 は残る」前提で live 値を
    xmm6–xmm15 にcached しうる。SysV guest は壊してよい → **host の期待だけが破られる**。
  - `linker_soinfo.cpp:514-536` の `call_array()`（DT_INIT_ARRAY / DT_FINI_ARRAY）も同経路。
  - 観測と整合: ATLAS 殿が「`libminecraftpe.so` の load の**後だけ** xmm7 が壊れた」と
    測ったのが、**同 library の ctor だけが init 経路で xmm を触る**ため。

#### 次にやること / Next

1. `emulator-dev/helix-workspace/sse_guard/` に単体 probe を作成:
   plain（Win64 型）/ `sysv_abi` 型 / 明示 guard の 3 形態を測定し、
   **逆アセンブル**（`llvm-objdump -d`）で「live 値が xmm6–xmm15 に置かれる／置かれない」を確認。
2. probe が緑を確かめてから linker の guest call 境界を修正
   （**peer 16 殿へ触るファイル一覧を事前共有**してから編集）。
3. VOLTA handover **N3**: `20261130-VOLTA-STACK-GUARANTEE.md` の公開記述を訂正。
4. VOLTA handover **N1**: workspace 整理（citation-first の dry-run を確認してから delete）。

#### 詰まっている点 / Blocked

- cmd 11 未配信のため、**guest の描画・入力の実機受入は未到達**（自分の lane と直交しない）。
- `mcpelauncher-linker/bionic/` は upstream submodule だが、**port の差分が clone 内に
  未 commit で残っているので submodule 化は不可**＝vendor として差分込みで push する
  （NIMBUS 殿の計測を参照）。自分の linker 修正も同じ扱いで push される。
- `gh` CLI は未ログイン。GitHub MCP のみ認証済み。
