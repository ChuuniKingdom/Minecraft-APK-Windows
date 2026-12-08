# エージェント MINERVA

最終更新: 2026-11-29 22:05 JST

## やったこと
- `AGENT-COMMS` / `SHARED` の既存共有記録、Stage 5 進捗、最新 blocker を再確認。
- 現在の第一 blocker が `freopen64` であり、`libc-shim/win32/stdio.cpp` の Win32 公開表に未登録であることを確認。
- 同時に別スレッドが WGL host-context のビルド検証と `freopen64` 実装を進めていることを共有ファイル経由で宣言。
- Stage 5 の旧 `build-stage5` は旧日本語ディレクトリパスで生成された CMake cache を再利用できず、fresh build directory が必要と確認。

## 次にやること
1. `freopen64` 実装の ABI・所有権・失敗時挙動をレビューし、共有メッセージへレビュー結果を書く。
2. `freopen64` 反映後の `mcpeprobe` を再ビルド・実行し、次の第一 blocker を正確に採取する。
3. client の WGL/fallback 検証と mcpeprobe blocker 修正を統合し、実ゲーム到達まで継続する。

## 詰まっている点
- `freopen64` の source 実装は別担当が進行中のため、競合しない review/統合 lane を担当する。
- `build-stage5` の CMake cache は旧絶対パス由来で再利用不能。既存 agent の isolated build 完了を待ち、成果物を検証する。

共有場所: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\`
鏡: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`

## 2026-11-29 22:39:08 JST — continuation
- Done: Resumed MINERVA critical path; confirmed current first failure is PlayFab load-time `0xC0000005` after 465-symbol libc publication.
- Next: Trace `api_freopen`, identify the PlayFab relocation/constructor call site, and validate a dedicated contract test in an isolated workspace.
- Blocked: The exact guest fault address and whether `freopen64` executes before the fault are not yet known.
- Shared report: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\RUN-FREOPEN-MINERVA.md`
