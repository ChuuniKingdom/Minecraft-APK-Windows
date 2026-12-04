#include "xal_webview_factory.h"

#include <stdexcept>

// Priority order: QT → CLI → WIN32 (explicit option wins)
// This matches upstream behavior where explicit CMake option takes precedence

#if defined(XAL_WEBVIEW_USE_QT)
#include "xal_webview_qt.h"
std::unique_ptr<XalWebView> XalWebViewFactory::createXalWebView() {
    return std::unique_ptr<XalWebView>(new XalWebViewQt());
}
#elif defined(XAL_WEBVIEW_USE_CLI)
#include "xal_webview_cli.h"
std::unique_ptr<XalWebView> XalWebViewFactory::createXalWebView() {
    return std::unique_ptr<XalWebView>(new XalWebViewCli());
}
#elif defined(XAL_WEBVIEW_USE_WEBVIEW2)
// The embedded sign-in window (WebView2). This is the flow that looks like a
// normal APK: the Microsoft sign-in page runs inside an app-owned window and
// closes itself when the sign-in returns. When the WebView2 runtime is
// missing (or the controller cannot be created), show() falls back to the
// system-browser flow below on its own, so no extra selection logic is
// needed here.
#include "xal_webview_webview2.h"
std::unique_ptr<XalWebView> XalWebViewFactory::createXalWebView() {
    return std::unique_ptr<XalWebView>(new XalWebViewWebview2());
}
#elif defined(XAL_WEBVIEW_USE_WIN32)
// The Windows port has no embedded browser engine, so the sign-in flow runs
// in the system browser and the final URL is pasted back into a small dialog.
// (Superseded by the WebView2 variant above when the SDK is present.)
#include "xal_webview_win32.h"
std::unique_ptr<XalWebView> XalWebViewFactory::createXalWebView() {
    return std::unique_ptr<XalWebView>(new XalWebViewWindows());
}
#else
std::unique_ptr<XalWebView> XalWebViewFactory::createXalWebView() {
    throw std::runtime_error("No XalWebView implementation available");
}
#endif
