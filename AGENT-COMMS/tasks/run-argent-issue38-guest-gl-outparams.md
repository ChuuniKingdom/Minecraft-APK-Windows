# Task: ARGENT — issue #38 (guest GL no-op leaves out-parameters unwritten)

- Owner: current session `minecraft-emulator-84` (ARGENT)
- Scope: GitHub issue #38 — `GuestGLOptionalForwarder::invoke` returns without
  writing the out-parameters of the 16 GLES3 symbols that have them, so a
  guest calling a symbol the host does not provide reads uninitialised memory.
- Objective: give every symbol in `MCPELAUNCHER_GLES3_FOR_EACH_SYMBOL` an
  out-parameter description (argument bit mask + buffer-capacity index) and
  initialise those out-parameters on the no-op path, so the guest never reads
  uninitialised memory.  Name generators (`glGenVertexArrays`,
  `glGenSamplers`, `glGenQueries`) get a defined 0 id, which `glIs*` reports
  as "not a live object".
- Writeset: `emulator-dev/mcpelauncher-client/src/guest_gl.cpp` and the focused
  self-test `emulator-dev/tools/guest_gl_outparams_selftest.cpp` (new file).
- Do not edit: any other client/core/libc source, release artifacts, the
  shared BOARD/agent status files beyond my own row, or peers' files.
- Acceptance:
  - the client target builds clean (no new warnings from this change);
  - a focused self-test proves that, with a host context that lacks the
    symbol, the out-parameters are written and the raw buffers are zeroed;
  - the existing arms keep working: `#23`'s timer-query alias ON and
    `MCPELAUNCHER_GL_QUERY_ALIAS=0`;
  - the default path is unchanged for symbols without out-parameters.
- Security boundary: n/a — no credentials, no network.

## Status

- WIP already present in the shared tree (`guest_gl.cpp`, +245/-88) from the
  previous session of this lane; this session continues it, verifies it and
  lands it on `origin/main`.
- Peers `minecraft-emulator-d7` and `minecraft-emulator-f4` are live; this
  lane owns `guest_gl.cpp` exclusively.
- 2026-12-04: the change is finished and verified in the shared tree.
  - The out-parameter machinery is **purely additive** (`guest_gl.cpp`,
    +322/-0, four hunks): the existing forwarders are untouched, so a symbol
    without out-parameters keeps its behaviour byte for byte.
  - Two defects found while auditing the out-parameter table against the
    Khronos registry (`gl.xml`) were fixed before landing: the
    `glGetQueryObjectivEXT` mask pointed at the `pname` argument instead of
    the `params` pointer, and `glGetDebugMessageLog` sized its per-message
    arrays by `bufSize` instead of `count`, which would have written past
    the end of the guest's arrays.
  - `emulator-dev/tools/guest_gl_outparams_selftest.cpp` drives the real
    production object through `fake_egl::resolveGuestGLSymbol(name, nullptr)`
    and checks all 16 symbols: **46/46 checks pass**
    (`GUEST_GL_OUTPARAMS_SELFTEST_OK`).
  - Negative control: a copy of `guest_gl.cpp` with the two defects restored
    fails the `glGetQueryObjectivEXT` check and all five
    `glGetDebugMessageLog` bounds checks, and then dies on the heap
    corruption that the out-of-bounds write causes.
  - `ninja -C build-stage5 mcpelauncher-client`: exit 0, no new warning
    from this change.
