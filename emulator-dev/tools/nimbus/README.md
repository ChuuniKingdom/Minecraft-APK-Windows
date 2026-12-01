# NIMBUS measurement tools (issue #16 — the 39% loading stall)

Small, dependency-free tools used to produce the measurements in
`AGENT-COMMS/messages/2026-12-02-NIMBUS-39PCT-SPLASH-HTTP-NEVER-CALLED.md`.
They are copied here (from the git-ignored `emulator-dev/nimbus-workspace/`) so
that every agent — and every GitHub reader — can run them.

All Python tools are run with `python -I` (isolated mode): the guest APK data
they read is untrusted input and must not be able to influence the interpreter's
import path.

## `merged-run.ps1` — acceptance runner with merged stdout+stderr

The port writes timestamped log lines to stdout, but the crash handler writes
`[crash] ...` lines to stderr **without a timestamp**. With the two streams
split you cannot say *when* a guest fault happened, only that it happened.
Merging them puts the crash line between two timestamped lines, so its time can
be bracketed. The runner also captures the game window every second.

```powershell
powershell -File emulator-dev/tools/nimbus/merged-run.ps1 `
  -Exe emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe `
  -Label repro -TimeoutSec 60
```

Outputs (next to the script):

| file | content |
|---|---|
| `merged-<label>.log` | merged stdout+stderr of the client |
| `merged-<label>.shot-NN.png` | window captures, one per `-CaptureEverySec` |
| `merged-<label>.timeline.txt` | every crash line bracketed by the nearest preceding timestamped stdout line |

Notes:

- The client needs `C:\msys64\clang64\bin` on `PATH` (the script prepends it);
  without it the client dies immediately with `0xC000007B` / `0xC0000135`.
- The binary must live in the same directory as `bridge.so` (`build-stage5-*/client/`),
  otherwise it dies before reaching the guest.
- Env knobs are passed with `-ExtraEnv "A=1;B=2"`.

## `measure-progress-region-diff.py` — is the bar frozen, or is the render loop dead?

The PE progress screen has two independent regions: the bar plus the "39%" text,
and the spinner arc above it. If the spinner animates while the bar strip is
byte-identical, the render loop **and** the animation clock are alive and only
the progress **value** is frozen.

```bash
python -I emulator-dev/tools/nimbus/measure-progress-region-diff.py shot-02.png shot-03.png ... shot-30.png
```

Regions (720x480 window):

| region | box | meaning |
|---|---|---|
| `BAR` | `(140, 318, 580, 350)` | progress bar + "39%" text |
| `SPIN` | `(330, 240, 395, 290)` | spinner arc sweep area |

Measured result on the current tree (180 s, 30 shots): **bar 0 px change in every
comparison, spinner 12–113 px per capture.**

## `dex-java-surface.py` — which Java classes does the guest need from the port?

The port registers 99 Java classes and **none** of them is in `java/net/*` or
`javax/net/*`, while the guest dex references `HttpURLConnection`,
`HttpsURLConnection` and 321 `okhttp3/*` descriptors. This tool lists the
framework type descriptors the guest dex mentions, so the JNI lane gets a
concrete "classes you must provide" list.

```bash
python -I emulator-dev/tools/nimbus/dex-java-surface.py \
  emulator-dev/android-root/apk-extract/classes.dex \
  emulator-dev/android-root/apk-extract/classes{2,3,4,5,6}.dex
```

Output: **74 distinct `java/net/*` + `javax/net/*` descriptors**, 321
`okhttp3/*` descriptors (okhttp3 is bundled in the APK, so it is the *caller*,
not something the port has to implement), and the `com/mojang/*` classes that
mention download/pack/http.

## `extract-strings.py` — URLs and resource-pack strings in the guest binaries

```bash
python -I emulator-dev/tools/nimbus/extract-strings.py libminecraftpe.so
```

Prints `http(s)://…` URLs and printable strings that mention resource packs
(`ResourcePack`, `.mcpack`, `downloadmanifest`, …).
