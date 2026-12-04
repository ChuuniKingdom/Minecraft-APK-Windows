#include "lib_http_client.h"
#include "../util.h"
#include "rst_timestamp.h"
#include <log.h>
#include <curl/curl.h>
#include <thread>
#include <mutex>
#include <cstdlib>
#include <algorithm>
#include <cctype>
#include <ctime>

// ---------------------------------------------------------------------------
// ARGENT 2026-12-03 (issue #30): opt-in HTTP response tracing.
// The XBL sign-in chain answers 403 on the sisu endpoint and the payload is
// the only thing that tells us *why* the chain stops. The guest owns the
// response body, so the host has to peek at it before it is handed over.
// Disabled unless MCPELAUNCHER_HTTP_TRACE=1 - the flag is read once and the
// capture buffer is bounded, so a normal run pays nothing.
// ---------------------------------------------------------------------------
static const size_t HTTP_TRACE_CAPTURE_LIMIT = 4096;
static const size_t HTTP_TRACE_PRINT_LIMIT = 2048;

// The filter value is:
//   ""  -> tracing disabled
//   "*" -> trace every URL (MCPELAUNCHER_HTTP_TRACE=1 / true / on / all / *)
//   other -> trace only URLs containing that substring
//   (e.g. MCPELAUNCHER_HTTP_TRACE=sisu). A full run makes ~660 requests in a
//   minute, so a targeted filter keeps the log readable when hunting one
//   endpoint's 403 body.
static const std::string &HttpTraceFilter() {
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

static bool HttpTraceMatches(const std::string &url) {
    const std::string &f = HttpTraceFilter();
    if (f.empty()) return false;
    if (f == "*") return true;
    return url.find(f) != std::string::npos;
}

// Tracing is on as soon as the flag is set at all; the *print* side still
// filters by URL. Capturing while the flag is set keeps the request body
// even if the guest sets the URL after the body.
static bool HttpTraceEnabled() {
    return !HttpTraceFilter().empty();
}

// ARGENT 2026-12-03: the request headers are as much a part of the evidence
// as the body - the sisu answer is a bare 403 and the contract/auth headers
// decide whether it is accepted.  A user token must never be printed, so the
// value of such a header is replaced by its length (empty vs. present stays
// visible, which is what the 403 hunt needs).
// (the redaction rule is the one the parallel fd session wrote in the shared
// tree - same lane, so the behaviour is kept identical)
static bool IsSensitiveRequestHeader(const std::string &name) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return (char) tolower(c); });
    return lower == "authorization" || lower == "x-xbl-auth" ||
           lower.find("token") != std::string::npos;
}

// ARGENT 2026-12-03: the captured bodies contain live tokens - the sisu
// request carries the device token JWT and the device.auth answer carries
// the token itself.  The trace output is meant to be pasted into reports, so
// the *value* of a secret-looking field is replaced by its length (the field
// name stays visible, which is what the 403 hunt needs).
// Set MCPELAUNCHER_HTTP_TRACE_RAW=1 to print the bodies unmasked - local
// debugging only, never paste that output anywhere.
static bool HttpTraceRawBody() {
    const char *v = getenv("MCPELAUNCHER_HTTP_TRACE_RAW");
    if (!v) return false;
    std::string s(v);
    return !s.empty() && s != "0" && s != "false" && s != "off";
}

static bool IsSecretJsonField(const std::string &name) {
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

// Masks the value of a "name": "value" pair whose name looks secret.  The
// scan is a plain JSON string walk - no parser needed and no dependency on
// the field order.
static std::string MaskSecretJsonFields(const std::string &body) {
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

// ARGENT 2026-12-03: the OAuth token exchange posts
// application/x-www-form-urlencoded (code=...&code_verifier=...), which the
// JSON masker above does not see - the PKCE code_verifier would land in the
// trace in plain text.  Same redaction rule as JSON: keep the field name,
// replace the value by its length.
static bool IsSecretFormField(const std::string &name) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return (char) tolower(c); });
    return lower == "code" || lower == "code_verifier" ||
           lower == "code_challenge" || lower == "assertion" ||
           lower.find("token") != std::string::npos ||
           lower.find("password") != std::string::npos ||
           lower.find("secret") != std::string::npos;
}

// Masks the value of a name=value pair whose name looks secret.  Only
// touches '&'-separated segments with a plain '=' - JSON bodies use ':' and
// are left to MaskSecretJsonFields.
static std::string MaskSecretFormFields(const std::string &body) {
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

// One-line, printable rendering of a binary body (JSON error payloads are
// ASCII, but a body may also be gzip/brotli - keep it safe).
static std::string EscapeForLog(const std::vector<char> &buf, size_t limit) {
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

using namespace std::placeholders;

// ---------------------------------------------------------------------------
// ARGENT 2026-12-03: the XBL "Signature" request header carries the RST
// (request signature token) proof-of-possession stamp of the signed request:
//
//   00 00 00 01 | 8 byte Windows FILETIME (big endian) | 64 byte ECDSA sig
//
// The service compares that stamp with its own clock.  A stamp that is hours
// off is rejected, and the guest only sees "403 x-err 2148916277" - which is
// how the sign-in chain was stuck for hours (the emulated device calendar used
// local time where UTC was required, so the stamp was 9 hours in the past).
//
// Decoding the stamp in the request path turns that class of bug into a
// visible warning instead of a silent 403.  It costs nothing when the header
// is absent and the warning is printed even when the HTTP trace is off, so a
// regression cannot hide behind a missing trace flag.
//
// The decoding itself lives in rst_timestamp.h so that it can be checked
// without running the emulator (tools/rst_timestamp_check.cpp).
// ---------------------------------------------------------------------------
static void CheckRstTimestamp(const std::string &name, const std::string &value) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return (char) tolower(c); });
    if (lower != "signature") return;

    unsigned long long filetime = 0;
    if (!rst::decodeFiletime(value, &filetime)) return;

    long long skewSec = rst::skewSeconds(filetime, (long long) time(nullptr));

    time_t signedTime = (time_t) ((filetime - rst::kFiletimeEpoch) / 10000000ULL);
    struct tm utc = {};
#if defined(_WIN32)
    // MSVC and mingw-w64 both provide gmtime_s with the MSVC argument order.
    if (gmtime_s(&utc, &signedTime) != 0) return;
#else
    if (!gmtime_r(&signedTime, &utc)) return;
#endif
    char stamp[32] = {};
    strftime(stamp, sizeof(stamp), "%Y-%m-%dT%H:%M:%SZ", &utc);

    if (skewSec > rst::kMaxSkewSeconds || skewSec < -rst::kMaxSkewSeconds) {
        Log::warn("HttpClient", "RST timestamp %s is %+lld s away from the host clock - the "
                  "proof-of-possession check of this request will fail", stamp, skewSec);
    } else if (HttpTraceEnabled()) {
        Log::info("HttpTrace", "RST timestamp %s (skew %+lld s)", stamp, skewSec);
    }
}

bool slist_contains(struct curl_slist *list, const char *str) {
    struct curl_slist *current = list;
    while (current != nullptr) {
        if (strcasecmp(current->data, str) == 0) {
            return true;
        }
        current = current->next;
    }
    return false;
}

HttpClientRequest::HttpClientRequest() {
    // libcurl's global state has to exist before the first easy handle is
    // created.  curl_easy_init() would do this lazily, but only the first
    // request would pay for it and the call is not thread safe, so it is done
    // once here under a lock.
    static std::once_flag curlInitFlag;
    std::call_once(curlInitFlag, []() { curl_global_init(CURL_GLOBAL_DEFAULT); });

    curl = curl_easy_init();
    // Without a timeout a request that never completes - a server that accepts
    // the connection but never answers, a proxy that stalls - blocks the
    // worker thread forever, and the guest then waits for a callback that
    // cannot arrive.  The Xbox Live bootstrap is the first thing that talks to
    // the network, so a hang here stops the sign-in with no error at all.
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    // TLS trust.  The shipped libcurl is the MSYS2 OpenSSL build: it cannot
    // use the Windows certificate store, and the CA path it falls back to is
    // not a file that exists in the release layout - the request then fails
    // with CURLE_SSL_CACERT_BADFILE (77) "Problem with the SSL CA cert (path?
    // access rights?)" before a single byte is exchanged.  Measured 2026-12-03
    // in the release directory: 50 of 50 https requests failed that way.
    // Point libcurl at the CA bundle that ships next to the executable.
    static std::once_flag caBundleLogFlag;
    std::string caBundle = FindCaBundlePath();
    if(!caBundle.empty()) {
        curl_easy_setopt(curl, CURLOPT_CAINFO, caBundle.c_str());
    }
    std::call_once(caBundleLogFlag, [&caBundle]() {
        if(caBundle.empty()) {
            Log::error("HttpClient", "TLS trust: no CA bundle found - https requests will fail with "
                                      "CURLE_SSL_CACERT_BADFILE (77).  Put cacert.pem next to the "
                                      "executable or set MCPELAUNCHER_CA_BUNDLE.");
        } else {
            Log::info("HttpClient", "TLS trust: CA bundle = %s", caBundle.c_str());
        }
    });

    curl_easy_setopt(curl, CURLOPT_WRITEDATA, this);
    // Fallback if neither setHttpMethodAndBody or setHttpMethodAndBody2 has been called
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, HttpClientRequest::write_callback_wrapper_old);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, this);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, HttpClientRequest::header_callback_wrapper);
}

// Overload required by the guest's libHttpClient.Android.so:
//   GetMethodID("com/xbox/httpclient/HttpClientRequest", "<init>", "(Landroid/content/Context;)V")
HttpClientRequest::HttpClientRequest(std::shared_ptr<Context> context) : HttpClientRequest() {
    Log::trace("HttpClient", "HttpClientRequest constructed with Context");
}

HttpClientRequest::~HttpClientRequest() {
    curl_slist_free_all(header);
    curl_easy_cleanup(curl);
}

FakeJni::JBoolean HttpClientRequest::isNetworkAvailable(std::shared_ptr<Context> context) {
    Log::trace("HttpClient", "isNetworkAvailable called");
    return true;
}

std::shared_ptr<HttpClientRequest> HttpClientRequest::createClientRequest() {
    Log::trace("HttpClient", "createClientRequest called");
    return std::make_shared<HttpClientRequest>();
}

void NetworkObserver::Initialize(std::shared_ptr<Context> context) {
    Log::trace("HttpClient", "NetworkObserver.Initialize called");
}

void NetworkObserver::Cleanup(std::shared_ptr<Context> context) {
    Log::trace("HttpClient", "NetworkObserver.Cleanup called");
}

void HttpClientRequest::setHttpUrl(std::shared_ptr<FakeJni::JString> url) {
    // NOTE: kept unconditional on purpose - release builds are built with NDEBUG, which used to
    // silence the whole fake HTTP client and make it impossible to tell whether the guest
    // ever enters the HTTP path.
    // ARGENT atfix13: the guest may pass a null url, and CURLOPT_URL does not copy
    // the string - keep it in a member so the pointer stays valid until perform.
    urlStr = url ? url->asStdString() : std::string();
    Log::trace("HttpClient", "URL: %s", urlStr.c_str());
    curl_easy_setopt(curl, CURLOPT_URL, urlStr.c_str());
}

void HttpClientRequest::setHttpMethodAndBody(std::shared_ptr<FakeJni::JString> method,
                                             std::shared_ptr<FakeJni::JString> contentType,
                                             std::shared_ptr<FakeJni::JByteArray> body) {
    this->method = method ? method->asStdString() : std::string();
    if (this->method == "GET") {
        curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
    } else if (this->method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
    } else if (this->method == "HEAD") {
        curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    } else {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, this->method.c_str());
    }
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, HttpClientRequest::write_callback_wrapper_old);
    this->body = body ? std::vector<char>((char *)body->getArray(), (char *)body->getArray() + body->getSize()) : std::vector<char>{};
    if(this->body.size()) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, this->body.data());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, this->body.size());
    }
    // ARGENT 2026-12-03 (peer 3f request): keep the request body (bounded)
    // so a 403 answer can be attributed to a missing / malformed ticket -
    // the response body alone does not say which one is wrong.
    if (HttpTraceEnabled()) {
        traceReqBodyTotal = this->body.size();
        size_t n = std::min(this->body.size(), HTTP_TRACE_CAPTURE_LIMIT);
        traceReqBody.assign(this->body.begin(), this->body.begin() + n);
    }
    auto conttype = contentType ? contentType->asStdString() : std::string();
    if(conttype.length() && !slist_contains(header, ("Content-Type: " + conttype).c_str())) {
        header = curl_slist_append(header, ("Content-Type: " + conttype).c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, header);
        TraceReqHeader("Content-Type: " + conttype);
    }
}

void HttpClientRequest::setHttpMethodAndBody2(std::shared_ptr<FakeJni::JString> method, FakeJni::JLong callHandle, std::shared_ptr<FakeJni::JString> contentType, FakeJni::JLong contentLength) {
    this->method = method ? method->asStdString() : std::string();
    if (this->method == "GET") {
        curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
    } else if (this->method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
    } else if (this->method == "PUT") {
        curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);
    } else if (this->method == "HEAD") {
        curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    } else {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, this->method.c_str());
    }
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, HttpClientRequest::write_callback_wrapper);

    if(contentLength > 0) {
        this->inputStream = std::make_shared<NativeInputStream>(callHandle);
        // ARGENT 2026-12-03: the read data is the request itself now, so the
        // streamed body can be captured for the trace (the old free callback
        // only ever saw the stream).
        curl_easy_setopt(curl, CURLOPT_READFUNCTION, HttpClientRequest::read_callback_wrapper);
        curl_easy_setopt(curl, CURLOPT_READDATA, this);
        if (this->method == "POST") {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t) contentLength);
        } else if (this->method == "PUT") {
            curl_easy_setopt(curl, CURLOPT_INFILESIZE_LARGE, (curl_off_t) contentLength);
        }
        Log::trace("HttpClient", "setHttpMethodAndBody2 called, sent request");
    } else {
        if (this->method == "POST") {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, "");
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, 0);
        }
        Log::trace("HttpClient", "setHttpMethodAndBody2 called, method: %s", this->method.c_str());
    }
    header = curl_slist_append(header, ("Content-Length: " + std::to_string(contentLength)).c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, header);
    TraceReqHeader("Content-Length: " + std::to_string(contentLength));
    auto conttype = contentType ? contentType->asStdString() : std::string();
    if(conttype.length() && !slist_contains(header, ("Content-Type: " + conttype).c_str())) {
        header = curl_slist_append(header, ("Content-Type: " + conttype).c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, header);
        TraceReqHeader("Content-Type: " + conttype);
    }
}

void HttpClientRequest::setHttpHeader(std::shared_ptr<FakeJni::JString> name, std::shared_ptr<FakeJni::JString> value) {
    // ARGENT atfix13: the guest's libHttpClient.Android.so passes a null value
    // for some headers (observed as AV at setHttpHeader+0x3f reading [null+0x50]).
    std::string n = name ? name->asStdString() : std::string();
    std::string v = value ? value->asStdString() : std::string();
    Log::trace("HttpClient", "setHttpHeader called, name: %s, value: %s", n.c_str(), v.c_str());
    std::string line = n + ": " + v;
    header = curl_slist_append(header, line.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, header);
    TraceReqHeader(line);
    CheckRstTimestamp(n, v);
}

void HttpClientRequest::doRequestAsync(FakeJni::JLong sourceCall) {
    call_handle = sourceCall;
    FakeJni::LocalFrame frame;
    auto&& jvm = &frame.getJniEnv().getVM();
    // ARGENT 2026-12-04 (issue #40): the worker thread now holds a STRONG
    // reference for its whole body, including the guest callback dispatch.
    //
    // The old code captured weak_from_this() and did `me.lock()` at the top of
    // the worker, so the perform itself was safe - that strong reference kept
    // the object alive across curl_easy_perform. The defect was one line
    // later: `anotherme = nullptr;` released the last host-side reference
    // *before* the guest callback was dispatched, and the only remaining
    // protection was `if (me.expired())`, a non-atomic check-then-use. Between
    // that check and the raw-`this` uses that follow - getClass(), the member
    // reads, and `method->invoke(env, this, ...)` - the guest thread could
    // drop its own reference. ~HttpClientRequest() then ran
    // curl_slist_free_all()/curl_easy_cleanup() while the worker was still
    // reading those members, and the callback was handed a dangling jobject.
    // That is the field crash of issue #40: EXCEPTION_ACCESS_VIOLATION, read
    // at [null+0xe1], rip inside the client exe, ~4.5 min into a signed-in
    // session with an achievements poll in flight (2026-12-04 20:33 JST).
    //
    // Holding the reference for the whole worker also restores the platform
    // contract: on Android the JVM keeps the Java request object alive until
    // the callback fires, so the guest may rely on OnRequestCompleted /
    // OnRequestFailed arriving for every request it started. The destructor
    // now waits (via the refcount) until the worker thread is done, and
    // curl_easy_cleanup then runs on the thread that used the handle.
    auto base = this->shared_from_this();
    // jnivm's own idiom (jnitypes.h UnpackJObject): the aliasing constructor
    // keeps the control block of the base shared_ptr alive while the pointer
    // points at the derived type.
    auto self = std::shared_ptr<HttpClientRequest>(
            base, dynamic_cast<HttpClientRequest *>(base.get()));
    std::thread([self, jvm, sourceCall]() {
        FakeJni::JniEnvContext ctx(*jvm);
        try {
            Log::info("HttpClient", "perform start: %s", self->urlStr.c_str());
            auto ret = curl_easy_perform(self->curl);
            long response_code;
            curl_easy_getinfo(self->curl, CURLINFO_RESPONSE_CODE, &response_code);
            Log::info("HttpClient", "perform done: %s ret=%d (%s) code=%ld", self->urlStr.c_str(), (int)ret,
                      curl_easy_strerror(ret), response_code);
            if (HttpTraceMatches(self->urlStr)) {
                Log::info("HttpTrace", "code=%ld method=%s url=%s body=%zu bytes",
                          response_code, self->method.c_str(), self->urlStr.c_str(), self->traceBody.size());
                Log::info("HttpTrace", "req: method=%s reqbody=%zu bytes (captured %zu)",
                          self->method.c_str(), self->traceReqBodyTotal, self->traceReqBody.size());
                std::string reqBodyText = EscapeForLog(self->traceReqBody, HTTP_TRACE_PRINT_LIMIT);
                std::string respBodyText = EscapeForLog(self->traceBody, HTTP_TRACE_PRINT_LIMIT);
                if (!HttpTraceRawBody()) {
                    reqBodyText = MaskSecretJsonFields(reqBodyText);
                    reqBodyText = MaskSecretFormFields(reqBodyText);
                    respBodyText = MaskSecretJsonFields(respBodyText);
                }
                Log::info("HttpTrace", "reqbody: %s", reqBodyText.c_str());
                for (const auto &h : self->traceReqHeaders) {
                    size_t sep = h.find(':');
                    if (sep == std::string::npos) {
                        Log::info("HttpTrace", "req hdr: %s", h.c_str());
                        continue;
                    }
                    std::string name = h.substr(0, sep);
                    std::string value = h.substr(sep + 1);
                    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) {
                        value.erase(value.begin());
                    }
                    if (IsSensitiveRequestHeader(name)) {
                        Log::info("HttpTrace", "req hdr: %s: <redacted, %zu chars>",
                                  name.c_str(), value.size());
                    } else {
                        Log::info("HttpTrace", "req hdr: %s: %s", name.c_str(), value.c_str());
                    }
                }
                Log::info("HttpTrace", "body: %s", respBodyText.c_str());
                size_t hdrShown = 0;
                for (const auto &h : self->headers) {
                    if (hdrShown++ >= 32) break;
                    Log::info("HttpTrace", "hdr: %s: %s", h.name.c_str(), h.value.c_str());
                }
            }
            FakeJni::LocalFrame frame;
            if(ret == CURLE_OK) {
                Log::trace("HttpClient", "Response: code: %ld", response_code);
                auto method = self->getClass().getMethod("(JLcom/xbox/httpclient/HttpClientResponse;)V", "OnRequestCompleted");
                if(method) {
                    method->invoke(frame.getJniEnv(), self.get(), sourceCall, frame.getJniEnv().createLocalReference(std::make_shared<HttpClientResponse>(sourceCall, response_code, self->response, self->headers)));
                } else {
                    Log::error("HttpClient", "OnRequestCompleted not found in the guest - the response is not reported to it");
                }
            } else {
                // The guest's own DEX declares
                //   OnRequestFailed(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V
                // for com/xbox/httpclient/HttpClientRequest, and that is the
                // signature libHttpClient.Android.so implements.  The old
                // two-string variant is never present in this guest, so it must
                // not be used: the native implementation would read the third
                // string and the boolean from registers that were never set.
                Log::error("HttpClient", "request failed: %s ret=%d (%s)", self->urlStr.c_str(), (int)ret,
                           curl_easy_strerror(ret));
                auto method = self->getClass().getMethod("(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V", "OnRequestFailed");
                if(method) {
                    // The second string carries the reason.  It used to be
                    // empty, which made every failure look the same to the
                    // guest and to the user.
                    method->invoke(frame.getJniEnv(), self.get(), sourceCall, frame.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>("Error")),
                                   frame.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>(curl_easy_strerror(ret))),
                                   frame.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>("")),
                                   ret == CURLE_COULDNT_RESOLVE_PROXY || ret == CURLE_COULDNT_RESOLVE_HOST || ret == CURLE_COULDNT_CONNECT);
                } else {
                    Log::error("HttpClient", "OnRequestFailed not found in the guest - the request failure is not reported to it");
                }
            }
        } catch(...) {
            Log::error("HttpClient", "Exception in the doRequestAsync worker thread for %s", self->urlStr.c_str());
            FakeJni::LocalFrame frame(*jvm);
            auto method = self->getClass().getMethod("(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V", "OnRequestFailed");
            if(method) {
                method->invoke(frame.getJniEnv(), self.get(), sourceCall, frame.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>("Error")),
                               frame.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>("")),
                               frame.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>("")),
                               false);
            }
        }
    }).detach();
}

FakeJni::JInt HttpClientResponse::getNumHeaders() {
    return headers.size();
}

std::shared_ptr<FakeJni::JString> HttpClientResponse::getHeaderNameAtIndex(FakeJni::JInt index) {
    // ARGENT 2026-12-04 (issue #40): the index is guest-controlled; an
    // out-of-range value used to read past the vector. An empty string keeps
    // the guest inside its own loop bounds without handing it a null.
    if (index < 0 || (size_t) index >= headers.size()) return std::make_shared<FakeJni::JString>();
    return std::make_shared<FakeJni::JString>(headers[index].name);
}

std::shared_ptr<FakeJni::JString> HttpClientResponse::getHeaderValueAtIndex(FakeJni::JInt index) {
    // Same guard as getHeaderNameAtIndex.
    if (index < 0 || (size_t) index >= headers.size()) return std::make_shared<FakeJni::JString>();
    return std::make_shared<FakeJni::JString>(headers[index].value);
}

std::shared_ptr<FakeJni::JByteArray> HttpClientResponse::getResponseBodyBytes() {
    return std::make_shared<FakeJni::JByteArray>(body);
}

void HttpClientResponse::getResponseBodyBytes2() {
    // Just in case setHttpMethodAndBody2 has been skipped and we have a response body
    if(!body.empty()) {
        std::make_shared<NativeOutputStream>(call_handle)->WriteAll(getResponseBodyBytes());
    }
}

FakeJni::JInt HttpClientResponse::getResponseCode() {
    return response_code;
}

HttpClientResponse::HttpClientResponse(FakeJni::JLong call_handle, int response_code, std::vector<signed char> body, std::vector<ResponseHeader> headers) : response_code(response_code),
                                                                                                                                                            body(body),
                                                                                                                                                            headers(headers),
                                                                                                                                                            call_handle(call_handle) {}

// ARGENT 2026-12-03: member read callback - it now receives the request
// (instead of the bare stream) so the streamed request body can be captured
// for the HTTP trace.
size_t HttpClientRequest::read_callback(char *ptr, size_t size, size_t nmemb) {
    size_t want = size * nmemb;
    size_t got = 0;
    try {
        if (!this->inputStream) return 0;
        got = this->inputStream->Read(ptr, want);
    } catch(...) {
#ifdef CURL_READFUNC_ABORT
        return CURL_READFUNC_ABORT;
#else
        return 0;
#endif
    }
    if (HttpTraceEnabled() && got > 0 && got <= want) {
        traceReqBodyTotal += got;
        if (traceReqBody.size() < HTTP_TRACE_CAPTURE_LIMIT) {
            size_t room = HTTP_TRACE_CAPTURE_LIMIT - traceReqBody.size();
            size_t n = std::min(room, got);
            traceReqBody.insert(traceReqBody.end(), ptr, ptr + n);
        }
    }
    return got;
}

void HttpClientRequest::TraceReqHeader(const std::string &line) {
    if (!HttpTraceEnabled()) return;
    if (traceReqHeaders.size() >= 32) return;
    traceReqHeaders.push_back(line);
}

size_t HttpClientRequest::write_callback(char *ptr, size_t size, size_t nmemb) {
    try {
        if (HttpTraceMatches(urlStr) && traceBody.size() < HTTP_TRACE_CAPTURE_LIMIT) {
            size_t room = HTTP_TRACE_CAPTURE_LIMIT - traceBody.size();
            size_t n = std::min(room, size * nmemb);
            traceBody.insert(traceBody.end(), ptr, ptr + n);
        }
        auto byteArray = std::make_shared<FakeJni::JByteArray>(nmemb);
        memcpy(byteArray->getArray(), ptr, nmemb);
        std::make_shared<NativeOutputStream>(call_handle)->WriteAll(byteArray);
        return size * nmemb;
    } catch(...) {
#ifdef CURL_WRITEFUNC_ERROR
        return CURL_WRITEFUNC_ERROR;
#else
        return 0;
#endif
    }
}

// Unused in 1.18.30+, kept for compatibility with older versions
size_t HttpClientRequest::write_callback_old(char *ptr, size_t size, size_t nmemb) {
    response.insert(response.end(), ptr, ptr + nmemb);
    if (HttpTraceMatches(urlStr) && traceBody.size() < HTTP_TRACE_CAPTURE_LIMIT) {
        size_t room = HTTP_TRACE_CAPTURE_LIMIT - traceBody.size();
        size_t n = std::min(room, size * nmemb);
        traceBody.insert(traceBody.end(), ptr, ptr + n);
    }
    return size * nmemb;
}

size_t HttpClientRequest::header_callback(char *buffer, size_t size, size_t nitems) {
    auto string = std::string(buffer, nitems);
    auto location = string.find(": ");
    if(location != std::string::npos) {
        auto name = string.substr(0, location);
        auto value = string.substr(location + 1, string.length());
        trim(name);
        trim(value);
        headers.emplace_back(name, value);
    }
    return size * nitems;
}

NativeInputStream::NativeInputStream(FakeJni::JLong call_handle) : call_handle(call_handle) {
}

size_t NativeInputStream::Read(void *buffer, size_t size) {
    FakeJni::LocalFrame frame;
    auto method = getClass().getMethod("(JJ[BJJ)I", "nativeRead");
    if (!method) {
        // ARGENT 2026-12-04 (issue #40): a missing method used to crash the
        // process (null deref in the jnivm dispatch, the same class of crash
        // as setHttpHeader's null header, atfix13). Report EOF instead: curl
        // treats the short read as the end of the request body and the
        // request completes instead of taking the process down.
        static std::once_flag once;
        std::call_once(once, []() {
            Log::error("HttpClient", "nativeRead not found in the guest - the request body stream reports EOF");
        });
        return 0;
    }
    auto buf = std::make_shared<FakeJni::JByteArray>((size_t)std::numeric_limits<jsize>::max() < size ? std::numeric_limits<jsize>::max() : (jsize)size);
    jvalue ret = method->invoke(frame.getJniEnv(), this, call_handle, offset, frame.getJniEnv().createLocalReference(buf), (FakeJni::JLong)0, (FakeJni::JLong)buf->getSize());
    if(ret.i != -1) {
        memcpy(buffer, buf->getArray(), ret.i);
        offset += ret.i;
    }
    return ret.i;
}

NativeOutputStream::NativeOutputStream(FakeJni::JLong call_handle) : call_handle(call_handle) {
}

void NativeOutputStream::WriteAll(std::shared_ptr<FakeJni::JByteArray> data) {
    FakeJni::LocalFrame frame;
    auto method = getClass().getMethod("(J[BII)V", "nativeWrite");
    if (!method) {
        // Same guard as NativeInputStream::Read: degrade instead of crashing.
        // The bytes of this chunk are dropped; the response stays short but
        // the process survives and the log says why.
        static std::once_flag once;
        std::call_once(once, []() {
            Log::error("HttpClient", "nativeWrite not found in the guest - response body chunks are dropped");
        });
        return;
    }
    method->invoke(frame.getJniEnv(), this, call_handle, frame.getJniEnv().createLocalReference(data), (FakeJni::JInt)0, (FakeJni::JInt)data->getSize());
}
