# FS base probe (ARGENT, 2026-12-01)

Windows x64 の FS base が **いつ 0 に戻るか**をstandaloneで測るプローブ。
`emulator-dev/libc-shim/win32/guest_tcb.cpp` は FS base で guest の TLS を配っている
ので、**block/wake ごとに FS base が 0 に戻る**と、guest の TLS 参照が毎回 AV になる。

## ビルド / 実行

```
C:/msys64/clang64/bin/c++.exe -O2 -static -o fsbase_probe.exe fsbase_probe.cpp
C:/msys64/clang64/bin/c++.exe -O2 -static -o fsbase_probe2.exe fsbase_probe2.cpp
```

- `fsbase_probe.cpp`（probe 1: T1–T5）: 書き込みが効くか / context switch で落ちるか /
  VEH の **repair** と **命令 emulate** のどちらが効くか。
- `fsbase_probe2.cpp`（probe 2: E1–E8）: どの操作で落ちるか / opt-in が無いか。

## 実測結果（Windows 11 x64）

```
T1 wrfsbase(0x...) -> rdfsbase = 0x...   STUCK
T2 after Sleep(60)      -> rdfsbase = 0x0  LOST
T3 end:   value=0x... faults=1  REPAIR WORKED
T4 end:   value=0x... faults=1  EMULATION WORKED
T5 fs_base after the emulated access = 0x0

E1 after write (no switch)          STUCK
E2 after SwitchToThread             STUCK
E3 after Sleep(0)                   STUCK
E4 after Sleep(60)                  LOST     <- 実 block/wake だけが base を落とす
E5 after CreateEvent                STUCK
E6 after handled exception          STUCK
E7 SetThreadInformation(class=19..30) に有効な opt-in は無し
E8 after Sleep(60) [opt-in]         LOST
```

## 結論

1. **`wrfsbase` による修復そのものは正しい**（T3: 1 fault で値が正しく読めた）。
2. **FS base が 0 に戻る条件は「thread が block して woken up した」ときだけ**。
   context switch / `Sleep(0)` / 非同期 syscall / 例外処理では保持される。
3. **Windows に FS base を保持させる API は無い**（`SetThreadInformation` 19–30 に opt-in なし、
   SDK が公開している具は `PF_RDWRFSGSBASE_AVAILABLE 22` だけ）。
4. したがって port 側の対処は **「block した wait の出口で FS base を書き直す」**だけ。
   対象は `emulator-dev/libc-shim/win32/` の blocking wait 一覧
   （詳細は `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md` の §4d-5）。

## 注意

- probe は **port の外側**で跑的孤独な検証であり、**port のコードには一切触っていない**。
- `rdfsbase` / `wrfsbase` を使うため **FSGSBASE 対応 CPU が前提**（port 側も `fsgsbase_supported()` で確認している）。
