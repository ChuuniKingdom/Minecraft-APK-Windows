#include <iostream>
#include <string>
#include <vector>

// Copied from xal_webview_win32.cpp for self-test
namespace {

std::string normalizeUrl(const std::string& input, const std::string& prefix) {
    std::string s = input;
    // Trim leading/trailing whitespace
    auto start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    auto end = s.find_last_not_of(" \t\r\n");
    s = s.substr(start, end - start + 1);
    // Trim surrounding quotes
    if (s.size() >= 2 && ((s.front() == '"' && s.back() == '"') || (s.front() == '\'' && s.back() == '\''))) {
        s = s.substr(1, s.size() - 2);
    }
    // Find the prefix
    size_t pos = s.find(prefix);
    if (pos != std::string::npos) {
        s = s.substr(pos);
    }
    return s;
}

struct TestCase {
    std::string input;
    std::string prefix;
    std::string expected;
    std::string description;
};

bool runTest(const TestCase& tc) {
    std::string result = normalizeUrl(tc.input, tc.prefix);
    bool passed = (result == tc.expected);
    std::cout << (passed ? "[PASS]" : "[FAIL]") << " " << tc.description << "\n";
    if (!passed) {
        std::cout << "  Input:    \"" << tc.input << "\"\n";
        std::cout << "  Prefix:   \"" << tc.prefix << "\"\n";
        std::cout << "  Expected: \"" << tc.expected << "\"\n";
        std::cout << "  Got:      \"" << result << "\"\n";
    }
    return passed;
}

} // namespace

int main() {
    std::vector<TestCase> tests = {
        // Basic cases
        {"https://login.live.com/oauth20_desktop.srf?code=abc", "https://login.live.com/oauth20_desktop.srf",
         "https://login.live.com/oauth20_desktop.srf?code=abc", "Basic URL with prefix"},

        {"  https://login.live.com/oauth20_desktop.srf?code=abc  ", "https://login.live.com/oauth20_desktop.srf",
         "https://login.live.com/oauth20_desktop.srf?code=abc", "Whitespace trimming"},

        {"\"https://login.live.com/oauth20_desktop.srf?code=abc\"", "https://login.live.com/oauth20_desktop.srf",
         "https://login.live.com/oauth20_desktop.srf?code=abc", "Double quotes trimming"},

        {"'https://login.live.com/oauth20_desktop.srf?code=abc'", "https://login.live.com/oauth20_desktop.srf",
         "https://login.live.com/oauth20_desktop.srf?code=abc", "Single quotes trimming"},

        // Prefix not at start
        {"some text https://login.live.com/oauth20_desktop.srf?code=abc more text", "https://login.live.com/oauth20_desktop.srf",
         "https://login.live.com/oauth20_desktop.srf?code=abc more text", "Prefix in middle of text"},

        // Empty/no match
        {"", "https://login.live.com/oauth20_desktop.srf", "", "Empty input"},
        {"https://example.com", "https://login.live.com/oauth20_desktop.srf", "https://example.com", "No prefix match"},

        // Different prefix
        {"https://login.microsoftonline.com/abc", "https://login.microsoftonline.com/",
         "https://login.microsoftonline.com/abc", "Different prefix"},

        // Complex URL
        {"https://login.live.com/oauth20_desktop.srf?code=abc123&lc=1033&uaid=xxx", "https://login.live.com/oauth20_desktop.srf",
         "https://login.live.com/oauth20_desktop.srf?code=abc123&lc=1033&uaid=xxx", "Complex URL with multiple params"},

        // Tab/newline handling
        {"\t\nhttps://login.live.com/oauth20_desktop.srf?x=1\r\n", "https://login.live.com/oauth20_desktop.srf",
         "https://login.live.com/oauth20_desktop.srf?x=1", "Tabs and newlines"},
    };

    int passed = 0;
    int failed = 0;

    std::cout << "Running XalWebView Windows normalizeUrl self-tests...\n\n";

    for (const auto& tc : tests) {
        if (runTest(tc)) {
            passed++;
        } else {
            failed++;
        }
    }

    std::cout << "\nResults: " << passed << " passed, " << failed << " failed\n";

    if (failed == 0) {
        std::cout << "XAL_WEBVIEW_SELFTEST_OK\n";
        return 0;
    } else {
        return 1;
    }
}
