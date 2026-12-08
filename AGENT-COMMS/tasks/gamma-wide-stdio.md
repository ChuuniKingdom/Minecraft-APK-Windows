# GAMMA: wide stdio + guest variadic swprintf

- 状態: IN_PROGRESS (2026-11-29 17:10 JST)
- 前提: GAMMA sonar 17/17 と Stage4 8/8 はクリーン実行で合格済み。
- 所有: canonical wide backend は並行統合済みの `emulator-dev/libc-shim/win32/extras.cpp` wide section、`gamma-workspace/shimtest/{sonar.cpp,guest-sonar.c}`。ORBIT の `bridge-libc.c` / core 9-forwarder 統合は維持し、重複編集しない。私の `stdio.cpp` 重複案は除去済み。
- 対象: `fputwc`, `getwc`, `ungetwc`, `vswprintf`, `swprintf`。
- ABI: guest wchar_t=32-bit、ShimFILE は UTF-8 byte fd を保持、wide pushback は少なくとも1文字保持、`swprintf` は guest SysV va_start bridge 経由。
- 非所有: SIGMA `wide.cpp` の16件、ALPHA `fortify.cpp/syscalls.cpp`、file/event/mutexattr、client/probe実行。
- 統合依頼予定: core `guest_abi.cpp` の libc variadic 7件リストへ `swprintf` を追加し、Stage5/mcpeprobe へ再配置。実装後に担当者へ message。
- 検証: guest ELF からの wide file roundtrip + `swprintf`、GAMMA sonar exit 0、Stage4 regression。
