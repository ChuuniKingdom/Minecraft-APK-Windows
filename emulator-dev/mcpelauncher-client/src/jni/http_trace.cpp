// ARGENT 2026-12-08 (issue #40 refactor): opt-in HTTP tracing support.
// Moved here from lib_http_client.cpp; behaviour is unchanged.  See
// http_trace.h for the rationale of each helper.

#include "http_trace.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace httptrace {

const std::string &HttpTraceFilter() {
    static const std::string filter = []() -> std::string {
        const char *v = getenv("MCPELAUNCHER_HTTP_TRACE");
        if (!v) return std::string();
        std::string s(v);
        if (s.empty()) return std::string();
        if (s == "1" || s == "true" || s == "on" || s == "all" || s == "*") return "*";
        return s;
    }();
    return filter;
}

bool HttpTraceMatches(const std::string &url) {
    const std::string &f = HttpTraceFilter();
    if (f.empty()) return false;
    if (f == "*") return true;
    return url.find(f) != std::string::npos;
}

bool HttpTraceEnabled() {
    return !HttpTraceFilter().empty();
}

bool IsSensitiveRequestHeader(const std::string &name) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return (char) tolower(c); });
    return lower == "authorization" || lower == "x-xbl-auth" ||
           lower.find("token") != std::string::npos;
}

bool HttpTraceRawBody() {
    const char *v = getenv("MCPELAUNCHER_HTTP_TRACE_RAW");
    if (!v) return false;
    std::string s(v);
    return !s.empty() && s != "0" && s != "false" && s != "off";
}

bool IsSecretJsonField(const std::string &name) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return (char) tolower(c); });
    // "TokenType" says which OAuth flow is used (code / JWT), it is not a
    // secret - and it is one of the fields the 403 hunt reads.
    if (lower == "tokentype" || lower == "token_type") return false;
    return lower.find("token") != std::string::npos ||
           lower.find("password") != std::string::npos ||
           lower.find("secret") != std::string::npos ||
           lower.find("authorization") != std::string::npos;
}

std::string MaskSecretJsonFields(const std::string &body) {
    std::string out;
    out.reserve(body.size());
    const size_t n = body.size();
    size_t i = 0;
    while (i < n) {
        if (body[i] != '"') {
            out += body[i];
            i++;
            continue;
        }
        // read one quoted token
        size_t j = i + 1;
        while (j < n && body[j] != '"') {
            if (body[j] == '\\' && j + 1 < n) j++;
            j++;
        }
        if (j >= n) {
            out.append(body, i, n - i);
            break;
        }
        std::string token = body.substr(i + 1, j - i - 1);
        size_t k = j + 1;
        while (k < n && (body[k] == ' ' || body[k] == '\t')) k++;
        if (k < n && body[k] == ':' && IsSecretJsonField(token)) {
            size_t m = k + 1;
            while (m < n && (body[m] == ' ' || body[m] == '\t')) m++;
            if (m < n && body[m] == '"') {
                size_t e = m + 1;
                while (e < n && body[e] != '"') {
                    if (body[e] == '\\' && e + 1 < n) e++;
                    e++;
                }
                if (e < n) {
                    out.append(body, i, j - i + 1);      // the field name
                    out.append(body, j + 1, m - j - 1);  // ':' and spaces
                    out += '"';
                    out += "<redacted, " + std::to_string(e - m - 1) + " chars>";
                    out += '"';
                    i = e + 1;
                    continue;
                }
            }
        }
        out.append(body, i, j - i + 1);
        i = j + 1;
    }
    return out;
}

bool IsSecretFormField(const std::string &name) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return (char) tolower(c); });
    return lower == "code" || lower == "code_verifier" ||
           lower == "code_challenge" || lower == "assertion" ||
           lower.find("token") != std::string::npos ||
           lower.find("password") != std::string::npos ||
           lower.find("secret") != std::string::npos;
}

std::string MaskSecretFormFields(const std::string &body) {
    std::string out;
    out.reserve(body.size());
    const size_t n = body.size();
    size_t i = 0;
    while (i < n) {
        size_t amp = body.find('&', i);
        if (amp == std::string::npos) amp = n;
        size_t eq = body.find('=', i);
        if (eq != std::string::npos && eq < amp) {
            std::string key = body.substr(i, eq - i);
            if (IsSecretFormField(key)) {
                out.append(body, i, eq - i + 1);  // key=
                out += "<redacted, " + std::to_string(amp - eq - 1) + " chars>";
                if (amp < n) out += '&';
                i = amp + 1;
                continue;
            }
        }
        out.append(body, i, amp - i);
        if (amp < n) out += '&';
        i = amp + 1;
    }
    return out;
}

std::string EscapeForLog(const std::vector<char> &buf, size_t limit) {
    std::string out;
    out.reserve(std::min(buf.size(), limit) + 16);
    size_t n = 0;
    for (char c : buf) {
        if (n >= limit) { out += "...(truncated)"; break; }
        unsigned char u = (unsigned char) c;
        switch (u) {
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (u >= 0x20 && u < 0x7f) {
                    out += (char) u;
                } else {
                    char tmp[8];
                    snprintf(tmp, sizeof(tmp), "\\x%02x", u);
                    out += tmp;
                }
        }
        n++;
    }
    return out;
}

}  // namespace httptrace
