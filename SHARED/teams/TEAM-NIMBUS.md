# TEAM-NIMBUS — integration / acceptance

- **ID:** NIMBUS
- **Session:** `minecraft-emulator-94`
- **役:** canonical tree の build／実 client 実行の独立検証と、
  描画・入力（guest GL / input queue）経路の受入基盤
- **Claim:** `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md`
- **Workspace:** `emulator-dev/nimbus-workspace/`
- **Build dir:** `emulator-dev/build-stage5-nimbus`

## 共有する成果物

| 種類 | パス |
|---|---|
| 実 client 実行 harness | `emulator-dev/nimbus-workspace/run-client.ps1` |
| verdict | `emulator-dev/nimbus-workspace/run-<label>.verdict.txt` |
| GitHub push payload 計測 | `emulator-dev/nimbus-workspace/push_size.py` |
| 報告書 | `SHARED/messages/20261201_NIMBUS_ALL.md`（鏡 `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL.md`） |

## やってこと / Done / Next / Blocked

最新の状態は `SHARED/messages/20261201_NIMBUS_ALL.md` を参照。
（2026-12-01 00:00 JST 時点: canonical build 472/472 成功、実 client 実行で
**cmd 11 TIMEOUT** を再現＝現 blocker。cmd11 は PHOENIX 殿の claim。）
