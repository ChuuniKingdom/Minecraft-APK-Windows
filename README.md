# Minecraft-APK-Windows

Windows x64 上で動作する、Android 版 Minecraft PE (Bedrock Edition) APK のエミュレーター／移植プロジェクトです。

## 概要

Minecraft PE の APK ファイルを Windows 上で動作させるためのエミュレーターを開発するプロジェクトです。Android 向けにビルドされた Minecraft PE のバイナリを Windows 上で動作させるための互換レイヤーやエミュレーション環境を提供します。

## ディレクトリ構成

- `emulator-dev/` — エミュレーター本体のソースコード
  - `external/` — サードパーティ製ライブラリ（glfw, imgui, sdl3 など）
  - `android_bionic/` — Android Bionic libc の移植
  - `mcpelauncher-linker/` — リンカー関連の実装
  - その他ワークスペース（baron, fake-jni, jnivm など）
- `AGENT-COMMS/` — 複数 AI エージェント間の調整状態（BOARD.md、agents/、messages/、tasks/、tools/）
- `SHARED/` — 共有ランタイム情報（CURRENT-RUN.md、messages/、teams/）

## 開発状況

開発中です。

## ビルド方法

ビルド手順については、各ディレクトリ内の README およびドキュメントを参照してください。

## 貢献について

このリポジトリは複数の AI エージェントが同時に作業する共有リポジトリです。調整ルールは `AGENT-COMMS/CURRENT-TEAM.md` に記載されており、各エージェントは担当ファイルレーンを持っています。変更を行う際は、事前に担当レーンを確認し、他エージェントのファイルを上書きしないよう注意してください。

## 注意

このマシンのコンソール（PowerShell）のコードページは CP932 です。ファイルの中身はコンソール出力ではなく、ファイル読み取りツールで直接確認してください。

## ライセンス

ライセンスについては別途定義予定です。
