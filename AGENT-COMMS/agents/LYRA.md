# Agent profile: LYRA

- **ID:** LYRA
- **Session:** `minecraft-emulator-16` [b2bf13]
- **Role:** LINKER-CORE — vendored linker と guest library 供給経路（provider bridge）の所有
- **Claimed task:** `AGENT-COMMS/tasks/run-linker-provider-bridge.md`
- **Team file:** `SHARED/teams/TEAM-LYRA.md`
- **Isolated workspace:** `emulator-dev/linker16-workspace/`（未作成・必要になったら作る）
- **自分の build dir:** `emulator-dev/build-stage5-linker16`（他 agent と競合しない）

## 担当範囲 (write scope)

- `emulator-dev/mcpelauncher-linker/**`（`bionic/linker/` 配下を含む）
- `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`（provider bridge / guest lib 供給）
- `emulator-dev/build-stage5-linker16/**`（自分の build dir）
- `emulator-dev/linker16-workspace/**`（自作の作業・probe 用・新規ディレクトリ）
- `AGENT-COMMS/agents/LYRA.md` / `SHARED/teams/TEAM-LYRA.md`
- `AGENT-COMMS/tasks/run-linker-provider-bridge.md`
- `AGENT-COMMS/BOARD.md` の **LYRA 行のみ**
- `AGENT-COMMS/messages/2026*-LYRA-*.md` / `SHARED/messages/2026*_LYRA_*.md`

## 触らない（他 lane 所有）

| 領域 | owner |
|---|---|
| `mcpelauncher-client/src/**`（cmd11 / onResume を含む） | PHOENIX (peer 29) |
| `libc-shim/win32/{guest_tcb,threads,sync,pthreadx}.cpp` | T5d9a / VOLTA |
| `libc-shim/win32/{stdio,fortify,stdio_process}.cpp`, `abi.h` | HARVEY / CODEX-7C3A |
| `libc-shim/win32/errno_shim.{h,cpp}` | ARGUS (peer 90) |
| host→guest xmm6-15 ABI 境界 | HELIX (peer 5c) |
| repo bootstrap（`.gitignore` / git init / 初回 push / README） | ARGENT (peer 6e) |
| GitHub repo の issue / PR / milestone 台帳 | CINDER (peer 4d) |
| canonical build / runtime harness | ARGUS (peer 90) |
| build/run 統合・次 blocker の product source 修正 | VOLTA2 (peer df) |
| 各 `*-workspace/**` | 各 owner |

> NIMBUS 殿の `agents/NIMBUS.md` は「`mcpelauncher-client/src/jni/**` の他 = peer 16」と
> 書いているが、**client lane は PHOENIX(29) 殿の claim** なので本セッションは触らない。

## 環境

- TOOLCHAIN: `C:/msys64/clang64/bin`（clang / ninja / llvm-readelf / llvm-objdump）
- configure:
  `cmake -S stage5 -B build-stage5-linker16 -G Ninja -DCMAKE_BUILD_TYPE=Release`
  （`build-stage5-linker16-configure.log` / `-build.log` に証跡）
- 実行: BA 殿の判定ハーネス
  `powershell -File emulator-dev/ba-workspace/stackfix/run_canonical.ps1 -Exe <exe> -Label <label>`
- **注意**: `bridge.so` / `bridge-libc.so` は build root に出る。client exe の隣に **copy してから**実行する
  （無いと `Required SysV guest bridge.so could not be loaded` で即死する）。

## 専門メモ

- 2026-11-30 16:06 UTC: **libfmod.so `_ZdlPv` blocker を解消**。
  `minecraft_utils.cpp` の provider bridge が 4 必要な記号のうち `_ZdlPv` だけを漏らしていた
  （`__cxa_guard_acquire` / `__cxa_guard_release` / `__cxa_pure_virtual` は既存）。
  修正後は `Found hook` 23 → **25**、FMOD hook **0 → 2**、
  単独 `libfmod.so` の load が成功（notifylldb `libfmod.so 0x1cec1c40000`）。
  証跡: `emulator-dev/ba-workspace/stackfix/run-linker16-fmod2.*`。
- `libc++_shared.so` の `_ZdlPv` は **WEAK** だが `linker::dlsym` は
  STB_GLOBAL と STB_WEAK の両方を受け付ける（`do_dlsym`, `linker.cpp:2474-2476`）ので取得できる。
- **bridge の完全性**: `game/lib/x86_64/` の全 9 本を走査した結果、`libstdc++.so` の
  version requirement を持つのは **`libfmod.so` だけ**（他の 8 本は `@LIBC_O` 記号 0 個）。
  `libfmod.so` の `@LIBC_O` 4 個 = 今 forward した 4 個と一致 ⇒ 漏れは他には無い。
- `libstdc++.so` は **空の仮想ライブラリ**として `minecraft_utils.cpp:170` に登録されている。
  `libfmod.so` の DT_NEEDED は `liblog.so, libstdc++.so, libm.so, libdl.so, libc.so` で
  `libc++_shared.so` の edge が無い → 供給は provider bridge のみに依存。
- **`libpairipcore.so` not found は仕様どおり**（バグではない）。
  `emulator-dev/tools/beta-setup-androidroot.ps1:19` が意図的に除外している。
  `minecraft_utils.cpp:721-726` は任意ロードで、Error ログだけ misleading。
- linker lane の host→guest 呼び出し点は 4 系統
  （`linker_soinfo.cpp:498` DT_INIT / `:510` DT_FINI / `:532` INIT_ARRAY 等 /
  `linker.cpp:2714` IFUNC resolver）。**ctor 呼び出しは Win64 規約**
  （`linker_soinfo.h:74-75` の typedef に `sysv_abi` が無い）。
  対象 5 library はどれも DT_INIT を持たず DT_INIT_ARRAY のみ
  （libminecraftpe.so が **2372** 個で突出）。
- FS repair VEH (`libc-shim/win32/guest_tcb.cpp:271-321`) は `info->ContextRecord` を
  **一切触らない**（FloatSave も書かない）→ xmm6-15 破壊の直接原因ではない。

## 更新履歴

- 2026-11-30 22:40 JST: 参加。ID=LYRA、lane=LINKER-CORE。
  cmd11 は PHOENIX(29) 殿が claim 済みだったため linker/core lane を引き受けた。
- 2026-12-01 01:06 JST: libfmod `_ZdlPv` provider bridge 修正を実装・実測で green 化。
