// Self test for the embedded XAL sign-in web view (WebView2) URL handling logic.
//
// The URL handling logic (which decides whether a captured address belongs to
// the sign-in flow and how it is normalised) is pure logic and is checked here.
// This test contains a local copy of the logic from xal_webview_webview2.cpp.
//
// Build and run (MSYS2 clang64):
//   clang++ -std=c++17 xal_webview_url_selftest.cpp -o xal_webview_url_selftest
//   ./xal_webview_url_selftest
//
// Expected output: XAL_WEBVIEW_SELFTEST_OK

#include <cstdio>
#include <string>
#include <cctype>

// --- Copied from xal_webview_webview2.cpp ---

// Trim leading whitespace and require the address to START with the prefix
// (like isRedirectAddress). This avoids accepting pages that merely mention
// the prefix in a query parameter (e.g. redirect_uri=...).
bool isAcceptableUrl(const std::string& url, const std::string& prefix) {
    if(url.empty()) {
        return false;
    }
    if(prefix.empty()) {
        return true;
    }
    size_t begin = 0;
    while(begin < url.size() && (unsigned char) url[begin] <= ' ') {
        begin++;
    }
    if(begin >= url.size()) {
        return false;
    }
    return url.compare(begin, prefix.size(), prefix) == 0;
}

// Cuts off anything in front of `prefix` (browsers and engines sometimes
// prepend warning text to an address) and trims surrounding whitespace.
std::string normalizeUrl(const std::string& url, const std::string& prefix) {
    size_t begin = 0;
    size_t end = url.size();
    while(begin < end && (unsigned char) url[begin] <= ' ') {
        begin++;
    }
    while(end > begin && (unsigned char) url[end - 1] <= ' ') {
        end--;
    }
    std::string trimmed = url.substr(begin, end - begin);
    size_t prefixPos = trimmed.find(prefix);
    if(prefixPos != std::string::npos && prefixPos > 0) {
        trimmed = trimmed.substr(prefixPos);
    }
    return trimmed;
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

const char* kPrefix = "ms-xal-0000000048183522://auth";

}  // namespace

int main() {
    // isAcceptableUrl: trim leading whitespace, then require START-WITH prefix
    check(!isAcceptableUrl("", kPrefix), "empty url is rejected");
    check(!isAcceptableUrl("https://example.com/", kPrefix), "foreign url is rejected");
    check(isAcceptableUrl(kPrefix, kPrefix), "exact prefix is accepted");
    check(isAcceptableUrl(std::string(kPrefix) + "/?code=abc&auth=xyz", kPrefix),
          "prefix with query is accepted");
    check(isAcceptableUrl(std::string(kPrefix) + "/", kPrefix),
          "prefix with trailing slash is accepted");
    check(isAcceptableUrl("  " + std::string(kPrefix) + "/?code=abc", kPrefix),
          "leading whitespace is trimmed and prefix is accepted");
    check(isAcceptableUrl("\t\n" + std::string(kPrefix), kPrefix),
          "leading tabs/newlines are trimmed and prefix is accepted");

    // §798 regression: URL that merely MENTIONS the prefix in query must be REJECTED
    check(!isAcceptableUrl("https://example.invalid/?x=" + std::string(kPrefix), kPrefix),
          "prefix mentioned in query parameter is rejected");
    check(!isAcceptableUrl("https://example.com/?redirect_uri=" + std::string(kPrefix), kPrefix),
          "prefix in redirect_uri query parameter is rejected");
    check(!isAcceptableUrl("some warning page " + std::string(kPrefix) + "?code=abc", kPrefix),
          "prefix behind other text (no leading whitespace) is rejected");

    // Different prefix must be rejected
    check(!isAcceptableUrl("ms-xal-9999999999999999://auth/?code=abc", kPrefix),
          "different prefix is rejected");
    // Prefix with extra character AFTER the prefix is accepted (it starts with prefix)
    check(isAcceptableUrl("ms-xal-0000000048183522://authx/?code=abc", kPrefix),
          "prefix with extra character after prefix is accepted");

    // Empty prefix accepts any url (for testing/fallback)
    check(isAcceptableUrl("https://example.com/", ""), "empty prefix accepts any url");
    // Note: isAcceptableUrl("", "") returns false because empty url check comes first
    check(!isAcceptableUrl("", ""), "empty url with empty prefix is rejected (empty url check first)");

    // normalizeUrl: trims whitespace, cuts off text before prefix if present
    check(normalizeUrl("  " + std::string(kPrefix) + "?code=abc\r\n", kPrefix) ==
                  std::string(kPrefix) + "?code=abc",
          "whitespace is trimmed");
    // Note: normalizeUrl only trims whitespace (chars <= ' '), not quotes.
    // Leading quote is removed because prefix is found after it and substr cuts from prefix.
    // Trailing quote remains because it's after the prefix.
    check(normalizeUrl("\"" + std::string(kPrefix) + "?code=abc\"", kPrefix) ==
                  std::string(kPrefix) + "?code=abc\"",
          "leading quote removed by prefix substr, trailing quote remains");
    check(normalizeUrl("warning " + std::string(kPrefix) + "?code=abc", kPrefix) ==
                  std::string(kPrefix) + "?code=abc",
          "text in front of the prefix is cut off");
    check(normalizeUrl(std::string(kPrefix) + "?code=abc", kPrefix) ==
                  std::string(kPrefix) + "?code=abc",
          "already clean url is left unchanged");
    check(normalizeUrl("https://example.com/", kPrefix) == "https://example.com/",
          "a url without the prefix is left alone");

    if(failures != 0) {
        printf("XAL_WEBVIEW_SELFTEST_FAILED (%d)\n", failures);
        return 1;
    }
    printf("XAL_WEBVIEW_SELFTEST_OK\n");
    return 0;
}