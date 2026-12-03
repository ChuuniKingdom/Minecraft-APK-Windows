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
#elif defined(XAL_WEBVIEW_USE_WIN32)
// The Windows port has no embedded browser engine, so the sign-in flow runs
// in the system browser and the final URL is pasted back into a small dialog.
#include "xal_webview_win32.h"
std::unique_ptr<XalWebView> XalWebViewFactory::createXalWebView() {
    return std::unique_ptr<XalWebView>(new XalWebViewWindows());
}
#else
std::unique_ptr<XalWebView> XalWebViewFactory::createXalWebView() {
    throw std::runtime_error("No XalWebView implementation available");
}
#endif
