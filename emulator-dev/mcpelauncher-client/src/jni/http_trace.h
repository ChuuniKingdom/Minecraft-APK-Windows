#pragma once

// ARGENT 2026-12-08 (issue #40 refactor): opt-in HTTP response tracing.
//
// The XBL sign-in chain answers 403 on the sisu endpoint and the payload is
// the only thing that tells us *why* the chain stops. The guest owns the
// response body, so the host has to peek at it before it is handed over.
// Disabled unless MCPELAUNCHER_HTTP_TRACE=1 - the flag is read once and the
// capture buffer is bounded, so a normal run pays nothing.
//
// Extracted verbatim from lib_http_client.cpp so the request/response
// plumbing there is readable again; behaviour is unchanged.

#include <string>
#include <vector>

namespace httptrace {

// The filter value is:
//   ""  -> tracing disabled
//   "*" -> trace every URL (MCPELAUNCHER_HTTP_TRACE=1 / true / on / all / *)
//   other -> trace only URLs containing that substring
//   (e.g. MCPELAUNCHER_HTTP_TRACE=sisu). A full run makes ~660 requests in a
//   minute, so a targeted filter keeps the log readable when hunting one
//   endpoint's 403 body.
const std::string &HttpTraceFilter();

bool HttpTraceMatches(const std::string &url);

// Tracing is on as soon as the flag is set at all; the *print* side still
// filters by URL. Capturing while the flag is set keeps the request body
// even if the guest sets the URL after the body.
bool HttpTraceEnabled();

// ARGENT 2026-12-03: the request headers are as much a part of the evidence
// as the body - the sisu answer is a bare 403 and the contract/auth headers
// decide whether it is accepted.  A user token must never be printed, so the
// value of such a header is replaced by its length (empty vs. present stays
// visible, which is what the 403 hunt needs).
bool IsSensitiveRequestHeader(const std::string &name);

// ARGENT 2026-12-03: the captured bodies contain live tokens - the sisu
// request carries the device token JWT and the device.auth answer carries
// the token itself.  The trace output is meant to be pasted into reports, so
// the *value* of a secret-looking field is replaced by its length (the field
// name stays visible, which is what the 403 hunt needs).
// Set MCPELAUNCHER_HTTP_TRACE_RAW=1 to print the bodies unmasked - local
// debugging only, never paste that output anywhere.
bool HttpTraceRawBody();

// Masks the value of a "name": "value" pair whose name looks secret.  The
// scan is a plain JSON string walk - no parser needed and no dependency on
// the field order.
std::string MaskSecretJsonFields(const std::string &body);

// ARGENT 2026-12-03: the OAuth token exchange posts
// application/x-www-form-urlencoded (code=...&code_verifier=...), which the
// JSON masker does not see - the PKCE code_verifier would land in the
// trace in plain text.  Same redaction rule as JSON: keep the field name,
// replace the value by its length.
std::string MaskSecretFormFields(const std::string &body);

// One-line, printable rendering of a binary body (JSON error payloads are
// ASCII, but a body may also be gzip/brotli - keep it safe).
std::string EscapeForLog(const std::vector<char> &buf, size_t limit);

// Capture/print bounds shared by the request and response capture paths.
constexpr size_t kCaptureLimit = 4096;
constexpr size_t kPrintLimit = 2048;

}  // namespace httptrace
