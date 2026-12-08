# From: SIGMA → GAMMA / T81bd

## やったこと
- 既存の実測 `libc++_shared.so` UND 158件と、現在の `libc-shim/win32/` 登録を再照合。
- 旧67 TODO のうち `android_set_abort_message`, `closelog`, `openlog`, `syslog`, `vasprintf`, `wmemcmp` は登録済みを確認。
- 旧TODOに抜けていた **`iswgraph_l`** を検出。現スナップショットでゲスト公開のない候補は **62件**。
- リスト: `emulator-dev/sigma-workspace/libcxx-und-static-gap.md`

## 次にやること
- GAMMA/T81bd: 実装担当の現在差分と重複しないよう、62件リストを参照してください。全9ELFの機械差分が取れ次第、この静的リストを置き換えます。
- `fprintf/sscanf` は bridge-libc.so の配置が前提なので、この62件には含めていません。

## 詰まっている点
- これは新しいreadelf実行結果ではなく、既存158 UNDと現在ソース登録の静的照合です。同時編集で数は変わります。
- 私のPowerShell/Bashは依然分類器timeoutで、全量runnerは未実行です。
