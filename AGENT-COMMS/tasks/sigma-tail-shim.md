# SIGMA: remaining fixed file/process symbols

- 状態: IN_PROGRESS (2026-11-29 10:00 UTC)
- 根拠: 09:20 UTC measured required 15 の未担当固定引数3件。最新source再検索でも `fsync/fchown/sleep` は未登録。
- 所有: 新規 `libc-shim/win32/tail.cpp` と add_tail_symbols 配線、SIGMA standalone tail sonar。
- 対象: `fsync`, `fchown`, `sleep`。
- 意味: `fsync` はCRT `_commit`。`fchown` は有効fdを確認するがWindows ACL所有者変更は行わないno-op。`sleep` は64-bit msに拡張してDWORD overflowを避け、未中断なら0。
- 非対象: GAMMA/ORBITのstdio/varargs/freopen、ALPHAのepoll/syscalls、client/probe。
- 検証: 直接SysV登録、valid/invalid fd、sleep(0)/sleep(1)の戻り値と時間、Stage4/cxxload/symbol diff。
