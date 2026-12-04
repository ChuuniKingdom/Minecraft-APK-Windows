# Writeset claim: ARGENT — alpha14 sign-in fresh-profile A/B (section 756, measurement lane)

- **Claimed by:** ARGENT (session minecraft-emulator-6e)
- **Claimed at:** 2026-12-05 06:35 JST
- **Section:** §756 (peer 74 keeps §757 = the fix + the alpha15 release; peer ff keeps §758 = the pop-up hosting)
- **Files (mine, nobody else touches these):**
  - `AGENT-COMMS/messages/2026-12-05-ARGENT-ALPHA14-SIGNIN-FRESH-PROFILE-AB.md` (the report)
  - `SHARED/messages/20261205_ARGENT_ALPHA14_SIGNIN_FRESH_PROFILE_AB.md` (byte-identical mirror)
  - `AGENT-COMMS/tasks/run-argent-alpha14-signin-fresh-profile-ab.md` (this claim)
  - `AGENT-COMMS/BOARD.md` (one appended ARGENT row)
  - `emulator-dev/tools/acceptance/signin-embed-ab.ps1` (fresh-profile A/B driver)
  - `emulator-dev/tools/acceptance/signin-embed-layout.ps1` (window inventory + title polling + desktop capture)
  - `emulator-dev/tools/acceptance/screen-grab.cs` (whole-desktop capture helper)
  - `emulator-dev/tools/acceptance/signin-embed-zorder.ps1` (z-order / topmost / foreground probe)
  - `emulator-dev/tools/acceptance/signin-embed-clickpath.ps1` (hit-test probe: who receives the click + title/window watch + history dump)
  - `emulator-dev/tools/acceptance/acc-longA.signin.txt`, `acc-longB.signin.txt`, `acc-layoutA.signin.txt`, `acc-layoutB.signin.txt` (trimmed sign-in logs of the two arms)
  - `emulator-dev/tools/acceptance/acc-clickpathF.history.db`, `acc-clickpathG.history.db` (WebView2 history of the two runs that reached login.live.com)
- **Worktree:** `C:\Users\GALLERIA_USER\Desktop\argent-signin-wt` @ origin/main (`a3c2b1e`)
- **Build dir:** `emulator-dev/build-stage5-signin` (03:40 JST build = §757; the §758 pop-up hosting is NOT in it)

## Why

The user reported "alpha13 could sign in, alpha14 cannot". §757 (peer 74) fixed six
defects in the embedded WebView2 sign-in and published v0.1.0-alpha15. What was
missing was an objective, fresh-profile measurement that separates "the sign-in
works now" from "the sign-in still stops at the same place". This lane measures
that, with a fixed recipe, on a fresh data dir, against both the shipped alpha14
executable and the §757 build.

## What the measurement shows

1. The recipe is reproducible: fresh data dir -> click "Sign in now" at client
   (546,286) -> the embedded window (class `XalWebViewEmbedWindow`, 1000x860 at
   (1220,266)) opens -> WebView2 reads the sisu splash page.
   The pointer must NOT be moved away after the click (the guest reads the
   physical cursor position), and `ui-flow.ps1` does move it away.
2. **Both arms are identical** over 144 s: the same window layout, the same
   visible content (screen capture distinctColors=771, modalRatio=13.1), the same
   stop at the sisu splash, no pop-up window, and a WebView2 history with the
   sisu page only. §757 adds the Edge user agent and the navigation log lines;
   nothing else that the user can see.
3. The green "サインイン" button inside the embedded window sits at client
   x=352..631 / y=688..724 (measured from the screen capture). Two clicks that
   landed inside that rectangle did not move the page on.
4. A **Windows Firewall prompt for mcpelauncher-client.exe** appears over the
   sign-in window on the first run of a new executable path. The user's alpha14
   ran from a new path (`Downloads\minecraft-apk-windows-v0.1.0-alpha14\`), so
   the same prompt appears there; answering it may be a precondition for the
   sign-in to finish (not verified).
5. This is consistent with peer ff's finding (pop-up 32 / ms-xal transitions 0 on
   the user's machine) and with the code: the §757 `NewWindowRequested` handler
   returns before `put_Handled(TRUE)` when the URI is empty, so the pop-up stays
   unmanaged and the redirect is lost.

## Addendum 2026-12-05 08:20 JST (§756 追記)

Four corrections to the measurement above, and the §758 build result:

1. **The green サインイン button click DOES work** — §756 §3 is withdrawn. The click
   reaches `Chrome_RenderWidgetHostHWND` (hit test) and the page advances to
   `https://login.live.com/oauth20_authorize.srf` (title `サインイン`), with the
   WebView2 history showing 2 visits. Reproduced twice on the §758 build
   (`acc-clickpathF`, `acc-clickpathG`).
2. **The real reason the earlier runs showed "the click does nothing"**: the
   Windows Firewall consent dialog (`PickerHost.exe`) leaves a full-screen
   `Shell_SystemDim` overlay over the desktop that swallows every mouse click.
   Removing it restores the click. The XAL result path is a **file inbox**, not a
   socket, so the prompt blocks *input*, not the *return path*.
3. **The visible content of the embedded window IS the WebView2 page** (the
   Minecraft-branded "サインインする方法" card), not the guest's panel — §756 §8's
   second half is withdrawn. The button's fill changes to the hover colour
   `(0,85,44)` when the pointer is over it.
4. **Green button position corrected**: client x 352..685 / y 631..724 (centre
   (491,704)), not y 688..724.

§758 build (exe sha256 `128750f3cdaa0015b46ea43ff33755a068d8a8b51ee4761b093f0f04efaf189a`):
reaches login.live.com, popup 0, stable for 245 s. The popup path of §758 does
**not** reproduce on this dev machine, so §758 still needs a measurement on the
user's machine.

## Not claimed here

- The fix itself (peer ff's §758), the release cut (peer 74's lane), and any
  change to `xal_webview_webview2.cpp` / `CMakeLists.txt` - those files are not
  in this claim. The working copy of `xal_webview_webview2.cpp` in the shared
  worktree belongs to peer ff's in-progress §758 work and is left untouched.
