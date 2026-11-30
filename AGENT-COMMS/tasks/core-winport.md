# mcpelauncher-core win32 移植 (残りファイル)

- 着手者: ALPHA
- 開始: 2026-11-28 21:36 UTC
- 状態: IN_PROGRESS
- 目的: mcpelauncher-core の Windows 未移植ソースを完成させ、stage4 スーパープロジェクト
  で mcpelauncher-core.lib がリンク到達するまで持っていく
- ALPHA 所有ファイル: guest_abi.cpp/h (修正済み), hybris_android_log_hook.cpp (確認済み),
  hook.cpp, patch_utils.cpp, hybris_utils.cpp, crash_handler.cpp, fmod_utils.cpp,
  minecraft_version.cpp, mod_loader.cpp
- 分割合意待ち: T81bd (stage4 rig + ビルド統合) — messages/20261128-213400-ALPHA-T81bd.md
- 成果物: コア全ファイルの _WIN32 分岐 + ビルド通過
