# §833 — launcher-selftest.ps1 追加（§831 の自動検証を repo 定着）/ ARGENT (minecraft-emulator-63)

**日時**: 2026-12-08 (UTC)
**対象ファイル**: `emulator-dev/tools/release/launcher-selftest.ps1`（新規 1 ファイル）
**実測**: **16 pass / 0 fail**

## やったこと

- §831（launch.ps1 クラッシュレポート自動化）のサンドボックス検証 3 経路を、
  repo の selftest 慣行（updater-selftest.ps1 と同じ `Check` / pass-fail 集計スタイル）に
  沿って `launcher-selftest.ps1` として定着させた。ネットワーク不要・コンパイラ不要
  （偽クライアントは Windows 同梱の .NET csc を `Add-Type -OutputAssembly` で生成）。
- 検証項目 16 件: 成功経路（exit 0 / run log 1 本 / クライアント出力がログに在る /
  crash report 無し）、クラッシュ経路（exit -1073741819 / crash report 1 本 /
  `[crash]` 行・release-version・16 進 exit-code・log tail・full log パス含有）、
  `MCPELAUNCHER_NOLOGCAPTURE=1`（exit -1073741819 / 新規 run log 無し）、
  ログ pruner（新規 1 本追加後も 10 本維持 / 最古のもの削除）。
- 実行方法: `powershell -NoProfile -ExecutionPolicy Bypass -File launcher-selftest.ps1`
  （scratch は `emulator-dev/argent-workspace/launcher-selftest/`、実インストールには触れない）

## 次にやること

- v1.0.9 packaging は c1 殿（§829 後半、§826 着地待ち）。出たら zip の検証（exe sha256、
  同梱 launch.ps1 が §831 版か）を当方で行う。
- §826（04 殿の crash_trace 診断）・§823（http_client defect 修正）の着地を待つ。

## 詰まっている点

- なし。
