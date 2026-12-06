#include "xal_webview_factory.h"

#include <stdexcept>

// Priority order: QT → CLI → WEBVIEW2 (explicit option wins)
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
// closes itself when the sign-in returns. The WebView2 runtime is required.
#include "xal_webview_webview2.h"
std::unique_ptr<XalWebView> XalWebViewFactory::createXalWebView() {
    return std::unique_ptr<XalWebView>(new XalWebViewWebview2());
}
#else
std::unique_ptr<XalWebView> XalWebViewFactory::createXalWebView() {
    throw std::runtime_error("No XalWebView implementation available");
}
#endif
