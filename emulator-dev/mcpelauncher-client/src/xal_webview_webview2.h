#pragma once

#include "xal_webview.h"

#include <string>

// Windows implementation of the XAL sign-in web view, hosted *inside* the app.
//
// The Win32 variant (xal_webview_win32.cpp) opens the system browser and asks
// the user to hand the final URL back through a helper dialog. That flow
// works, but it shows windows a normal APK never shows: an external browser
// tab, a protocol-handoff prompt and a paste dialog. This implementation
// instead embeds the Microsoft sign-in page with WebView2:
//
//   1. show() opens a plain Win32 window and hosts the WebView2 controller,
//   2. the sign-in page runs inside that window (one page, no browser),
//   3. when the guest's redirect address (endurlprefix) is about to load, the
//      navigation is cancelled, the address is captured and the window closes
//      by itself - exactly like the in-app browser of the Android APK.
//
// If the WebView2 runtime is not installed (it ships with Windows 11), the
// flow falls back to XalWebViewWindows (system browser + paste dialog), so
// sign-in keeps working everywhere.
class XalWebViewWebview2 : public XalWebView {
public:
    std::string show(std::string starturl, std::string endurlprefix) override;

    // True when the installed WebView2 runtime can host the sign-in page.
    static bool runtimeAvailable();
};
