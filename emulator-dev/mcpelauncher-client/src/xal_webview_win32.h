#pragma once

#include "xal_webview.h"

#include <string>

// Windows implementation of the XAL sign-in web view.
//
// The upstream Linux port embeds a Qt web view and reads the final URL out of
// the browser engine. Windows has no such engine in this port, so this class
// drives the *system* browser instead:
//
//   1. the sign-in URL is opened with the default browser (ShellExecute),
//   2. a small dialog asks the user to copy the final URL out of the browser
//      address bar and paste it back (the clipboard is polled, so a plain
//      Ctrl+C in the browser is enough),
//   3. the URL is validated against the expected prefix and returned.
//
// The dialog is a plain Win32 window created at runtime (no resource file and
// no extra dependency), so it can be used from any thread and does not need a
// message queue of its own - show() runs a local message loop.
class XalWebViewWindows : public XalWebView {
public:
    std::string show(std::string starturl, std::string endurlprefix) override;

    // True when `url` can be accepted for a flow that ends at `prefix`.
    // The upstream Qt implementation is lenient and searches for the prefix
    // anywhere in the string, because browsers sometimes prepend a warning
    // page or a redirect notice; the same rule is used here.
    static bool isAcceptableUrl(const std::string& url, const std::string& prefix);

    // Removes whitespace and quoting from a pasted URL and cuts off anything
    // in front of `prefix`, so that the result starts with the prefix (some
    // callers require that).
    static std::string normalizeUrl(const std::string& url, const std::string& prefix);

    // Opens `url` with the default browser. Returns false when the shell
    // refuses to open it.
    static bool openInDefaultBrowser(const std::string& url);

    // Deliver a custom-scheme redirect to the active sign-in dialog. The URL
    // is accepted only while a flow is active and only when it matches that
    // flow's expected redirect prefix. This can be called from the launcher
    // instance handling a browser protocol callback.
    static bool submitRedirectUrl(const std::string& url);
};
