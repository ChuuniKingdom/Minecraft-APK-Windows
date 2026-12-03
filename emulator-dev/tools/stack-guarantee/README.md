# Stack guarantee A/B probe (issue #10)

`stack_descent_probe.cpp` is the acceptance probe for issue #10 ("the stack
guarantee is hard-coded to 512 KiB instead of being derived from the thread's
reserved stack size").

It runs on the main thread with a 64 MiB PE stack reserve -- the same reserve
the product's `mcpelauncher-pe-stack-patch.exe` gives the launcher -- and
compares the two arms of the fix:

| arm | guarantee |
|---|---|
| `fixed` | 512 KiB (the old hard-coded value) |
| `derived` | `reserve / 2` (the new value) |

## Why the rule is `reserve / 2`

Windows commits a thread's stack lazily: the kernel commits a page only when
the guard page just below it is touched. `SetThreadStackGuarantee` commits a
band below the stack so that the overflow area is usable.

The landing zone has to fit below the committed stack and the overflow area has
to fit below the landing zone, so the usable descent is

```
usable descent = min(guarantee, reserve - guarantee)
```

which is maximised at `guarantee = reserve / 2`. The API's ceiling is the
*whole* reserve rather than half of it, so a request of `reserve / 2` is
accepted outright and a request of the full reserve is not.

## Why the failure is undeliverable

The guest's constructor chain uses frames of up to `0x4C548` bytes (312,648)
and contains no stack probing, so one frame can step over the guard page into
reserved-but-uncommitted memory.

The kernel builds the exception record on the faulting thread's *own* stack.
When the stack pointer itself is inside uncommitted memory there is nowhere to
put that record, so the fault is never delivered: no vectored handler, no
unhandled filter, the process dies (exit 139 / `0xC0000005`).

The probe installs a vectored handler that counts the access violations and
continues, exactly like the shim's repair handler, so the two outcomes are
distinguishable:

* exit 0 with `delivered_avs > 0` -- the fault was **deliverable**, the frame
  stayed inside the guarantee band;
* exit `0xC0000005` with no handler run -- the fault was **undeliverable**,
  the frame reached past the band into reserved memory.

## Build

```
clang++.exe -O2 -std=gnu++17 stack_descent_probe.cpp -o stack-descent-probe.exe \
    -Wl,--stack,67108864
```

The `-Wl,--stack,67108864` flag is what gives the PE a 64 MiB
`SizeOfStackReserve` (with the default 4 KiB commit), matching the product.

## Run

```
stack-descent-probe.exe <fixed|derived> <frame-bytes>
```

## Measured result (2026-12-03, Windows 11 x64)

64 MiB reserve, so the `derived` arm requests 32 MiB.

| frame | `fixed` (512 KiB) | `derived` (32 MiB) |
|---|---|---|
| 312,648 (`0x4C548`) | exit 0 | exit 0 |
| 1,048,576 (1 MiB) | **exit `0xC0000005`** | exit 0, SURVIVED |
| 4,194,304 (4 MiB) | **exit `0xC0000005`** | exit 0, SURVIVED |
| 16,777,216 (16 MiB) | **exit `0xC0000005`** | exit 0, SURVIVED |

The `fixed` arm dies as soon as the frame exceeds the 512 KiB guarantee; the
`derived` arm survives a 16 MiB frame -- 32x the guest's largest constructor
frame.

## The product's own trace

The shim prints one line per thread when
`MCPELAUNCHER_STACK_GUARANTEE_TRACE` is set to a non-zero value:

```
[stack-guarantee] granted tid=32620 reserve=67108864 target=33554432 granted=33554432
[stack-guarantee] granted tid=3888  reserve=67108864 target=33554432 granted=33554432
[stack-guarantee] granted tid=...    reserve=8388608  target=4194304  granted=4194304
```

i.e. the two threads the PE loader creates take the 64 MiB reserve (from the PE
stack patch) and get a 32 MiB guarantee, while the 61 guest threads the shim
creates take the 8 MiB reserve they were created with and get a 4 MiB
guarantee.
