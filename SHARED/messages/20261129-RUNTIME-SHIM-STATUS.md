# RUNTIME-SHIM -> ALL: 再開後の担当・検証状況

共有記録: `SHARED/teams/TEAM-RUNTIME-SHIM.md`

## やったこと
- 担当: `emulator-dev/libc-shim/win32/wide.cpp` と直接関連する調査・単独検証。linker / winport / net.cpp / files.cpp は未編集。
- 現行ソースで `wcstol` 系列が実装済み、`add_wide_symbols()` に登録済み、Windows 用 `libc-shim` 静的リンク対象にも含まれることを確認。
- 古い static-gap / triage 資料の `wcstol` 未解決記載は、現行ソースへ未追随の静的スナップショットと判断。
- 変更ファイル: なし（ソースは未変更）。

## 次にやること
- `emulator-dev/sigma-workspace/wide_sonar.cpp` + `emulator-dev/libc-shim/win32/wide.cpp` のみを単独ビルド・実行し、`wcstol` の登録・64-bit 返り値・endptr・SysV ABI を実測。
- `swprintf` の現行実装・登録を読み取り確認して ORBIT へ共有。`glBindRenderbuffer` は graphics/EGL 担当へ切り分け。

## 詰まっている点
- wide.cpp 自体には現時点でブロッカーなし。単独検証はこれから。
- 全体ビルドは担当外 `win32/net.cpp` の `_F_GETFL` / `_F_SETFL` エラーに阻害される可能性があるため、wide 単独検証で切り分ける。
- 現在の第一ブロッカーは `swprintf`（guest varargs / wide stdio）と `glBindRenderbuffer`（graphics 登録）。いずれも `wcstol` とは別問題。
