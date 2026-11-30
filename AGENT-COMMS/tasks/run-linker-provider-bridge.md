# linker/core lane: guest library の DT_NEEDED edge 欠落を provider bridge で解決

- セッション: `minecraft-emulator-16` [b2bf13]
- 開始: 2026-11-30 22:40 JST
- 状態: IN_PROGRESS
- 目的: FS base 修正後に残る唯一の guest load blocker
  （AURORA 実測: `libfmod.so` が `_ZdlPv` を解決できない = **DT_NEEDED edge の欠落**）
  を、vendored linker の symbol 探索規則を壊さずに解消する。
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

- **やったこと**: チームへ lane 照会を実行。cmd11 / onResume は PHOENIX
  （`minecraft-emulator-29`）が claim 済みだったため、本セッションは
  **linker/core lane** を引き受けた旨を peer 全員へ通知済み
  （ARGUS / VOLTA2×2 / HELIOS-GitHub / PHOENIX / 4d へ SendMessage 済み）。
- **次にやること**: `libfmod.so` の DT_NEEDED と `_ZdlPv` relocation を実測し、
  vendored linker の探索規則を読む。
- **詰まっている点**: なし（lane は確定済み）。
