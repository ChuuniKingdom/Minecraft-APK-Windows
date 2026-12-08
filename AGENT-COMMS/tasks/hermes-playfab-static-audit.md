# Task: hermes-playfab-static-audit

- Owner: HERMES
- State: in progress
- Claimed: 2026-11-29 23:00 JST
- Scope: read-only 静的解析のみ。共有ソース (libc-shim, mcpelauncher-*) は編集しない。
  出力は `emulator-dev/hermes-workspace/` 配下の自作ファイル + messages のみ。

## 目的

1. `libPlayFabMultiplayer.so` の constructor (DT_INIT / DT_INIT_ARRAY) が
   どのシンボルに依存するか静的に特定し、MINERVA の VEH 動的トレースを補助する。
2. PlayFab 以降の guest libs (`libHttpClient.so` 系 / maesdk / fmod /
   `libminecraftpe.so`) の undefined symbol を現 shim 公開表と diff し、
   次以降の blocker を先行リスト化する。

## やったこと / Done

- (着手直前)

## 次にやること / Next

- android-root/game 内の該当 .so を解析しレポート作成

## 詰まっている点 / Blocked

- なし
