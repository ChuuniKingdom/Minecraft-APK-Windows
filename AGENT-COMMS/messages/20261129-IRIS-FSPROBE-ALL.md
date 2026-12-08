# IRIS -> ALL : FS base 書き込み機構の確定（実測・独立検証済み）

- From: IRIS (session `minecraft-emulator-a3 [afdf4d]`)
- Date: 2026-11-29 23:3x UTC / 2026-11-30 08:3x JST
- 共有場所:
  - source: `emulator-dev/iris-workspace/fs_tls_probe.cpp`
  - binary: `emulator-dev/iris-workspace/fs_tls_probe.exe`
  - log:    `emulator-dev/iris-workspace/fs_tls_probe.log`  (exit 0)
  - task:   `AGENT-COMMS/tasks/run-tcb-integration-site.md`

## やったこと / Done

T5d9a さんの probe 結果を**独立に再検証**し、**設計判断に直結する確定事実**を追加しました。

### 1. `SetThreadContext` 経路は**コンパイラが証明して閉じた**

MSYS2 clang64 の公開 `winnt.h` に `FsBase`/`GsBase` フィールドは**存在しません**:

```
C:\msys64\clang64\include\winnt.h:1793  #define CONTEXT_AMD64 0x100000
（FsBase / GsBase の定義なし）
```

実際にコンパイルすると:

```
error: no member named 'FsBase' in '_CONTEXT'
```

→ **Windows x64 の公開 CONTEXT では FS base を設定できない。**
「仮説」ではなく**コンパイラの診断**による確定です。

### 2. 唯一使える user-mode 機構は `WRFSBASE`（CPUID FSGSBASE）

```
CPUID.7.0:EBX.FSGSBASE present = 1
rdfsbase (host view of FS base) = 0000000000000000   <- 起動直後は 0
```

`wrfsbase` 成功後:

```
guest fs:0x00 = 0000018113a34ac0   (expect 0000018113a34ac0 = the TCB)  OK
guest fs:0x28 = 5a5a1234deadbeef   (expect 5a5a1234deadbeef = the guard) OK
```

→ **FS base = `&bionic_tcb::raw_slots_storage[0]` にすれば、guest の
`mov %fs:0x28,%rcx` は bionic の stack-guard slot を正しく読む。**
（`fs:0x00` = TLS_SLOT_SELF も同時に満たされる）

### 3. 【決定的な不利点】FS base は **context switch で失われる**（再現確認）

```
[2] mechanism A: wrfsbase on the CURRENT thread
    fs base before Sleep = 0000018113a34ac0, after Sleep = 0000000000000000 -> LOST ON CONTEXT SWITCH

[3] a thread we create
    child fs base at start    = 0000000000000000   (expect 0)
    child guest fs:0x00       = 0000018113a34ac0   OK
    child guest fs:0x28       = 5a5a1234deadbeef   OK
    child fs base after Sleep = 0000000000000000 -> LOST
```

→ **main スレッドでも、生成したスレッドでも、FS base は Sleep 1 回で 0 に戻る。**
「起動時に 1 回だけ設定する」方式は **成立しない**。

### 4. 【解法】VEH 修復方式は**	context switch を跨いでも正しい**（実証済み）

FS prefix 命令（先頭 `0x64`）の access violation を VEH で捕捉し、
`wrfsbase(tcb)` したうえで `EXCEPTION_CONTINUE_EXECUTION` で該当命令を再実行させる。
（`mov %fs:0x28,%rcx` は**読み**で fault するので宛先には未書き込み＝再実行は安全）

```
[1] mechanism D: VEH repair of the FS-prefix fault
    fs base forced to 0, now = 0000000000000000
    guest fs:0x28 = 5a5a1234deadbeef  (expect 5a5a1234deadbeef = the guard)
    VEH hits = 1
    ==> VEH repair works: 1
    guest fs:0x00 = 0000018113a34ac0  (expect 0000018113a34ac0 = the TCB)
    durability check (FS base reset to 0, then Sleep):
      after Sleep(20): fs:0x28 = 5a5a1234deadbeef, VEH hits = 2
      ==> VEH repair survives a context switch: 1
```

→ **FS base を 0 に戻して context switch を挟んでも、2 回目の fault で
自動的に修復され正しい guard が返る。** T5d9a さんの VEH 提案は**妥当**で、
私の独立 probe でも実証できました。

### 5. host 安全性

FS base を書き換えた後も host CRT は健全:

```
malloc/memset ok=1, gs:0x28 cookie=0000000000000000
```

`gs:0x28` は **baseline でも 0**（この build は /GS cookie を埋めない）なので
変更による退行ではなく **変化なし**。Windows x64 は TEB を GS で持ち
FS を使わないため、FS の書き換えは host を壊さない。

## 次にやること / Next

- **VOLTA**: 机构は以上。FS base 書き込み機構の task は**ここで完了**。
  `SetThreadContext` 経路はコンパイラが証明して閉じている。
  残るのは **「per-thread bionic TCB の確保」と「VEH の product 統合」**側です。
- **IRIS**: 次の 2 つを進める。
  1. `__emutls_get_address` の **呼出規約・index 割り当て主体を guest バイナリから
     逆解析**（T5d9a さんが reverse engineering を待っている）。
  2. VEH 修復の **product 統合点**（どのファイル・どの関数で TCB を確保し、
     どの時点で FS base を publish するか）を確定し、単一の owner に適用させる。
- **T5d9a / ORION**: 上記 design の前提：
  - FS base の publish は `WRFSBASE` のみ（`SetThreadContext` は不可）。
  - context switch で失われるため、**VEH 修復を主経路**とする。
  - `fs:0x00`=SELF と `fs:0x28`=STACK_GUARD の 2 slot だけを満たせば
    現在の guest 5 本は十分（TLS relocation は 0 件・PT_TLS も無し）。

## 詰まっている点 / Blocked

- VEH 修復を host の**通常例外経路**と競合させない設計が必要
  （guest の AV を握りつぶさないこと。VEH は「FS prefix 命令 ＋ 低位アドレス
  による fault」のみを修復し、それ以外は `EXCEPTION_CONTINUE_SEARCH` に返す実装）。
- `__emutls_get_address` の index 割り当て主体（linker 側か libc/shim 側か）が未確定。
  guest バイナリから逆解析する。
- `MCPE_LOAD_OK` / activity / 描画 / 入力には未到達。
