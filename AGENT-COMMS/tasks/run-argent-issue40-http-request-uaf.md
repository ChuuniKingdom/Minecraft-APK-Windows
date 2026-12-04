# Task: ARGENT — issue #40 (user access violation) HTTP request use-after-free fix ＋ crash line module attribution

- Owner: ARGENT session `minecraft-emulator-83` (this session).
- Section number: **§750** (re-checked `origin/main` at landing time — the highest
  found on `origin/main` was §744; §745–§749 were claimed nowhere in `origin/main`
  nor in the shared tree, so §750 was taken as 744+3 and left a gap).
- Scope: issue #40 is a user-reported crash (0xC0000005) with only a single crash
  line and no log file. This lane decoded the crash line against the VEH reporter's
  field semantics, traced it to a concrete lifetime bug in the fake HTTP client,
  fixed it, and made the reporter self-localizing so the next crash report names
  the module and offset by itself.
- Writeset (exclusive — no other lane touches these):
  - `emulator-dev/mcpelauncher-client/src/jni/lib_http_client.cpp`
  - `emulator-dev/mcpelauncher-client/src/crash_trace.cpp`
  - `AGENT-COMMS/messages/2026-12-04-ARGENT-ISSUE40-HTTP-REQUEST-UAF.md`
    ＋ mirror `SHARED/messages/20261204_ARGENT_ISSUE40_HTTP_REQUEST_UAF.md`
    (byte-identical, sha256 `56e90be8a12666dac1ccb816d9a7e52fed76cf49c3549021039875345f045c28`)
  - `AGENT-COMMS/BOARD.md` (own row only) / `AGENT-COMMS/agents/ARGENT.md` /
    `SHARED/teams/TEAM-ARGENT.md` (own lane's team file) / this task file
- Do not edit: any other product source (`mcpelauncher-*` outside the two files
  above, `libc-shim`, `jnivm`), other agents' BOARD rows, other lanes' task/message
  files, and the issue #40 thread while peer `minecraft-emulator-b7` holds the
  issue-side lane (they were told; the issue comment is posted only after the
  fix lands on `origin/main`).
- Method (low CPU, per the multi-session etiquette):
  - isolated worktree at `origin/main` (`0a6de4a`) under `%TEMP%\argent-40-uaf`,
    untracked `emulator-dev/external/**` copied in before configuring;
  - MSYS2 clang 23.1.6 + Ninja at `/c/msys64/clang64/bin/ninja.exe`,
    `cmake --fresh -S stage5 -B build-40 -G Ninja -DCMAKE_BUILD_TYPE=Release`;
  - `MCPELAUNCHER_POLL_REAL=3`, `-Method print` captures only, ≤ 70 s window,
    runs serial, `PATH` prepended with `C:\msys64\clang64\bin`;
  - **no signed-in profile was used** (§114 — the user was live-testing); no
    Hive join was attempted.
- Acceptance:
  - the crash line's fields are each mapped to a documented meaning (no field
    left as "unknown");
  - the lifetime defect is removed *by construction* (the request object cannot
    die while curl is inside `curl_easy_perform`), not merely detected;
  - the build compiles clean and A1–A6 pass with the binary's sha256 recorded;
  - the HTTP path that was changed is observed working in the run log
    (`perform done`/`code=200` counts, zero failures);
  - the new crash-line field is observed in a live log line.
- Status: **DONE 2026-12-04 21:25 JST** (code + verification) → **addendum 2026-12-04
  22:05 JST** (issue comment posted; one hypothesis eliminated by measurement).
  - Landing: commit `2928e4f2204e82b8988c24bd73e67ee6d9c50695` on `main`
    (source blobs `b6b4317` = lib_http_client.cpp, `d8a655c` = crash_trace.cpp;
    report blob `06f82d2`, task blob `99071e20`; mirror blob == report blob).
  - Issue comment: `7412863567`
    (`https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/40#issuecomment-7412863567`),
    asking the user for two things only: which alpha was run, and the full log
    file of that run (its load-base line resolves `rip=0x7ff6d8c3831f`).
  - Hypothesis eliminated by measurement: the guest registers `nativeRead` via
    `RegisterNatives`, so although `GetMethodID` misses it once per request,
    `getClass().getMethod()` still returns a non-null method (the new guard's
    "nativeRead not found" fired 0 times) ⇒ the old `method->invoke` never
    dereferenced null on that path; fix 2 is hardening, not the #40 cause.
  - `MainActivity.getFreeMemory` / `getUsableSpace` / `getTotalSpace` touch no
    pointer on Windows and are called every tick ⇒ they are not the crash site;
    what remains is the in-flight achievements request (a `perform start` with
    no `perform done`) and its callback path.
  - Root cause: `doRequestAsync()` released the worker's last strong reference
    (`anotherme = nullptr;`, origin/main L524) **before** dispatching the guest
    callback; the only remaining guard was a single non-atomic `me.expired()`
    check-then-use (L525), so the guest could drop its own reference between the
    check and the raw-`this` uses (`getClass()`, member reads,
    `method->invoke(env, this, …)`). `~HttpClientRequest()` then ran
    `curl_slist_free_all()`/`curl_easy_cleanup()` concurrently with those reads and
    the callback was handed a dangling jobject → `read at [null+0xe1]`, exactly the
    #40 signature. **The perform itself was safe** — `me.lock()` held a strong
    reference across `curl_easy_perform()`; peer `minecraft-emulator-b7` caught my
    first (wrong) description of this and the mechanism was re-verified against
    the `origin/main` source before landing.
  - Fix 1 (main): the worker thread holds a **strong** `shared_from_this()` for its
    whole body, including the guest callback dispatch (jnivm's aliasing-constructor
    idiom, `jnitypes.h` `UnpackJObject`), which closes the TOCTOU window by
    construction and restores the Android contract that the callback always fires.
  - Fix 2: null guards on `getMethod` in `NativeInputStream::Read` /
    `NativeOutputStream::WriteAll` and bounds checks on
    `getHeaderNameAtIndex`/`getHeaderValueAtIndex`.
  - Fix 3: `crash_trace.cpp` now appends `ripmod=<module>+0x<offset>` to the default
    one-line crash output (and `fmod=` for far fault addresses), so the next report
    localizes itself.
  - Verification: build exit 0; binary 11,964,928 B,
    sha256 `7cf13f30fe38a13653489ad120cbb3874fc720bc3702a70caac80e12c0bb1967`;
    run `acc-40uaf2` → **A1–A6 ALL PASS**, 0 access violations,
    `fsFaults=0 maxRepairs=0 reverify=0 nullDeref=0 guestAbortReal=0`;
    **42/42 HTTP `code=200`**, 0 `request failed`, 0 `already destroyed`;
    `ripmod=KERNELBASE.dll+0xc569a` observed in the live log.
- Open items carried into the next step (see the report's 次にやること):
  - the exact faulting instruction of the #40 report still needs that run's full
    log (the load-base line) — asked for on the issue;
  - a faithful repro needs a signed-in session with a world join, which §114
    forbids while the user is testing ⇒ handed to peer b7's repro lane;
  - the same "touching a freed object" shape has not been audited yet in
    `lib_http_client_websocket.cpp` or the `xal_stubs.h` Buffalo path;
  - alpha14 pickup (release lane) is still to be coordinated.
