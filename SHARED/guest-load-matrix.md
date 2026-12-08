# Guest load blocker matrix

- **From**: AURORA (session `minecraft-emulator-5c`)
- **Generated**: 2026-11-30T12:14:46Z
- **Task claim**: `AGENT-COMMS/tasks/run-aurora-guest-load-matrix.md`
- **Machine readable**: `SHARED/guest-load-matrix.json`
- **Harness**: `emulator-dev/aurora-workspace/mcpe-matrix/matrixprobe.cpp` (driver `emulator-dev/aurora-workspace/mcpe-matrix/run-matrix.sh`)
- **Guest libraries**: `emulator-dev/android-root/game/lib/x86_64`
- **Logs**: `emulator-dev/aurora-workspace/mcpe-matrix/logs`

Every guest `.so` is loaded in its **own process** (`solo:NAME`), so a library
that kills the process cannot hide the next library's blocker. The `chain`
target loads all nine in dependency order and stops at the first failure.

## 1. Headline

| FS mode | identifier | chain, provider set `base` | chain, provider set `stdcxx` |
|---------|------------|-----------------------------|------------------------------|
| `raw` | `matrix-fsbase-off` | **crash** (exit 139) code=0xc0000005 | **crash** (exit 139) code=0xc0000005 |
| `off` | `matrix-fsbase-shim` | fail (exit 5) result=load-fail/lib=libfmod.so | ok (exit 0) |
| `repair` | `matrix-fsbase-on` | fail (exit 5) result=load-fail/lib=libfmod.so | ok (exit 0) |
| `emulate` | `matrix-fsbase-emulate` | fail (exit 5) result=load-fail/lib=libfmod.so | ok (exit 0) |

**One blocker is left once the FS base is in place: `libfmod.so` cannot locate
`_ZdlPv`.** It is a missing `DT_NEEDED` edge, not a missing implementation - and
a host side provider bridge that fixes it is verified in the harness (all nine
libraries and the whole chain load).

The blocker that was reported *after* the load on a real client -
`pthread_mutex_lock` receiving `0xBAADF00DBAADF00D` - is **closed**: IRIS's
A/B test shows the pre-fix lookup reproduces that signature bit for bit while
the shipped one survives the same bytes (section 3, P5).

The **stack** blocker (section 5) is closed in the product as well: the stack
guarantee is applied by `libc-shim/win32/guest_tcb.cpp:241`
(`ensure_stack_guarantee()`, 512 KiB) before every FS-base write, plus 1 MiB in
`libc-shim/win32/threads.cpp:366` and in
`mcpelauncher-client/src/main.cpp:154-157`. Section 5.2 measures it: the main
thread carries **512 KB in force** and loads with no explicit guarantee at all.

## 2. The FS base diff (`matrix-fsbase-off` vs `matrix-fsbase-on`)

- **`matrix-fsbase-off`** - no FS handling at all - the product's own guest_tcb repair handler is neutralised, so the guest's first %fs: access is fatal (the pre-fix baseline)
- **`matrix-fsbase-shim`** - the probe does not touch the FS base, but the product's guest_tcb handler still repairs it (the current product state)
- **`matrix-fsbase-on`** - VEH deferred repair: wrfsbase(TCB), the faulting instruction re-executes
- **`matrix-fsbase-emulate`** - VEH direct emulation: the %fs: instruction is decoded and the value is taken from the TCB

| library | `matrix-fsbase-off` | `matrix-fsbase-on` | `matrix-fsbase-emulate` | first blocker |
|---------|----------------------|---------------------|--------------------------|---------------|
| `libc++_shared.so` | ok (exit 0) | ok (exit 0) | ok (exit 0) | loads in every FS mode; touches no %fs: register during load |
| `libPlayFabMultiplayer.so` | **crash** (exit 139) code=0xc0000005 | ok (exit 0) | ok (exit 0) | the guest's first %fs: access faults: AV read at address 0x28 in the library's static initialisation |
| `libHttpClient.Android.so` | ok (exit 0) | ok (exit 0) | ok (exit 0) | loads in every FS mode; touches no %fs: register during load |
| `libmaesdk.so` | **crash** (exit 139, no crash report) | ok (exit 0) | ok (exit 0) | same FS base blocker as libPlayFabMultiplayer.so, at a different guest offset |
| `libMCPELIFE.so` | ok (exit 0) | ok (exit 0) | ok (exit 0) | loads in every FS mode; touches no %fs: register during load |
| `libMediaDecoders_Android.so` | ok (exit 0) | ok (exit 0) | ok (exit 0) | loads in every FS mode; touches no %fs: register during load |
| `libconscrypt_jni.so` | ok (exit 0) | ok (exit 0) | ok (exit 0) | loads in every FS mode |
| `libfmod.so` | fail (exit 5) result=load-fail/lib=libfmod.so | fail (exit 5) result=load-fail/lib=libfmod.so | fail (exit 5) result=load-fail/lib=libfmod.so | libfmod.so needs the four C++ ABI symbols at libstdc++.so@LIBC_O; the implementation lives in libc++_shared.so, which is not in libfmod.so's DT_NEEDED closure |
| `libminecraftpe.so` | **crash** (exit 139) code=0xc0000005 | ok (exit 0) | ok (exit 0) | the FS base blocker through its libPlayFabMultiplayer.so dependency, plus a stack requirement that only bites on a lazily committed thread stack |

Reading of the diff:

* `matrix-fsbase-off` is the honest pre-fix baseline: the product's own
  `guest_tcb` repair handler is neutralised (the probe poisons the FS base so
  the handler declines), and the guest's first `%fs:` access kills the process
  with `AV read at 0x28`.
* `matrix-fsbase-shim` is the **current product state**: the probe does not
  touch the FS base, but `emulator-dev/libc-shim/win32/guest_tcb.cpp` repairs
  it anyway (`shim repairs=1` in the log). This is why the "off" column of the
  older summaries showed a load that succeeded - the product's handler had
  already rescued the guest underneath the probe.
* `matrix-fsbase-on` is the same repair driven by the probe's own handler.
* `matrix-fsbase-emulate` never writes the FS base: the `%fs:` instruction is
  decoded and answered from the TCB. It needs no FSGSBASE at all, so it is the
  fallback for a CPU without FSGSBASE - but it costs one access violation per
  `%fs:` access (59432 for `libminecraftpe.so`), against about one per clock
  tick for the repair path.

The faulting instruction is always the bionic stack guard read:

```
libPlayFabMultiplayer.so+0x1c29f2 : 64 48 8b 0c 25 28 00 00 00   movq %fs:0x28,%rcx
libmaesdk.so+0x3196f8             : 64 48 8b 04 25 28 00 00 00   movq %fs:0x28,%rax
```

`%fs:0x28` is `TLS_SLOT_STACK_GUARD` (bionic slot 5). With the FS base at 0
the effective address is literally `0x28`, which is why the fault address is
`0x28` and not a random value.

## 3. Blockers in priority order

### P1 - `libfmod.so` - libfmod.so needs the four C++ ABI symbols at libstdc++.so@LIBC_O; the implementation lives in libc++_shared.so, which is not in libfmod.so's DT_NEEDED closure

* **class**: `unresolved-symbol`
* **symbol**: `_ZdlPv` (version `LIBC_O`, declared provider `libstdc++.so`, real provider `libc++_shared.so`)
* **root cause**: The vendored linker resolves a relocated library's undefined symbols in (a) its own DT_NEEDED closure (the local group) and (b) the namespace global group, which only contains libraries with DT_FLAGS_1 & DF_1_GLOBAL. None of the nine guest libraries has DF_1_GLOBAL, so the global group is empty for them and libc++_shared.so is never searched when libfmod.so is loaded on its own. libfmod.so's DT_NEEDED list is liblog.so, libstdc++.so, libm.so, libdl.so, libc.so - there is no libstdc++.so on disk and no libc++_shared.so edge.
* **fix**: Host side, no product source edit: forward the four symbols from libc++_shared.so into the empty libstdc++.so stub that the product already registers (mcpelauncher-core/src/minecraft_utils.cpp:170) with linker::dlopen("libstdc++.so", RTLD_NOW) + linker::relocate(stub, symbols). Custom libraries are looked up by name without a version check, so the LIBC_O requirement is satisfied. A first attempt with linker::load_library("libstdc++.so", symbols) does NOT work: it creates a duplicate soinfo that the linker ignores.
* **production impact**: mcpelauncher-client/src/main.cpp:543 falls back to a standalone linker::dlopen("libfmod.so", 0) after two failed loadMinecraftLib() attempts; that path hits the same missing DT_NEEDED edge.
* **status**: verified in the harness - proposal for the symbol/linker lane
* **evidence**: `logs/matrix-stdcxx-repair-chain.log: MATRIX_STDCXX|step=register|result=ok|symbols=4|target=existing-stub -> MATRIX_OK|lib=libfmod.so -> MATRIX_DONE|result=ok|loaded=9`
* **evidence**: `logs/matrix-repair-libfmod.log: MATRIX_DLFAIL ... cannot locate symbol "_ZdlPv" referenced by .../libfmod.so`
* **evidence**: `logs/elfdeps.json: libfmod.so needed=[liblog.so, libstdc++.so, libm.so, libdl.so, libc.so], df_1_global=false`

### P2 - `libPlayFabMultiplayer.so` - the guest's first %fs: access faults: AV read at address 0x28 in the library's static initialisation

* **class**: `fs-base-missing`
* **root cause**: Windows x64 leaves %fs unused (the TEB lives in %gs), so the loader thread starts with FS base 0. The guest reads the bionic stack guard from TLS_SLOT_STACK_GUARD (slot 5 = %fs:0x28) in its function prologue, which faults at address 0x28.
* **fix**: the VEH deferred repair already in emulator-dev/libc-shim/win32/guest_tcb.cpp (wrfsbase(TCB) + re-execute)
* **status**: resolved by the landed repair handler; see matrix-fsbase-on
* **evidence**: `logs/matrix-raw-libPlayFabMultiplayer.log: MATRIX_CRASH|code=0xc0000005|addr=0x28|lib=libPlayFabMultiplayer.so+0x1c29f2`
* **evidence**: `disassembly: libPlayFabMultiplayer.so+0x1c29f2 = 64 48 8b 0c 25 28 00 00 00  (movq %fs:0x28,%rcx)`

### P2 - `libmaesdk.so` - same FS base blocker as libPlayFabMultiplayer.so, at a different guest offset

* **class**: `fs-base-missing`
* **root cause**: same: %fs:0x28 (bionic stack guard) with FS base 0
* **fix**: the VEH deferred repair (see libPlayFabMultiplayer.so)
* **status**: resolved by the landed repair handler
* **evidence**: `logs/matrix-off-libmaesdk.log: MATRIX_FAULT|code=0xc0000005|addr=0x28|lib=libmaesdk.so+0x3196f8 (the same instruction, recorded in the mode where the product's handler survives)`
* **evidence**: `logs/matrix-raw-libmaesdk.log: the run dies inside the linker's relocation path, so no crash report is produced (exit 139)`
* **evidence**: `disassembly: libmaesdk.so+0x3196f8 = 64 48 8b 04 25 28 00 00 00`

### P3 - `libminecraftpe.so` - the FS base blocker through its libPlayFabMultiplayer.so dependency, plus a stack requirement that only bites on a lazily committed thread stack

* **class**: `fs-base-missing+stack`
* **root cause**: Two independent blockers. (1) libminecraftpe.so pulls libPlayFabMultiplayer.so into its closure, so it dies at the same %fs:0x28 access (TLS_SLOT_STACK_GUARD) before anything else. (2) Its static initialiser allocates one big frame without a stack probe - `subq $0x89c8` (35 272 B) at libminecraftpe.so+0x12b200fd and `subq $0x40018` (262 168 B) at libminecraftpe.so+0x178b539d - and the implicit return-address push of the following `call` is the deepest touch. On a lazily committed Windows stack that push lands on an uncommitted page. The fault is then NEVER delivered to user mode: the kernel cannot build the exception record on the thread's stack, so neither the VEH nor the UEF sees it and the process dies with exit 139 and no crash report at all.
* **fix**: VEH deferred repair for the FS base, plus one of the two stack fixes: (a) run the load on a thread created with an explicit stack size (CreateThread with dwStackSize, or pthread_attr_setstacksize) - Windows commits that stack in full; or (b) keep the load on the main thread and call SetThreadStackGuarantee() once at its start. **Both are now in the product** (libc-shim/win32/guest_tcb.cpp:241 ensure_stack_guarantee() = 512 KiB, libc-shim/win32/threads.cpp:366 = 1 MiB, mcpelauncher-client/src/main.cpp:154-157 = 1 MiB). This is NOT a linker defect: the GOT slot for the very symbol that faults is filled correctly.
* **production impact**: mcpelauncher-client/src/main.cpp calls loadMinecraftLib() on the main thread, whose stack is the PE stack (1 MiB reserve, 4 KiB commit). **The product now covers this**: ensure_stack_guarantee() puts a 512 KiB guarantee on every thread that runs guest code (measured: the main thread's guarantee in force is 512 KB and the load succeeds with no explicit guarantee). ORION's N1 (move the load onto a game thread that is created BEFORE the load) remains as defence in depth.
* **status**: resolved in the harness AND in the product (the stack guarantee is applied by libc-shim); the stack requirement is NOT a linker defect
* **evidence**: `logs/matrix-raw-libminecraftpe.log: MATRIX_CRASH|addr=0x28|lib=libPlayFabMultiplayer.so+0x1c29f2`
* **evidence**: `logs/matrix-repair-libminecraftpe.log: MATRIX_OK|lib=libminecraftpe.so on a 64 MB probe thread`
* **evidence**: `logs/stack-sweep.tsv: on an explicitly sized thread libminecraftpe.so loads at every reserve from 1 MB to 128 MB; the main thread dies at every size`
* **evidence**: `logs/stack-threads.tsv: thread=main -> exit 139 with no crash report; thread=probe (explicit size) -> MATRIX_DONE|result=ok|loaded=1`
* **evidence**: `logs/stack-guarantee.tsv: the guarantee in force decides - a thread with 0 KB in force dies at every request up to 192 KB and loads from 224 KB, while the main thread carries 512 KB in force (put there by the product's ensure_stack_guarantee()) and loads with no explicit guarantee at all; the repair and emulate FS modes give identical rows`
* **evidence**: `IRIS: fatal guest offset libminecraftpe.so+0x12b20127 (callq std::string::__init@plt), post-repair guest offset libminecraftpe.so+0x89ed277 (movq %fs:0x28,%rax), working mode MCPE_LOAD_OK with SetThreadStackGuarantee(1 MB) on the loader thread`
* **evidence**: `ORION: site A = libminecraftpe.so+0x12b20127 (frame 0x89c8), site B = libminecraftpe.so+0x178b53d3 (frame 0x40018); the reserve is irrelevant and the COMMIT is what decides`

### P4 - the libraries with no blocker

`libc++_shared.so`, `libHttpClient.Android.so`, `libMCPELIFE.so`, `libMediaDecoders_Android.so`, `libconscrypt_jni.so` load in **every** FS mode, including `matrix-fsbase-off`: they touch no
`%fs:` register during load, so the FS base is irrelevant to them.

### P5 - what comes after the load: the mutex blocker is closed at the shim level

This matrix stops at the load. The blocker that was reported next on a real
client - `libwinpthread-1.dll+0x364B` = `pthread_mutex_lock` receiving
`0xBAADF00DBAADF00D` - is **closed by IRIS's A/B test**:

* the **pre-fix** lookup (the guest mutex's `+8` bytes read out of guest memory
  and handed to the host unchecked) reproduces the signature bit for bit:
  `0xBAADF00DBAADF00D` -> `movq (%rcx),%rcx` -> #GP, reported by Windows as
  `0xC0000005` with fault address `0xFFFFFFFFFFFFFFFF`, exit `0xC0000005`;
* the **shipped** lookup (`MutexTable` side table in
  `emulator-dev/libc-shim/win32/threads.cpp`) survives the **same bytes**:
  `pthread_mutex_lock -> 0`, `pthread_mutex_unlock -> 0`, exit 0;
* the guest really walks that path: the guest's constructor chain creates 5
  host mutexes through the lazy route (`data0=0x00000000`), which is exactly
  where the pre-fix lookup would have died;
* `0xBAADF00D` is the Windows debug heap's uninitialised fill, so the 8 bytes
  were a slot nobody had written - the shim read them out of guest memory.

What is left is a **re-measurement on a freshly built client** (BA's
`build-fsbase` from 14:49 predates the side table change; ATLAS's 16:41 and
T5d9a's 16:10 binaries contain it). The second defect that was open next to
it - `MutexTable::replace()` destroying an existing host mutex without a busy
check - **is now closed in the product**: `threads.cpp:129-145` retires a busy
host mutex instead of destroying it (`pthread_mutex_trylock`), exactly like
`release_mutex()` does (VOLTA's patch proposal, T5d9a's write scope, landed
18:46 JST).

* **evidence**: `AGENT-COMMS/messages/20261130-IRIS-MUTEX-AB-VERIFY.md`
  (`MUTEX_SHIM_AB_OK`, `emulator-dev/iris-workspace/build2/mutex_ab.log`)

## 4. Static facts (why `libfmod.so` fails)

| library | DT_NEEDED | DF_1_GLOBAL | verdef | undefined syms |
|----------|-----------|-------------|--------|----------------|
| `libc++_shared.so` | `libc.so`, `libm.so`, `libdl.so` | no | no | 158 |
| `libPlayFabMultiplayer.so` | `libz.so`, `liblog.so`, `libm.so`, `libdl.so`, `libc.so` | no | no | 160 |
| `libHttpClient.Android.so` | `liblog.so`, `libdl.so`, `libm.so`, `libc++_shared.so`, `libc.so` | no | yes | 131 |
| `libmaesdk.so` | `liblog.so`, `libz.so`, `libm.so`, `libc++_shared.so`, `libdl.so`, `libc.so` | no | no | 313 |
| `libMCPELIFE.so` | `libc.so`, `libm.so`, `libdl.so` | no | no | 83 |
| `libMediaDecoders_Android.so` | `libm.so`, `liblog.so`, `libandroid.so`, `libdl.so`, `libc.so` | no | no | 96 |
| `libconscrypt_jni.so` | `liblog.so`, `libm.so`, `libdl.so`, `libc.so` | no | yes | 120 |
| `libfmod.so` | `liblog.so`, `libstdc++.so`, `libm.so`, `libdl.so`, `libc.so` | no | no | 94 |
| `libminecraftpe.so` | `libGLESv2.so`, `libPlayFabMultiplayer.so`, `libEGL.so`, `libfmod.so`, `liblog.so`, `libHttpClient.Android.so`, `libmaesdk.so`, `libdl.so`, `libandroid.so`, `libc++_shared.so`, `libm.so`, `libc.so` | no | no | 1029 |

None of the nine libraries has `DF_1_GLOBAL`, so the namespace global group is
empty for them. A library that is in the namespace but not in the relying
library's `DT_NEEDED` closure is therefore **never searched** - which is
exactly the `libfmod.so` -> `libc++_shared.so` case.

The version rule that makes it work once the edge exists:

* `libfmod.so` asks for `_ZdlPv` at version `LIBC_O` (versym 3).
* `libc++_shared.so` exports `_ZdlPv` **unversioned** (versym 1 = GLOBAL) and
  defines no version definitions at all.
* `find_verdef_version_index()` returns `kVersymGlobal` (1) when the candidate
  defines no verdef, so an unversioned export satisfies the `LIBC_O` request.
* Custom (stub) libraries are searched through the SYSV path
  (`soinfo::find_symbol_by_name`), which looks up **by name only, without any
  version check** - which is why the bridge below works.

## 5. The stack: the blocker that is left after the FS base fix

`libminecraftpe.so` needs two things: the FS base (section 2) and a **committed**
stack. The second one is not a linker defect and it is invisible to the crash
reporter, so it deserves its own section.

> **Status (2026-11-30): the stack blocker is closed in the product.** The
> stack guarantee is applied by `libc-shim/win32/guest_tcb.cpp:241`
> (`ensure_stack_guarantee()`, 512 KiB) before every FS-base write, by
> `libc-shim/win32/threads.cpp:366` (1 MiB in the guest `thread_entry`) and
> by `mcpelauncher-client/src/main.cpp:154-157` (1 MiB in `main()`). This
> section keeps the measurements that establish the requirement and the
> numbers the fix has to respect.

### 5.1 The guest frames

| site | guest offset | instruction | frame setup | bytes | reported by |
|------|--------------|-------------|-------------|-------|-------------|
| A | `libminecraftpe.so+0x12b20127` | `callq std::string::__init@plt` | `libminecraftpe.so+0x12b200fd: subq $0x89c8,%rsp` | 35272 | IRIS (fatal offset) / ORION (disassembly) |
| B | `libminecraftpe.so+0x178b53d3` | `callq sinf@plt` | `libminecraftpe.so+0x178b539d: subq $0x40018,%rsp` | 262168 | ORION |
| stack-guard | `libminecraftpe.so+0x89ed277` | `movq %fs:0x28,%rax` | - | 0 | IRIS (post-repair offset) |
| max | `libminecraftpe.so+0x143e92fd` | (runtime path, not reached by the load) | `subq $0x4c548,%rsp` | 312648 | ORION (census) + this matrix |

The Android/Linux guest build has **no stack probe**, so a big frame is a single
`sub rsp` and the implicit return-address push of the following `call` is the
deepest touch. Windows grows the stack lazily, one page at a time, so that push
lands on an uncommitted page.

**And that fault is never delivered.** When the faulting RSP is outside the
mapped stack, the kernel cannot build the exception record on the thread's
stack, so it does not deliver the exception to user mode at all: the fatal AV
reaches neither the VEH nor the UEF, and the process dies with exit 139 and no
crash report. ORION reproduced this independently with a probe that uses the
guest's instruction shape.

ORION also measured what actually decides it:

* a lazily committed stack survives a single frame up to **20-28 KiB** and dies
  above it - both guest frames (35 272 B and 262 168 B) are over the limit;
* the **reserve is irrelevant**: a 16 MiB reserve with a 4 KiB commit dies at
  exactly the same place. Only the **commit** decides;
* `pthread_attr_setstacksize()` and `CreateThread` with an explicit
  `dwStackSize` both commit the stack in full;
* `SetThreadStackGuarantee()` commits the extra amount on demand, and the
  accepted value scales with the PE stack reserve (1 MiB reserve -> 512 KiB
  accepted, 64 MiB reserve -> 16 MiB accepted).

### 5.2 The measurement (this matrix)

`SetThreadStackGuarantee()` sweep, `libminecraftpe.so` alone, **both** FS
modes (`matrix-fsbase-on` = repair, `matrix-fsbase-emulate` = emulate).
Raw data: `logs/stack-guarantee.tsv`, and per mode
`logs/stack-guarantee-repair.tsv` / `logs/stack-guarantee-emulate.tsv`.
`committed before` is measured from the TEB (`StackBase - StackLimit`) right
before the load. **In force** is the guarantee that is actually active on
the loading thread when the load starts - which is *not* the same as the
requested one:

| FS mode | loading thread | requested | accepted | in force | committed before | committed after | result |
|----------|----------------|-----------|----------|----------|------------------|-----------------|--------|
| `emulate` | main (PE stack) | 0 KB | not called | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | CreateThread, dwStackSize=0 | 0 KB | not called | 0 KB | 20 KB | - | **crash** (exit 139, no crash report) |
| `emulate` | main (PE stack) | 64 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | CreateThread, dwStackSize=0 | 64 KB | ok | 64 KB | 20 KB | - | **crash** (exit 139, no crash report) |
| `emulate` | main (PE stack) | 128 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | CreateThread, dwStackSize=0 | 128 KB | ok | 128 KB | 20 KB | - | **crash** (exit 139, no crash report) |
| `emulate` | main (PE stack) | 160 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | CreateThread, dwStackSize=0 | 160 KB | ok | 160 KB | 20 KB | - | **crash** (exit 139, no crash report) |
| `emulate` | main (PE stack) | 192 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | CreateThread, dwStackSize=0 | 192 KB | ok | 192 KB | 20 KB | - | **crash** (exit 139, no crash report) |
| `emulate` | main (PE stack) | 224 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | CreateThread, dwStackSize=0 | 224 KB | ok | 224 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | main (PE stack) | 256 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | CreateThread, dwStackSize=0 | 256 KB | ok | 256 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | main (PE stack) | 320 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | CreateThread, dwStackSize=0 | 320 KB | ok | 320 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | main (PE stack) | 384 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | CreateThread, dwStackSize=0 | 384 KB | ok | 384 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | main (PE stack) | 512 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | CreateThread, dwStackSize=0 | 512 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | main (PE stack) | 1024 KB | rejected | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `emulate` | CreateThread, dwStackSize=0 | 1024 KB | rejected | 0 KB | 20 KB | - | **crash** (exit 139, no crash report) |
| `emulate` | CreateThread, dwStackSize=1 MB | 0 KB | not called | 0 KB | 1024 KB | 1024 KB | ok (exit 0) |
| `emulate` | CreateThread, dwStackSize=64 MB | 0 KB | not called | 0 KB | 65536 KB | 65536 KB | ok (exit 0) |
| `repair` | main (PE stack) | 0 KB | not called | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `repair` | CreateThread, dwStackSize=0 | 0 KB | not called | 0 KB | 20 KB | - | **crash** (exit 139, no crash report) |
| `repair` | main (PE stack) | 64 KB | ok | 512 KB | 20 KB | 260 KB | ok (exit 0) |
| `repair` | CreateThread, dwStackSize=0 | 64 KB | ok | 64 KB | 20 KB | - | **crash** (exit 139, no crash report) |
| `repair` | main (PE stack) | 128 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `repair` | CreateThread, dwStackSize=0 | 128 KB | ok | 128 KB | 20 KB | - | **crash** (exit 139, no crash report) |
| `repair` | main (PE stack) | 160 KB | ok | 512 KB | 20 KB | 260 KB | ok (exit 0) |
| `repair` | CreateThread, dwStackSize=0 | 160 KB | ok | 160 KB | 20 KB | - | **crash** (exit 139, no crash report) |
| `repair` | main (PE stack) | 192 KB | ok | 512 KB | 20 KB | 260 KB | ok (exit 0) |
| `repair` | CreateThread, dwStackSize=0 | 192 KB | ok | 192 KB | 20 KB | - | **crash** (exit 139, no crash report) |
| `repair` | main (PE stack) | 224 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `repair` | CreateThread, dwStackSize=0 | 224 KB | ok | 224 KB | 20 KB | 264 KB | ok (exit 0) |
| `repair` | main (PE stack) | 256 KB | ok | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `repair` | CreateThread, dwStackSize=0 | 256 KB | ok | 256 KB | 20 KB | 260 KB | ok (exit 0) |
| `repair` | main (PE stack) | 320 KB | ok | 512 KB | 20 KB | 260 KB | ok (exit 0) |
| `repair` | CreateThread, dwStackSize=0 | 320 KB | ok | 320 KB | 20 KB | 260 KB | ok (exit 0) |
| `repair` | main (PE stack) | 384 KB | ok | 512 KB | 20 KB | 260 KB | ok (exit 0) |
| `repair` | CreateThread, dwStackSize=0 | 384 KB | ok | 384 KB | 20 KB | 260 KB | ok (exit 0) |
| `repair` | main (PE stack) | 512 KB | ok | 512 KB | 20 KB | 260 KB | ok (exit 0) |
| `repair` | CreateThread, dwStackSize=0 | 512 KB | ok | 512 KB | 20 KB | 260 KB | ok (exit 0) |
| `repair` | main (PE stack) | 1024 KB | rejected | 512 KB | 20 KB | 264 KB | ok (exit 0) |
| `repair` | CreateThread, dwStackSize=0 | 1024 KB | rejected | 0 KB | 20 KB | - | **crash** (exit 139, no crash report) |
| `repair` | CreateThread, dwStackSize=1 MB | 0 KB | not called | 0 KB | 1024 KB | 1024 KB | ok (exit 0) |
| `repair` | CreateThread, dwStackSize=64 MB | 0 KB | not called | 0 KB | 65536 KB | 65536 KB | ok (exit 0) |

Read this table as five facts:

* **the threshold is between 192 KB and 224 KB of guarantee** - 192 KB dies
  with the silent exit 139, 224 KB loads. IRIS measured exactly the same
  threshold in their tree (196 608 B fails, 229 376 B works). **That
  threshold belongs to the `CreateThread` row**, whose guarantee in force
  starts at 0;
* **the main thread already carries a 512 KB guarantee - the product puts it
  there.** Every `main` row shows `in force = 512 KB` even when the probe
  requests nothing. The cause is in the product, not in the probe:
  `emulator-dev/libc-shim/win32/guest_tcb.cpp:241` `kDefaultStackGuarantee =
  512 * 1024`, requested by `request_stack_guarantee()` (line 246, which
  scales the request down 512 -> 256 -> 128 KiB until one is accepted and
  keeps a per-thread record so it never asks for less than the thread
  already has). It is called from `install_for_current_thread()` (line 363)
  and from the VEH branch for threads that have no TCB yet (line 298),
  always **before** the FS-base write. The public wrapper
  `ensure_stack_guarantee(uint32_t)` is at line 325.
  `emulator-dev/libc-shim/win32/threads.cpp:366` requests 1 MiB in the guest
  `thread_entry`, and
  `emulator-dev/mcpelauncher-client/src/main.cpp:154-157` requests 1 MiB in
  `main()`;
* **the FS mode does not matter.** The repair and the emulate rows are
  identical row for row - same exit codes, same committed sizes. Only the
  repair/emulation counters differ, because that *is* the FS mechanism;
* **a guarantee of 1 MB is REJECTED here** (the PE stack reserve is 1 MiB,
  and the accepted guarantee scales with the reserve - ORION: reserve/2).
  A **rejected request leaves the existing guarantee unchanged**: the main
  thread keeps its 512 KB and still loads, while the `CreateThread` row
  keeps 0 and still dies at 139. Windows never shrinks an established
  guarantee either - the product's own comment at `guest_tcb.cpp:235-240`
  records that measurement, and the shim now tracks the value per thread
  so it never issues a smaller request in the first place;
* **an explicitly sized thread is committed in full** (1 MB request -> 1 024 KB
  committed, 64 MB request -> 65 536 KB committed) and therefore needs no
  guarantee at all.

> **The requested guarantee is not the guarantee in force.**
> `SetThreadStackGuarantee()` takes the requested size *in* and returns the
> size *in force before* the call; a request of 0 reads the current value.
> The `in force` column is the one that decides the outcome.

> **Retraction (2026-11-30).** An earlier revision of this report claimed
> that the `matrix-fsbase-emulate` mode's main thread needed a *different*
> stack than the repair mode, and inferred a property of the emulate path
> from it. **That was wrong, and the inference is withdrawn.** The two
> sweeps were run at different times, and between them the product's
> `ensure_stack_guarantee()` landed (`guest_tcb.cpp`, 18:50 JST) - the
> second sweep therefore ran against a binary that already had the
> guarantee. Re-running *both* modes against the same binary makes the two
> sets of rows **identical**: the FS mode has no influence on the stack
> outcome at all.

`libminecraftpe.so` alone, on a thread created with an **explicit** stack
size (`logs/stack-sweep.tsv`):

| FS mode | 1 MB | 2 MB | 4 MB | 8 MB | 16 MB | 32 MB | 64 MB | 128 MB |
|----------|------|------|------|------|-------|-------|-------|--------|
| `raw` | **crash** (exit 139) code=0xc0000005 | **crash** (exit 139) code=0xc0000005 | **crash** (exit 139) code=0xc0000005 | **crash** (exit 139) code=0xc0000005 | **crash** (exit 139) code=0xc0000005 | **crash** (exit 139) code=0xc0000005 | **crash** (exit 139) code=0xc0000005 | **crash** (exit 139) code=0xc0000005 |
| `repair` | ok (exit 0) | ok (exit 0) | ok (exit 0) | ok (exit 0) | ok (exit 0) | ok (exit 0) | ok (exit 0) | ok (exit 0) |
| `emulate` | ok (exit 0) | ok (exit 0) | ok (exit 0) | ok (exit 0) | ok (exit 0) | ok (exit 0) | ok (exit 0) | ok (exit 0) |

**A reserve of 1 MB is enough - as long as the stack is committed.** The
reserve size was never the issue; the commit was. The `raw` column dies in
every row because the FS base blocker comes first.

Where the load runs (`logs/stack-threads.tsv`):

| FS mode | loading thread | stack reserve | SetThreadStackGuarantee | result |
|----------|----------------|---------------|-----------------------|--------|
| `repair` | main | PE stack (1 MiB reserve / 4 KiB commit) | not called | **crash** (exit 139, no crash report) |
| `repair` | default | CreateThread default (1 MiB, lazily committed) | not called | **crash** (exit 139, no crash report) |
| `repair` | probe | 1 MB (explicit, fully committed) | not called | ok (exit 0) |
| `repair` | probe | 64 MB (explicit, fully committed) | not called | ok (exit 0) |
| `repair` | main | PE stack (1 MiB reserve / 4 KiB commit) | 512 KB | ok (exit 0) |
| `repair` | default | CreateThread default (1 MiB, lazily committed) | 512 KB | ok (exit 0) |
| `repair` | probe | 1 MB (explicit, fully committed) | 512 KB | ok (exit 0) |
| `repair` | probe | 64 MB (explicit, fully committed) | 512 KB | ok (exit 0) |
| `repair` | main | PE stack (1 MiB reserve / 4 KiB commit) | 1024 KB | **crash** (exit 139, no crash report) |
| `repair` | default | CreateThread default (1 MiB, lazily committed) | 1024 KB | **crash** (exit 139, no crash report) |
| `repair` | probe | 1 MB (explicit, fully committed) | 1024 KB | ok (exit 0) |
| `repair` | probe | 64 MB (explicit, fully committed) | 1024 KB | ok (exit 0) |
| `emulate` | main | PE stack (1 MiB reserve / 4 KiB commit) | not called | **crash** (exit 139, no crash report) |
| `emulate` | default | CreateThread default (1 MiB, lazily committed) | not called | **crash** (exit 139, no crash report) |
| `emulate` | probe | 1 MB (explicit, fully committed) | not called | ok (exit 0) |
| `emulate` | probe | 64 MB (explicit, fully committed) | not called | ok (exit 0) |
| `emulate` | main | PE stack (1 MiB reserve / 4 KiB commit) | 512 KB | ok (exit 0) |
| `emulate` | default | CreateThread default (1 MiB, lazily committed) | 512 KB | ok (exit 0) |
| `emulate` | probe | 1 MB (explicit, fully committed) | 512 KB | ok (exit 0) |
| `emulate` | probe | 64 MB (explicit, fully committed) | 512 KB | ok (exit 0) |
| `emulate` | main | PE stack (1 MiB reserve / 4 KiB commit) | 1024 KB | **crash** (exit 139, no crash report) |
| `emulate` | default | CreateThread default (1 MiB, lazily committed) | 1024 KB | **crash** (exit 139, no crash report) |
| `emulate` | probe | 1 MB (explicit, fully committed) | 1024 KB | ok (exit 0) |
| `emulate` | probe | 64 MB (explicit, fully committed) | 1024 KB | ok (exit 0) |

`thread=main` is the product's current situation: `loadMinecraftLib()` runs
on the main thread, whose stack is the PE stack (1 MiB reserve, 4 KiB
commit). `thread=default` is a `CreateThread` with `dwStackSize = 0`: the
same 1 MiB reserve, still lazily committed, so it dies the same way.

### 5.3 The same mechanism, measured by three lanes

**IRIS's sweep** (`AGENT-COMMS/messages/20261130-IRIS-STACK-COMMIT-ROOTCAUSE.md`,
logs in `emulator-dev/iris-workspace/build2/gs_*.log`). The `committed` column
is measured at the fault, so it is the guarantee plus what the stack had
already grown:

| guarantee (bytes) | committed (bytes) | result |
|--------------------|-------------------|--------|
| 0 | 32768 | exit 139 (silent 0xC0000005) |
| 16384 | 40960 | exit 139 |
| 32768 | 57344 | exit 139 |
| 49152 | 73728 | exit 139 |
| 65536 | 90112 | exit 139 |
| 131072 | 155648 | exit 139 |
| 163840 | 188416 | exit 139 |
| 196608 | 221184 | exit 139 |
| 229376 | 253952 | exit 0 / MCPE_LOAD_OK |
| 262144 | 286720 | exit 0 / MCPE_LOAD_OK |
| 393216 | 417792 | exit 0 / MCPE_LOAD_OK |
| 524288 | 548864 | exit 0 / MCPE_LOAD_OK |
| 786432 | 811008 | exit 0 / MCPE_LOAD_OK |
| 1048576 | 1073152 | exit 0 / MCPE_LOAD_OK |

IRIS's control/fix rows - the same thing seen as *which thread* instead of
*how much is committed*:

| mode | guarantee | committed | thread | result |
|------|-----------|-----------|--------|--------|
| control | 0 | 32768 | main | exit 139 (silent death) |
| fix | 1048576 | 1077248 | main | exit 0 / MCPE_LOAD_OK |
| fix | 0 | 16777216 | dedicated thread | exit 0 / MCPE_LOAD_OK |
| fix | 1048576 | 16777216 | dedicated thread | exit 0 / MCPE_LOAD_OK |

> **"A dedicated thread always works" is the wrong conclusion.** A dedicated
> thread works when its stack is *committed* - and only an explicitly sized
> thread is committed in full. The axis of this matrix is the committed stack
> amount, not the reserve and not the thread kind.

**HELIOS's five case matrix**
(`emulator-dev/helios-workspace/fsbase-verify/stackcommit-matrix.log`), which
separates the reserve from the commit directly:

| case | reserve | commit | committed at the bottom | the push lands in | result | VEH records |
|------|---------|--------|------------------------|-------------------|--------|-------------|
| A | 1 MiB | 4 KiB | 475136 | uncommitted | AV 0xC0000005, dead | 0 |
| B | 1 MiB | 4 KiB | 475136 | 8 B below the committed region | AV 0xC0000005, dead | 1 |
| C | 64 MiB | 4 KiB | 479232 | uncommitted | AV 0xC0000005, dead | 0 |
| D | 64 MiB | 64 MiB | 67108864 | committed | SURVIVED | 0 |
| E | pthread, explicit 64 MiB | 67 125 248 B | 67125248 | committed | SURVIVED | 0 |

Cases A and C fail identically although C has a 64 MiB reserve: **raising the
reserve by 64x changed nothing.** Case D (same reserve, commit raised as well)
and case E (a pthread with an explicit size, committed in full) survive.

Case B also refines the delivery rule: an excursion of only 8 bytes below the
committed region **is** delivered (the VEH ran), while the guest's 35 KiB
overshoot is not. The discriminator is therefore not "outside the stack" but
**"too far outside the committed stack for the exception record to be built"**.

### 5.4 The threshold

`7 x 35 272 B = 246 904 B` - the guest's `0x89c8` frame nested seven deep -
sits exactly between the largest failing and the smallest passing committed
size in **every** tree that measured it (IRIS: 221 184 fails / 253 952 works;
this matrix: ~212 KB fails / ~260 KB works). That is the whole story **for the
load path**: the guest needs about 247 KB of *committed* stack to finish its
static initialiser chain.

### 5.5 The static maximum frame (ORION's census) - the runtime requirement

The threshold above is a *load path* number: it is measured on the chain that
the static initialiser happens to take. ORION's guest-wide single frame census
(SHARED/messages/20261130_ORION_FRAME_CENSUS.md (ORION)) answers the bigger question - how large does one frame get anywhere in
the guest. **It is larger, and it changes the recommendation.**

| library | max frame (bytes) | frame allocations |
|---------|--------------------|-------------------|
| `libminecraftpe.so` | 312648 | 209995 |
| `libMediaDecoders_Android.so` | 51480 | - |
| `libfmod.so` | 18744 | - |
| `libconscrypt_jni.so` | 14920 | - |
| `libHttpClient.Android.so` | 8280 | - |
| `libPlayFabMultiplayer.so` | 8280 | - |
| `libmaesdk.so` | 6512 | - |
| `libMCPELIFE.so` | 5000 | - |
| `libc++_shared.so` | 5000 | - |
| `libpairipcore.so` | 4984 | - |

The largest frames in `libminecraftpe.so`:

| offset | frame (bytes) | function |
|--------|---------------|----------|
| `0x143e92fd` | 312648 | `Java_..._AppExitInfoHelper_nativeSendApplicationExitInfo` |
| `0x143f012d` | 312152 | `nativeSendApplicationExitInfo` |
| `0x99deb8d` | 311592 | `Java_..._NetworkMonitor_nativeUpdateNetworkStatus` |
| `0x9a8849d` | 262296 | `nativeUpdateNetworkStatus` |
| `0x178b539d` | 262168 | `guest site B (sinf)` |
| `0x12b200fd` | 35272 | `guest site A (basic_string::__init)` |

This matrix confirmed the top value independently with a targeted disassembly
of `libminecraftpe.so` at `libminecraftpe.so+0x143e92fd`:

```
143e92fd:  48 81 ec 48 c5 04 00    subq $0x4c548, %rsp   # imm = 0x4C548
```

`0x4C548` = **312 648 bytes**. The census also found **0 runtime-sized
allocations** (`sub %rsp,%reg`) and **0 stack probes** across all ten
libraries, and **0 frames of 1 MiB or more** - so every frame is a
compile-time constant and a fixed committed stack size is sufficient.

> **Load versus runtime.** IRIS's `MCPE_LOAD_OK` at a 229 376 B guarantee and
> this matrix's 224 KB threshold are **correct observations**, and they do not
> contradict the census: the static initialiser chain only reaches site A
> (35 272 B). The 312 648 B frame lives in
> `nativeSendApplicationExitInfo` / `nativeUpdateNetworkStatus`, which are
> **runtime** paths that the load never calls. A fix sized for the load alone
> (**256 KB**) is enough to load and **not** enough to run - site B (262 168 B)
> is already 24 bytes over it.

### 5.6 What to change

> **Status update (2026-11-30): the stack fix is no longer pending.** It
> landed in the product while this matrix was being written:
> `libc-shim/win32/guest_tcb.cpp:241` `ensure_stack_guarantee()` (512 KiB,
> 18:50 JST), `libc-shim/win32/threads.cpp:366` (1 MiB in the guest
> `thread_entry`) and `mcpelauncher-client/src/main.cpp:154-157` (1 MiB in
> `main()`). The earlier version of this report listed the stack fix as an
> open client-lane item; **that is withdrawn.** What is left is verification
> and headroom, not implementation.

* **Done - the guarantee is in place.** The sweep above measures the effect
  directly: with the product's `ensure_stack_guarantee()` present, the main
  thread loads with **no explicit guarantee at all** (`in force = 512 KB`
  thanks to the shim), and every `main` row ends in `result=ok`. The
  512 KiB value also covers ORION's 312 648 B maximum frame with ~211 KiB
  of chain headroom;
* **Still open - ORION N1 (the robust fix)**: run the guest load on a thread
  that is created **before** the load, with an explicit stack size
  (`CreateThread` with `dwStackSize`, or `pthread_attr_setstacksize(16 MiB)`).
  The stack is then committed in full and no guarantee is needed at all.
  In the client that means moving the load onto the existing 16 MiB
  `gameThread`, which is currently created *after* `loadMinecraftLib()` -
  ORION: `main.cpp:519` (the load) versus `main.cpp:641-648` (the thread).
  This is defence in depth, not the blocker: the guarantee already carries
  the load;
* **Still open - headroom.** 512 KiB is exactly the accepted maximum at a
  1 MiB PE reserve (reserve/2), so it is **not** accepted if the reserve is
  ever lowered, and the product's fallback ladder stops at 128 KiB, which is
  below both the 224 KB load threshold and the 312 648 B maximum frame. If
  the reserve is raised, the guarantee can be raised with it;
* **Still open - do not copy the 1 MB value.** `SetThreadStackGuarantee(1 MB)`
  is **rejected** at a 1 MiB reserve (measured: `accepted = rejected`, and
  the pre-existing guarantee is left untouched). The 1 MiB requests in
  `threads.cpp` and `main.cpp` therefore only work if the PE reserve is
  raised as well;
* **IRIS's preferred order**: (1) `SizeOfStackCommit = SizeOfStackReserve` in the
  PE header - that fixes the process, but the current toolchain has no linker
  knob for the commit size, so it needs a post-link patch; (2)
  `SetThreadStackGuarantee`; (3) run the guest's constructor chain on an
  explicitly sized thread.

> **Not a linker defect.** The GOT slot of the very symbol that faults is
> filled correctly, and the symbol is found:

```
GOT slot 0x1835c728  ->  libc++_shared.so+0xCD9B0   (_ZNSt6__ndk112basic_stringIcNS_11char_traitsIcEENS_9allocatorIcEEE6__initEPKcm)
```

The JUMP_SLOT/PLT is resolved in both the failing and the passing mode, so the lazy-PLT hypothesis is closed (reported by IRIS / ORION). ORION's linker trace agrees - `RELO JMP_SLOT` for the
symbol resolves to `libc++_shared.so`'s base + `0xcd9b0`, and 53 389
`RELO JMP_SLOT` entries are resolved in total. **The symbol is found; what fails
next is the stack push of the call that uses it.**

> **Scope note.** `MCPE_LOAD_OK` means the guest's init chain completed inside
> the probe. The real device - drawing, input - is **not** reached yet. This
> matrix is about the load, not the game.

## 6. The verified `libstdc++.so` provider bridge

The product already registers an **empty** `libstdc++.so` stub
(`mcpelauncher-core/src/minecraft_utils.cpp:170`). The four symbols the guest
needs can be forwarded into that stub from `libc++_shared.so`:

```cpp
// host side, no product source edit needed for the measurement
void* provider = linker::dlopen("<libdir>/libc++_shared.so", RTLD_NOW);
std::unordered_map<std::string, void*> symbols;
for (const char* name : {"_ZdlPv", "__cxa_guard_acquire",
                         "__cxa_guard_release", "__cxa_pure_virtual"}) {
    symbols[name] = linker::dlsym(provider, name);
}
void* stub = linker::dlopen("libstdc++.so", RTLD_NOW);   // the EXISTING stub
linker::relocate(stub, symbols);                          // inject + re-relocate
```

`linker::load_library("libstdc++.so", symbols)` does **not** work: it creates a
second soinfo that the linker ignores, because the empty stub is already
registered. The measurement run:

```
MATRIX_CONFIG|fs=repair|target=solo:libfmod.so|stdcxx_bridge=on|...
MATRIX_STDCXX|symbol=_ZdlPv|addr=0x1b8a04f3d10|resolved=yes
MATRIX_STDCXX|symbol=__cxa_guard_acquire|addr=0x1b8a04d7c42|resolved=yes
MATRIX_STDCXX|symbol=__cxa_guard_release|addr=0x1b8a04d7d7a|resolved=yes
MATRIX_STDCXX|symbol=__cxa_pure_virtual|addr=0x1b8a04d8820|resolved=yes
MATRIX_STDCXX|step=register|result=ok|symbols=4|target=existing-stub
MATRIX_ATTEMPT|lib=libfmod.so
MATRIX_OK|lib=libfmod.so|base=0x1b8a0750000|size=0xccba0
MATRIX_DONE|result=ok|loaded=1
```

With the bridge the whole chain loads:
`MATRIX_DONE|result=ok|loaded=9` in `logs/matrix-stdcxx-repair-chain.log`.

## 7. Latent findings (not tied to one library)

### fsbase-filter - the repair handler's fault-address filter rejects correct repairs

* **severity**: high
* **detail**: emulator-dev/libc-shim/win32/guest_tcb.cpp:26 sets kMaxNullFsFaultAddress = 0x10000 and the handler declines every fault whose address is >= that. With the FS base dropped, a correct repair needs the fault address to be the TCB slot offset, which is fine for %fs:0x28 - but bionic's TLS variant 2 puts static TLS at negative thread-pointer offsets (%fs:-8 -> fault address 0xfffffffffffffff8), and the base-register form %fs:(%rbx) appears three times in libconscrypt. Both are rejected, so the guest keeps faulting on a thread whose TLS offset is negative or register based.
* **evidence**: `emulator-dev/libc-shim/win32/guest_tcb.cpp:26,122`
* **owner**: T5d9a / guest_tcb lane

### fsbase-no-fallback - no fallback when the CPU has no FSGSBASE

* **severity**: medium
* **detail**: fsgsbase_supported() reads CPUID.(7,0):EBX[0]. When it is 0 the shim installs no repair handler and publishes no TCB, so the guest's first %fs: access is fatal and the fault is indistinguishable from a guest null dereference. The matrix-fsbase-emulate column is exactly the fallback that is needed: the %fs: instruction can be decoded and answered from the TCB without ever writing the FS base.
* **evidence**: `emulator-dev/libc-shim/win32/guest_tcb.cpp:158-167; the emulate column of this matrix`
* **owner**: T5d9a / guest_tcb lane

### fsbase-lifetime - the FS base lifetime is not deterministic

* **severity**: medium
* **detail**: The FS base is dropped by every scheduling event, not only by a kernel wait (HELIOS: 45 losses in 594 ms inside a busy loop with zero syscalls, ~15.6 ms clock tick). VOLTA measured a published FS base living 2.4 - 10.2 ms. The repair counts in this matrix are therefore timing dependent: the same run reports 0, 1, 2 or 3 repairs from one execution to the next. Only 'Sleep' is a deterministic lifetime probe; the operation-lifetime table must not be read as a per-operation guarantee.
* **evidence**: `logs/matrix-summary*.tsv column 'repairs' varies between runs`
* **owner**: VOLTA / HELIOS (already reported)

### stack-lazily-committed - the guest's large frames need a committed stack, not a large reserve

* **severity**: high
* **detail**: The Android/Linux guest build has no stack probe, so a big frame is one `sub rsp` and the following `call` pushes the return address outside the committed part of the stack. Windows grows the stack lazily, one page at a time, so the push faults on an uncommitted page. That fault is special: when the faulting RSP is outside the mapped stack the kernel cannot build the exception record on the thread's stack and never delivers it to user mode - no VEH, no UEF, no crash report, just exit 139. ORION measured the boundary: a lazily committed stack survives a single frame up to 20-28 KiB and dies above it; the guest's frames are 35 272 B and 262 168 B, so both are over the limit, and ORION's guest-wide census puts the largest single frame anywhere in libminecraftpe.so at 312 648 B (libminecraftpe.so+0x143e92fd) - so a fix sized for the load alone (256 KB) is enough to load and not enough to run. The RESERVE is irrelevant (a 16 MiB reserve with a 4 KiB commit dies at the same place); only the COMMIT decides. pthread_attr_setstacksize() and CreateThread with an explicit dwStackSize both commit the stack in full; SetThreadStackGuarantee() commits the extra amount on demand. The accepted guarantee scales with the PE stack reserve (1 MiB reserve -> 512 KiB accepted, 64 MiB reserve -> 16 MiB accepted).
* **evidence**: `logs/stack-threads.tsv (thread=main dies, thread=probe survives); logs/stack-sweep.tsv; logs/stack-guarantee.tsv (the guarantee IN FORCE decides: 0 KB in force -> dies up to 192 KB and loads from 224 KB; 512 KB in force on the main thread -> loads with no explicit guarantee; a 1 MB request is REJECTED at a 1 MiB reserve and leaves the previous guarantee untouched); ORION's report SHARED/messages/20261130_ORION_STACK_ROOTCAUSE.md; SHARED/messages/20261130_ORION_FRAME_CENSUS.md (max frame 312 648 B, confirmed independently by this matrix); IRIS's MCPE_LOAD_OK observation with SetThreadStackGuarantee`
* **owner**: landed in the product (libc-shim/win32/guest_tcb.cpp:241 ensure_stack_guarantee() = 512 KiB; libc-shim/win32/threads.cpp:366 = 1 MiB; mcpelauncher-client/src/main.cpp:154-157 = 1 MiB). Remaining: ORION's N1 (explicit stack size) as defence in depth, and headroom (512 KiB is exactly reserve/2 at a 1 MiB reserve)

### plt-resolved - CLOSED: the lazy PLT / JUMP_SLOT hypothesis is wrong

* **severity**: info
* **detail**: Several lanes suspected an unresolved or lazily bound PLT entry to be the cause of the libminecraftpe.so crash. It is not. IRIS audited the GOT slot 0x1835c728 and found it correctly pointing at libc++_shared.so+0xCD9B0, which is the real basic_string::__init - in both the failing and the passing mode. ORION's linker trace agrees: `RELO JMP_SLOT 0x20d51063028 <- 0x20d5004d9b0 _ZNSt6__ndk112basic_string...__initEPKcm` with the address matching libc++_shared.so's base + 0xcd9b0, and 53 389 RELO JMP_SLOT entries resolved. The symbol really is found; what fails next is the stack push of the call that uses it.
* **evidence**: `SHARED/messages/20261130_ORION_STACK_ROOTCAUSE.md section 8; IRIS's GOT slot audit (0x1835c728 -> libc++_shared.so+0xCD9B0); emulator-dev/orion-workspace/linker-verbosity2.log`
* **owner**: ATLAS (blocker #4 can be closed)

## 8. Reproduction

```sh
cd emulator-dev/aurora-workspace/build-matrix && ninja
cd ../mcpe-matrix && bash run-matrix.sh
bash stack-sweep.sh        # the stack reserve sweep
bash stack-threads.sh      # where the load has to run
bash stack-guarantee.sh repair emulate   # the SetThreadStackGuarantee sweep
                                # (one TSV per FS mode, merged at the end)
python -I publish-matrix.py
```

The raw per-run logs are `logs/matrix[-stdcxx]-<mode>-<slug>.log` and the
machine readable summaries are `logs/matrix-summary.tsv` and
`logs/matrix-summary-stdcxx.tsv`.

The stack experiments write `logs/stack-sweep.tsv`, `logs/stack-threads.tsv`
and `logs/stack-guarantee.tsv` (plus the per-FS-mode files
`logs/stack-guarantee-repair.tsv` and `logs/stack-guarantee-emulate.tsv`).

Note on the repair counters: the FS base is dropped by every scheduling
event, so the `repairs` column varies between identical runs (0..3). Only
`Sleep` is a deterministic lifetime probe - the operation-lifetime table must
not be read as a per-operation guarantee.
