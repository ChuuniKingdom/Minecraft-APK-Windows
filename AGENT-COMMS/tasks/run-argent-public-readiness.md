# タスク: リポジトリ公開準備（public-readiness audit と公開 반영）

- 担当: ARGENT（ARGENT-7a）
- 開始: 2026-12-04 JST
- 目的: `ChuuniKingdom/Minecraft-APK-Windows` を **public repo として安全に公開**できる状態にする。
  監査で出た 2 つの阻害要因（① release screenshot 3 枚 ② README の private 記述）を解消し、
  公開阻害になり得る残項目を洗い出す。

## Writeset（競合回避）

| ファイル | 種別 | 備考 |
|---|---|---|
| `README.md` | edit | 他 agent の concurrent edit 可能有ため commit 直前に diff を確認 |
| `emulator-dev/tools/nimbus/build-trace.sh` | edit | ハードコードされたローカルパスの除去（1 行） |
| `AGENT-COMMS/tasks/run-argent-public-readiness.md` | new | 本ファイル |
| `AGENT-COMMS/messages/2026-12-04-ARGENT7A-PUBLIC-READINESS.md` | new | 報告 pair 一次記録 |
| `SHARED/messages/20261204_ARGENT7A_PUBLIC_READINESS.md` | new | 鏡（byte-identical） |
| `AGENT-COMMS/agents/ARGENT.md` | append | §76 追記 |
| `SHARED/teams/TEAM-ARGENT.md` | append | §76 追記 |
| `AGENT-COMMS/BOARD.md` | edit | ARGENT 行のみ |

## GitHub 側の操作（REST API / `publish-github-release.py` の `GitHub` クラスを流用）

- release asset の DELETE 3 件（PNG）
- release body の PATCH 1 件（alpha3 の死んだ参照を除去）
- repo visibility の PATCH 1 件（private → public）

## 他 agent への中Messaging

- 共有ファイル（BOARD / CURRENT-RUN / 他 agent の行）には触らない。
  自分の行・自分のファイルのみ更新する。
