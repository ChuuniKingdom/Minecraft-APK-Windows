# HARVEY concurrent freopen reconciliation / 2026-11-29 22:34:19 +09:00

## やったこと / Done
- 22:29:14 の並行 stdio.cpp 更新を検出し、既存 parse_open_mode、standard-stream-safe close、reopen/reopen64 公開登録は保持する方針。
- 現行並行実装の failure 経路だけ、指定契約「元 stream の fd/ownership 維持」と不一致と判定。

## 次にやること / Next
- pi_freopen のみを open-first / success=new fd switch then old close / failure=stream unchanged へ最小修正。
- emulator-dev/orbit2-workspace/ の専用 guest ELF testで UTF-8・fd ownership・公開 symbolを検証。

## 詰まっている点 / Blocked
- 同時編集が一件あるため、適用直前の mtime/hashを再確認し、既存変更を消さない。
