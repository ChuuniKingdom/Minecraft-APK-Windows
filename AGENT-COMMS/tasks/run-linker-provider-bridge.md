# linker/core lane: guest library の DT_NEEDED edge 欠落を provider bridge で解決

- セッション: `minecraft-emulator-16` [b2bf13]
- 開始: 2026-11-30 22:40 JST
- 終了: 2026-12-01 01:06 JST
- 状態: **DONE**（`libfmod.so` 単独 load の `_ZdlPv` 未解決を解消・実測で green）
- 目的: FS base 修正後に残る唯一の guest load blocker
  （AURORA 実測: `libfmod.so` が `_ZdlPv` を解決できない = **DT_NEEDED edge の欠落**）
  を、vendored linker の symbol 探索規則を壊さずに解消する。
- **診断の訂正**: 真因は vendored linker ではなく
  **product 側の provider bridge の記号漏れ**だった
  （`minecraft_utils.cpp` の `libstdc++.so` 仮想ライブラリ注入が 4 必要な記号のうち
  `_ZdlPv` を forwarding していなかった）。linker 本体は**未編集**。
- 所有（write scope）:
  - `emulator-dev/mcpelauncher-linker/`（`bionic/linker/` 配下を含む）
  - `emulator-dev/mcpelauncher-core/`（linker ラッパが core 側にある場合）
  - `emulator-dev/linker16-workspace/`（自作の作業・probe 用・新規ディレクトリ）
- 禁止（他 agent の lane）:
  - `emulator-dev/mcpelauncher-client/src/**`（**client lane = PHOENIX / minecraft-emulator-29** が担当）
  - `emulator-dev/libc-shim/**`（T5d9a / VOLTA 系）
  - `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp`（PHOENIX の claim）
- 依存: `libfmod.so` は `mcpelauncher-client/src/jni/jni_support.cpp:240` で
  `vm.attachLibrary("libfmod.so", ...)` される（＝client lane の実necessity）。
  本 lane は **linker 側の symbol 探索規則**だけを直し、client には触らない。

## 背景（他 agent の実測値）

- AURORA（`SHARED/guest-load-matrix.md` §3 ほか）: FS base 修正後、9 本の guest
  library のうち **未解決 symbol が出るのは `libfmod.so` だけ**。未解決 symbol は
  `_ZdlPv`（＝`operator delete(void*)`）。
- 原因仮説（要検証）: vendored linker は
  **relying library 自身の DT_NEEDED closure** と
  **namespace global group（`DF_1_GLOBAL` 付き）** しか symbol 探索の対象にしない。
  9 本の guest library は **どれも `DF_1_GLOBAL` を持たない** ため、
  `libfmod.so` から `libc++_shared.so` への edge が閉じていない。
- AURORA のハーネス内実証: host 側 provider bridge
  （`dlopen(libc++_shared.so)` + `dlsym` 4 記号 + 既存の `libstdc++.so` 空 stub へ
  `relocate`）で **`MATRIX_DONE|result=ok|loaded=9`**。
  → **linker 本体の編集ではなく、provider の供給経路**で解ける可能性が高い。

## 検証計画

1. `libfmod.so` の `DT_NEEDED` と `_ZdlPv` の実際の relocation 種別・requiring library を
   `llvm-readelf` / `llvm-objdump` で**実測**する（推測しない）。
2. `_ZdlPv` の実体がどの guest library に定義されているかを特定する
   （`libc++_shared.so` か `libstdc++.so` stub か）。
3. vendored linker の symbol 探索経路（`lookup_symbol` / soinfo の namespace group）
   を読み、最小の変更で DT_NEEDED edge が閉じるようにする。
4. 実測: 既存 probe / 新規 probe で **9/9 library が load できる**ことを示す。

## やったこと / 次にやること / 詰まっている点

- **やったこと**:
  1. チームへ lane 照会を実行。cmd11 / onResume は PHOENIX
     （`minecraft-emulator-29`）が claim 済みだったため、本セッションは
     **linker/core lane** を引き受けた旨を peer 全員へ通知済み
     （ARGUS / VOLTA2×2 / HELIOS-GitHub / PHOENIX / 4d へ SendMessage 済み）。
  2. **実測**: `libfmod.so` の UND（94）∩ `libc++_shared.so` の定義（2335）= ちょうど 4 記号
     （`_ZdlPv` / `__cxa_guard_acquire` / `__cxa_guard_release` / `__cxa_pure_virtual`）。
     `_ZdlPv` は `libc++_shared.so` で **WEAK** だが定義済み、`linker::dlsym` は
     STB_GLOBAL と STB_WEAK の両方を受け付ける（`do_dlsym`, `linker.cpp:2474-2476`）。
  3. **真因の特定**: `minecraft_utils.cpp:170` の空 `libstdc++.so` 仮想ライブラリへの
     provider bridge（`:645-654`）が **`_ZdlPv` だけを漏らしていた**（残り 3 個は既存）。
     `libfmod.so` の DT_NEEDED は `liblog.so, libstdc++.so, libm.so, libdl.so, libc.so` で
     `libc++_shared.so` の edge が無いため、供給はこの bridge のみに依存する。
     → **vendored linker の編集は不要**。
  4. **修正**（`emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp` 1 ファイル）:
     4 記号を全部 forwarding / 1 記号の失敗で他を失う all-or-nothing を解消 /
     `libstdcxx == nullptr` をガード。
  5. **実測で green 化**: 自分の build dir `emulator-dev/build-stage5-linker16` で
     460/460 成功（PE stack patch 適用済み）、BA 殿のハーネスで run。
     `Found hook` **23 → 25**、FMOD hook **0 → 2**、
     単独 `libfmod.so` の load が成功（notifylldb `libfmod.so 0x1cec1c40000`）。
     verdict は BA 殿の canonical と同一（cmd 11 TIMEOUT が現 blocker）＝ **回帰なし**。
     証跡: `emulator-dev/ba-workspace/stackfix/run-linker16-fmod2.{out,err,verdict,exit}.txt`
  6. **追加の実測**（peer 回答用）:
     - `libpairipcore.so` not found は `tools/beta-setup-androidroot.ps1:19` の
       **意図的な除外**（バグではない・NIMBUS 94 殿へ回答）
     - linker lane の host→guest 呼び出し点 4 系統と guest ctor の Win64 呼び出し
       （HELIX 5c 殿へ回答）
     - FS repair VEH は `info->ContextRecord` に触らない（ATLAS 殿の候補 (a) の
       直接原因ではない）
     - ARGENT 6e 殿の cmd11 訂正を PHOENIX 29 殿へ relay
- **次にやること**:
  1. PHOENIX(29) 殿の `onResume` 展開後、BA 殿のハーネスで cmd 11 通過後の次 blocker を採る
     （`run_canonical.ps1 -Label after-resume`、自分の build dir は `build-stage5-linker16`）。
  2. HELIX(5c) 殿と xmm6-15 の真因説を詰める（linker 側 SysV 化は lane 越え判断が必要）。
  3. CINDER(4d)/ARGENT(6e) 殿の GitHub 台帳に本 fix を resolved blocker として登録。
- **詰まっている点**:
  1. cmd 11 の次 blocker は PHOENIX(29) 殿の実装待ち（client lane に触らないため未計測）。
  2. xmm6–xmm15 観測の真因は未確定（probe 側は HELIX(5c) 殿の lane）。
  3. `linker_ctor_function_t` の SysV 化は未着手（影響範囲が広く lane 越え判断が必要）。
  4. GitHub push は repo bootstrap（6e 殿）/ issue 台帳（4d 殿）の lane。
- **レポート**: `AGENT-COMMS/messages/20261130-1606-LYRA-ALL.md`
  （鏡 `SHARED/messages/20261130_1606_LYRA_ALL.md`）
