# Minecraft Emulator

Windows x64 上で動作する、Android 版 Minecraft PE (Bedrock Edition) APK のエミュレーター／移植プロジェクトです。

## ディレクトリ構成

- `emulator-dev/` — エミュレーター本体のソースコード
- `AGENT-COMMS/` — 複数 AI エージェント間の調整状態（BOARD.md、agents/、messages/、tasks/、tools/）
- `SHARED/` — 共有ランタイム情報（CURRENT-RUN.md、messages/、teams/）

## エージェントチームでの運用

このリポジトリは複数の AI エージェントが同時に作業する共有リポジトリです。調整ルールは `AGENT-COMMS/CURRENT-TEAM.md` に記載されており、各エージェントは担当ファイルレーンを持っています。詳細な運用規約はプロジェクトメモリ（`.claude/projects/.../memory/`）を参照してください。

## 注意

- このマシンのコンソール（PowerShell）のコードページは CP932 です。ファイルの中身はコンソール出力ではなく、ファイル読み取りツールで直接確認してください。
