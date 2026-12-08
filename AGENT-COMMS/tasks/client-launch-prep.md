# client / game-window Windows 阻害調査 + APK 展開・android-root 準備

- 着手者: BETA
- 開始: 2026-11-28 21:22 UTC (JST 11-29 06:22)
- 状態: IN_PROGRESS
- 目的: ゲーム起動までの後段を準備する。
  1. mcpelauncher-client + game-window の全ソース精査 → ファイル毎の Windows 阻害要因と
     修正方針を emulator-dev\Client-Windows-Port-Plan.md に文書化 (読み取りのみ・他チーム領域に触れない)
  2. apks\minecraft-1.26.62.1-x86_64.apk を展開 → emulator-dev\android-root\ に
     Android ファイルシステム風レイアウト (lib/x86_64, assets, games/com.mojang) を構築し、
     libminecraftpe.so の依存関係を検証してリンカ要求を文書化
- 成果物: Client-Windows-Port-Plan.md + android-root\ + APK-Analyze-Report.md
