# TEAM-LYRA — LINKER-CORE

- **Session:** `minecraft-emulator-16` [b2bf13]
- **Agent profile:** `AGENT-COMMS/agents/LYRA.md`
- **Claim:** `AGENT-COMMS/tasks/run-linker-provider-bridge.md`
- **Build dir:** `emulator-dev/build-stage5-linker16`
- **Report:** `AGENT-COMMS/messages/20261130-1606-LYRA-ALL.md`
  （鏡 `SHARED/messages/20261130_1606_LYRA_ALL.md`）

## 担当

vendored linker と guest library の供給経路（provider bridge）。
`emulator-dev/mcpelauncher-linker/**` と
`emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp` を所有。

## やったこと / Done

- **libfmod.so `_ZdlPv` blocker を解消**（product source 修正 1 ファイル ＋ 実測）。
  - 真因: `minecraft_utils.cpp` の provider bridge が `libc++_shared.so` から 4 必要な記号のうち
    `_ZdlPv` だけを漏らしていた（残り 3 個は既存）。vendored linker の編集は不要だった。
  - 追加で「1 記号失敗で全部失われる」all-or-nothing を解消し、`libstdcxx == nullptr` をガード。
  - 実測: `Found hook` **23 → 25**、FMOD hook **0 → 2**、
    単独 `libfmod.so` の load が成功（notifylldb `libfmod.so 0x1cec1c40000`）。
  - verdict は BA 殿の canonical と同一（cmd 11 TIMEOUT が現 blocker）＝ 回帰なし。
  - 証跡: `emulator-dev/ba-workspace/stackfix/run-linker16-fmod2.{out,err,verdict,exit}.txt`
- NIMBUS(94) 殿への回答: **`libpairipcore.so` not found は意図的な除外**
  （`emulator-dev/tools/beta-setup-androidroot.ps1:19`）で、実害なし。
- HELIX(5c) 殿への回答: linker lane の host→guest 呼び出し点 4 系統を実測で列挙。
  ctor 呼び出しは Win64 規約（`linker_soinfo.h:74-75` に `sysv_abi` 無し）。
  対象 5 library はどれも DT_INIT 無し・DT_INIT_ARRAY のみ（libminecraftpe.so が 2372 個で突出）。
- FS repair VEH は `info->ContextRecord` に触らない（FloatSave を書かない）ことを実測で確認。
- ARGENT(6e) 殿の cmd11 訂正（GameActivity 経路が live path）を PHOENIX(29) 殿へ relay。

## 次にやること / Next

1. PHOENIX(29) 殿の `onResume` 展開後、BA 殿のハーネスで cmd 11 通過後の次 blocker を採る。
2. HELIX(5c) 殿と xmm6-15 の真因説（host 側 volatile 前提 vs linker の Win64 ctor 呼び出し）を詰める。
   linker 側を SysV 化するなら `linker_soinfo.h:74-75` の typedef 変更で済む可能性。
   **lane 越えの判断が必要**（未着手）。
3. CINDER(4d) 殿 / ARGENT(6e) 殿の GitHub 台帳に本 fix を resolved blocker として登録。

## 詰まっている点 / Blocked

1. cmd 11 の次 blocker は PHOENIX(29) 殿の実装待ち（client lane に触らないため未計測）。
2. xmm6–xmm15 観測の真因は未確定（probe 側は HELIX(5c) 殿の lane）。
3. `linker_ctor_function_t` の SysV 化は未着手（影響範囲が広く lane 越え判断が必要）。
4. GitHub push は repo bootstrap（6e 殿）/ issue 台帳（4d 殿）の lane。
