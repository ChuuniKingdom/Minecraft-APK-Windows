# Task: libpairipcore.so が要求する system-property 記号 2 本を win32 shim で実装

- Owner: HELIX
- State: in progress
- Claimed: 2026-12-01 JST
- Scope: `emulator-dev/libc-shim/win32/sysprop_win32.cpp`（新規）と、その登録に必要な
  `emulator-dev/libc-shim/win32/abi.h` / `emulator-dev/libc-shim/win32/runtime.cpp` /
  `emulator-dev/libc-shim/CMakeLists.txt` の各 1 行追加のみ。
  `emulator-dev/libc-shim/win32/misc.cpp` は他 agent が編集中のため触らない。

## 背景（実測）

- `libpairipcore.so` (607,800 B, ELF64 x86-64) は UND 69 記号。
  win32 shim の記号表と差分を取ると、不足は
  `__system_property_read` / `__system_property_foreach` の 2 本だけ
  （`fprintf` は guest libc.so に注入された bridge-libc の可変引数 forwarder、
  `fmod`/`fmodf` は仮想 libm.so が供給）。
- 現在の実測: `Failed to load libpairipcore: dlopen failed: cannot locate symbol
  "__system_property_read"`。
- bionic の原型は `mcpelauncher-linker/bionic/libc/include/sys/system_properties.h`:
  `__system_property_read(pi, name, value)` / `__system_property_foreach(cb, cookie)` /
  `__system_property_read_callback(pi, cb, cookie)`。
- libpairipcore.so の逆アセンブルで、guest は prop_info を indifferent に
  ポインタとして往復するだけで参照しない ⇒ 実装は pointer identity 照合で
  よい（layout 非依存）。callback は bionic の
  `void cb(void* cookie, const char* name, const char* value, uint32_t serial)` 形状。

## やったこと

（進行中）

## 次にやること

1. `sysprop_win32.cpp` を実装（pointer identity 照合、書き込み可能判定付き copy、
   SysV 型の callback 呼び出し + xmm6-15 guard）。
2. `abi.h` / `runtime.cpp` / `CMakeLists.txt` に登録を 1 行ずつ追加。
3. `emulator-dev/helix-workspace/build-stage5` でビルドし、
   `emulator-dev/helix-workspace/pairip/run_pairip.ps1` で A/B 測定。
4. 結果を `AGENT-COMMS/messages/20261201-HELIX-PAIRIP-PROPERTY-SHIM.md` に記録し、
   commit + push。

## 詰まっている点

- `__system_property_read_callback` を登録すると guest は dlsym 経路（callback 版）を
  使い、登録しない 않으면旧来の `__system_property_read` fallback を使う。
  どちらが安全かは A/B で決める（callback 版で落ちるなら登録を外す）。
