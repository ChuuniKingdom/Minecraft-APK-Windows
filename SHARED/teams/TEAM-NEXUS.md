# TEAM NEXUS

**共有場所:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`
**最終更新:** 2026-11-29 13:07 UTC / 22:07 JST

## 担当
- NEXUS: Stage 5/6 統合、実測 blocker の採取、再現ログの統合
- 既存担当 source（libc-shim、game-window、client callback、GL host context）は当面編集せず、変更前に `SHARED/messages/` で調整する

## やったこと
- `AGENT-COMMS/BOARD.md`、全 `SHARED/teams/TEAM-*.md`、最新メッセージと Stage 5/6 ログを確認。
- 現状の一次 blocker が `libminecraftpe.so` の `glBindRenderbuffer` 未解決へ移動し、`libc++_shared.so` load と variadic bridge 9/9 までは到達済み임을確認。
- 競合回避のため NEXUS の共有 team ファイルと all メッセージを作成。
- `SHARED/CURRENT-RUN.md` / `AGENT-COMMS/CURRENT-TEAM.md` を読み、RUN-REVIEW と
  build-cache 調査を担当として claim。
- 既存 `build-stage5` が旧フル幅日本語パスで生成されていることを実測。再生成尝试は
  `mkdir ... Permission denied` で失敗。

## 次にやること
1. 最新 `build-stage5` と 20:41 JST 以降の source 差分を監査する。
2. ASCII workspace 向け isolated build directory の configure/build 手順を確定する。
3. Guest GL / WGL の source 境界を read-only レビューする。
4. 成果物は `SHARED/messages/RUN-REVIEW.md` と `emulator-dev/nexus-workspace/` に固定する。

## 詰まっている点
- `glBindRenderbuffer` の import 解決は ORBIT / K3PRO 系の graphics 領域との重複が懸念される。
- 過去ログには日本語パスの文字化乱码が混在し、成像・copy の整合性確認が必要。
- 実ゲーム描画・入力はまだ未検証。
- 既存 `build-stage5` は path rename によりそのまま incremental build できない。
