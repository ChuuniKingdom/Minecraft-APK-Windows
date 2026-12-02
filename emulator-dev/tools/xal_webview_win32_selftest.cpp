// Self test for the Windows XAL sign-in web view.
//
// The dialog itself can only be exercised with a real browser session, but
// the URL handling around it (which decides whether a pasted URL belongs to
// the sign-in flow and how it is normalised) is pure logic and is checked
// here.
//
// Build and run (MSYS2 clang64):
//   clang++ -std=c++17 -I ../mcpelauncher-client/src \
//           xal_webview_win32_selftest.cpp \
//           ../mcpelauncher-client/src/xal_webview_win32.cpp -o xal_webview_selftest
//   ./xal_webview_selftest
//
// Expected output: XAL_WEBVIEW_SELFTEST_OK

#include "../mcpelauncher-client/src/xal_webview_win32.h"

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if(condition) {
        printf("ok   - %s\n", what);
    } else {
        printf("FAIL - %s\n", what);
        failures++;
    }
}

const char* kPrefix = "https://login.live.com/oauth20_desktop.srf";

}  // namespace

int main() {
    check(!XalWebViewWindows::isAcceptableUrl("", kPrefix), "empty url is rejected");
    check(!XalWebViewWindows::isAcceptableUrl("https://example.com/", kPrefix), "foreign url is rejected");
    check(XalWebViewWindows::isAcceptableUrl(kPrefix, kPrefix), "exact prefix is accepted");
    check(XalWebViewWindows::isAcceptableUrl(std::string(kPrefix) + "?code=abc&auth=xyz", kPrefix),
          "prefix with query is accepted");
    check(XalWebViewWindows::isAcceptableUrl("some warning page " + std::string(kPrefix) + "?code=abc", kPrefix),
          "prefix behind other text is accepted (upstream Qt behaviour)");
    check(XalWebViewWindows::isAcceptableUrl("https://example.com/", ""), "empty prefix accepts any url");

    check(XalWebViewWindows::normalizeUrl("  " + std::string(kPrefix) + "?code=abc\r\n", kPrefix) ==
                  std::string(kPrefix) + "?code=abc",
          "whitespace is trimmed");
    check(XalWebViewWindows::normalizeUrl("\"" + std::string(kPrefix) + "?code=abc\"", kPrefix) ==
                  std::string(kPrefix) + "?code=abc",
          "quotes are removed");
    check(XalWebViewWindows::normalizeUrl("warning " + std::string(kPrefix) + "?code=abc", kPrefix) ==
                  std::string(kPrefix) + "?code=abc",
          "text in front of the prefix is cut off");
    check(XalWebViewWindows::normalizeUrl("https://example.com/", kPrefix) == "https://example.com/",
          "a url without the prefix is left alone");

    if(failures != 0) {
        printf("XAL_WEBVIEW_SELFTEST_FAILED (%d)\n", failures);
        return 1;
    }
    printf("XAL_WEBVIEW_SELFTEST_OK\n");
    return 0;
}
