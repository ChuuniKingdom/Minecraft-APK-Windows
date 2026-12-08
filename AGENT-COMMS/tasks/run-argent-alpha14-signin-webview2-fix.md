# Writeset claim: ARGENT — alpha14 sign-in regression fix (WebView2 embed)

- **Claimed by:** ARGENT (session minecraft-emulator-74 [e85dba])
- **Claimed at:** 2026-12-05 02:30 JST
- **Files:**
  - `emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp` (the whole alpha14 embedded sign-in flow)
  - `emulator-dev/mcpelauncher-client/CMakeLists.txt` (compile the system-browser fallback in alongside the embedded window)
- **Worktree:** `C:\Users\GALLERIA_USER\Desktop\argent-signin-wt` @ origin/main (59d4db6)
- **Build dir:** `emulator-dev/build-stage5-signin`

## Why

v0.1.0-alpha13 could sign in, v0.1.0-alpha14 cannot. The only functional sign-in
delta between the two is §120 (commit 6473579): the sign-in page moved from the
system browser into an app-owned WebView2 window. Measured on the dev machine
with a warm SSO profile the embedded flow completes end to end
(`acc-flow-a14repro1.out.txt`: redirect captured -> `oauth20_token.srf` 200 ->
`sisu.xboxlive.com/authorize` 200), so the regression is in what a *fresh*
profile / a real interactive sign-in sees inside that window.

## Defects fixed here

1. **User-Agent**: the WebView2 default UA has no `Edg/` token, and the
   Microsoft sign-in pages answer such a webview with a block page instead of
   the sign-in form. `ICoreWebView2Settings2::put_UserAgent` now presents a
   full Edge UA (Chrome major + Edg/ full runtime version) before the first
   Navigate.
2. **Moved-from fallback**: `show()` moved `starturl`/`endurlprefix` into the
   session state *before* the failure fallback, so the system-browser fallback
   received empty strings and opened a blank page. The URLs are now kept.
3. **No way out**: when the embedded window ended without a redirect the sign-in
   just stopped. Now the proven alpha13 system-browser flow takes over (asked
   first when the user closed the window themselves).
4. **Redirect capture only on `NavigationStarting`**: added the
   `LaunchingExternalUriScheme` handler (`ICoreWebView2_18`) and prefix handling
   in `NewWindowRequested`, all funnelling into one `captureRedirect()`.
5. **No OAuth-result guard**: any address containing the prefix was accepted;
   now `hasOAuthResult()` (code/error) is required, matching the browser flow.
6. **Diagnostics**: every top-level navigation and external-scheme launch is now
   logged, so a non-finishing sign-in can be diagnosed from the run log.

## UI

The alpha14 embedded sign-in window stays the sign-in UI. The system-browser
flow only appears as a fallback when the embedded window produced no redirect.

## Peers

Message sent to minecraft-emulator-ff (be28fd) with the findings; the draft in
the shared tree (untracked copy of the same file) was merged into this worktree.
