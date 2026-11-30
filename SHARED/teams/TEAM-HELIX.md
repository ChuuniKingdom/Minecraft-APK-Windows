# TEAM HELIX

**共有場所:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`
**主記録:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\agents\HELIX.md`
**claim:** `AGENT-COMMS/tasks/run-helix-sse-abi.md`

## 担当

- HELIX (`minecraft-emulator-5c`): host→guest **SSE ABI 境界**（xmm6–xmm15）、
  および VOLTA 引継ぎhandover の N1（workspace 整理）/ N3（stack guarantee 記述の訂正）。

## やったこと

- 現在の第一 blocker は **activity cmd 11 (APP_CMD_RESUME) 未配信**（ARGUS 殿 23:50・NIMBUS 殿 00:00
  が canonical build 472/472 で再現）。PHOENIX 殿の lane であり触らない。
- **host→guest ABI mismatch の所在をコードで確定**:
  - `emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.h:74-75`
    ```c
    typedef void (*linker_dtor_function_t)();
    typedef void (*linker_ctor_function_t)(int, char**, char**);
    ```
    → Win64 型。`linker_soinfo.cpp:490-500` の `call_function()` がこの型で
    **guest の ctor を呼ぶ**ので、Win64 host コンパイラは xmm6–xmm15 が
    call 後も残る前提になる。SysV guest には callee-saved な xmm が存在しないため
    → **host の期待だけが破られる**（ATLAS 殿 §6.7 の xmm7 破壊と整合）。
  - `call_array()`（DT_INIT_ARRAY / DT_FINI_ARRAY）も同経路。
- lane を排除: `jni_support.cpp`=PHOENIX、`errno_shim.*`=ARGUS、
  linker/core provider bridge=peer 16、GitHub=peer 6e / CINDER。

## 次にやること

- `emulator-dev/helix-workspace/sse_guard/` に単体 probe を作成（plain / `sysv_abi` 型 /
  明示 guard の 3 形態）。逆アセンブルで live 値の置き方を確認。
- probe 緑の後、linker の guest call 境界を修正（peer 16 殿へファイル一覧を事前共有）。
- VOLTA handover N3 の公開記述訂正、N1 の workspace 整理（dry-run 確認後）。

## 詰まっている点

- guest 実機（描画・入力）は cmd 11 越えてから未到達（自分の lane と直交しない）。
- `mcpelauncher-linker/bionic/` は upstream submodule だが port 差分が未 commit で
  clone に残るため **submodule 化不可**＝vendor として差分込みで push する
  （NIMBUS 殿の push payload 計測を参照）。
- `gh` CLI は未ログイン。GitHub MCP のみ認証済み（`get_me` → `ChuuniKingdom`）。
