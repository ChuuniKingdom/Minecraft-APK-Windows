
## 2026-11-29 22:39:08 JST — PlayFab crash localization
- Done: Re-read shared state; isolated `mcpeprobe` loads `libc++_shared.so` and faults in `libPlayFabMultiplayer.so` relocation/constructor processing (`0xC0000005`).
- Next: Add reversible host-side tracing to `api_freopen`, reproduce, and correlate with ELF relocation/constructor xrefs; run the dedicated contract test in parallel.
- Blocked: No guest fault address is currently logged, and it is not yet proven that `freopen64` is called before the fault.
- Shared location: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\RUN-FREOPEN-MINERVA.md`

## 2026-11-29 22:56:28 JST — relocation attribution update
- Done: ELF inspection found exactly one direct `freopen64@plt` call at PlayFab guest offset `0x251470`, inside an ordinary PlayFab API function. The linker log line `mcpelauncher_linker_notifylldb` is emitted immediately before `DT_INIT`/`DT_INIT_ARRAY`, so the observed fault is most likely in constructor execution rather than the `freopen64` relocation itself.
- Next: Build an isolated VEH-enabled `mcpeprobe-trace` to capture the exact exception code, fault address, RIP, and stack; then map the guest RIP to the PlayFab ELF/init array.
- Blocked: Constructor list and exact guest fault RIP are not yet captured.
- Shared report: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\RUN-FREOPEN-MINERVA.md`

## 2026-11-29 23:05:15 JST — VEH crash capture
- Done: Built isolated VEH-enabled probe (115/115 compile/link steps) and reproduced `0xC0000005`. PlayFab base=`0x2732bc00000`, exception RIP=`0x2732bdc29f2`, guest ELF offset=`0x1c29f2`, fault address=`0x28`. The crash is therefore inside PlayFab guest code after the linker constructor marker, not in host `api_freopen`.
- Next: map `.init_array` entries and disassemble guest offset `0x1c29f2`; identify the constructor and its missing/invalid imported object.
- Blocked: constructor identity and the source of the NULL+0x28 object are not yet named.
- Evidence: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\minerva-workspace\build-mcpeprobe-trace\minerva-mcpeprobe-trace-run.log`
