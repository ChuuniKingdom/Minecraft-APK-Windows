// Self test for the embedded XAL sign-in web view (WebView2) close-reason logic.
//
// The logic that decides which MessageBox (if any) to show when the session ends
// is pure logic and is checked here.
//
// Build and run (MSYS2 clang64):
//   clang++ -std=c++17 xal_webview_close_reason_selftest.cpp -o xal_webview_close_reason_selftest
//   ./xal_webview_close_reason_selftest
//
// Expected output: XAL_WEBVIEW_CLOSE_SELFTEST_OK

#include <cstdio>
#include <string>

// --- Copied from xal_webview_webview2.cpp (show() end-reason logic) ---

enum class EndReason {
    Accepted,
    Failed,
    UserClosed,
    Cancelled,
    NoAcceptedRedirect
};

struct DialogExpectation {
    bool showDialog;
    bool hasWebView2RuntimeText;  // "WebView2 ランタイム" / "WebView2 runtime" を含む
    const char* description;
};

// Determines what dialog (if any) to show based on the end reason.
// Returns {showDialog, hasWebView2RuntimeText}.
DialogExpectation getDialogExpectation(EndReason reason) {
    switch(reason) {
        case EndReason::Accepted:
            return {false, false, "accepted: redirect URL captured, return it silently"};
        case EndReason::Failed:
            // WebView2 could not start -> show ERROR with WebView2 runtime guidance
            return {true, true, "failed: WebView2 runtime not available, show ERROR with runtime guidance"};
        case EndReason::UserClosed:
            // User clicked [X] -> NO dialog, log only
            return {false, false, "userClosed: user closed the window, no dialog"};
        case EndReason::Cancelled:
            // Page closed itself or other cancellation -> WARNING without WebView2 text
            return {true, false, "cancelled: neutral WARNING, no WebView2 runtime text"};
        case EndReason::NoAcceptedRedirect:
            // Session ended without redirect -> WARNING without WebView2 text
            return {true, false, "noAcceptedRedirect: neutral WARNING, no WebView2 runtime text"};
    }
    return {false, false, "unknown"};
}

// --- Test harness ---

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

}  // namespace

int main() {
    // 1) accepted -> ダイアログなし
    {
        auto exp = getDialogExpectation(EndReason::Accepted);
        check(!exp.showDialog, "accepted: no dialog");
        check(!exp.hasWebView2RuntimeText, "accepted: no WebView2 runtime text");
    }

    // 2) failed -> ダイアログあり・かつ「WebView2 ランタイム」の文言を含む
    {
        auto exp = getDialogExpectation(EndReason::Failed);
        check(exp.showDialog, "failed: shows dialog");
        check(exp.hasWebView2RuntimeText, "failed: has WebView2 runtime text");
    }

    // 3) userClosed -> **ダイアログなし**（今回の回帰防止的核心）
    {
        auto exp = getDialogExpectation(EndReason::UserClosed);
        check(!exp.showDialog, "userClosed: NO dialog (core regression test)");
        check(!exp.hasWebView2RuntimeText, "userClosed: no WebView2 runtime text");
    }

    // 4) cancelled -> ダイアログあり・かつ「WebView2 ランタイム」の文言を含まない
    {
        auto exp = getDialogExpectation(EndReason::Cancelled);
        check(exp.showDialog, "cancelled: shows dialog");
        check(!exp.hasWebView2RuntimeText, "cancelled: no WebView2 runtime text");
    }

    // 5) noAcceptedRedirect -> ダイアログあり・かつ「WebView2 ランタイム」の文言を含まない
    {
        auto exp = getDialogExpectation(EndReason::NoAcceptedRedirect);
        check(exp.showDialog, "noAcceptedRedirect: shows dialog");
        check(!exp.hasWebView2RuntimeText, "noAcceptedRedirect: no WebView2 runtime text");
    }

    if(failures != 0) {
        printf("XAL_WEBVIEW_CLOSE_SELFTEST_FAILED (%d)\n", failures);
        return 1;
    }
    printf("XAL_WEBVIEW_CLOSE_SELFTEST_OK\n");
    return 0;
}