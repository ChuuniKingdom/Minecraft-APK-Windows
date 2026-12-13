#pragma once

#include <fake-jni/fake-jni.h>
#include "main_activity.h"
#include <log.h>

#include <atomic>
#include <utility>

class ResponseHeader {
public:
    ResponseHeader(std::string name, std::string value) : name(std::move(name)), value(std::move(value)) {}
    std::string name;
    std::string value;
};

class NativeInputStream : public FakeJni::JObject {
    FakeJni::JLong call_handle;
    FakeJni::JLong offset = 0;

public:
    DEFINE_CLASS_NAME("com/xbox/httpclient/HttpClientRequestBody/00024NativeInputStream")
    NativeInputStream(FakeJni::JLong call_handle);
    size_t Read(void *buffer, size_t size);
};

class HttpClientRequest : public FakeJni::JObject {
    std::shared_ptr<NativeInputStream> inputStream;

public:
    DEFINE_CLASS_NAME("com/xbox/httpclient/HttpClientRequest")
    HttpClientRequest();
    // The guest's libHttpClient.Android.so looks up "<init>(Landroid/content/Context;)V".
    // Without this overload GetMethodID returns null and the guest bails out with
    // "Could not find HttpClientRequest constructor" -> no HTTP request can ever be issued.
    HttpClientRequest(std::shared_ptr<Context> context);
    ~HttpClientRequest();

    static FakeJni::JBoolean isNetworkAvailable(std::shared_ptr<Context> context);
    static std::shared_ptr<HttpClientRequest> createClientRequest();

    void setHttpUrl(std::shared_ptr<FakeJni::JString> url);
    void setHttpMethodAndBody(std::shared_ptr<FakeJni::JString> method, std::shared_ptr<FakeJni::JString> contentType, std::shared_ptr<FakeJni::JByteArray> body);
    void setHttpMethodAndBody2(std::shared_ptr<FakeJni::JString>, FakeJni::JLong, std::shared_ptr<FakeJni::JString>, FakeJni::JLong);
    void setHttpHeader(std::shared_ptr<FakeJni::JString> name, std::shared_ptr<FakeJni::JString> value);
    void doRequestAsync(FakeJni::JLong sourceCall);
    // ARGENT 905 (2026-12-13, issue #50): called by the stuck-request
    // watchdog when a worker has sat inside curl_easy_perform far past the
    // 60 s CURLOPT_TIMEOUT - which cannot fire while a callback blocks.
    // Dispatches OnRequestFailed to the guest exactly once, so the game
    // recovers with a visible failure instead of waiting forever, and a
    // worker that eventually unblocks cannot fire a second callback.
    void DispatchWatchdogFailure(FakeJni::JLong sourceCall);
    static size_t write_callback_wrapper_old(char *ptr, size_t size, size_t nmemb, void *userdata) {
        auto *self = static_cast<HttpClientRequest *>(userdata);
        return self->write_callback_old(ptr, size, nmemb);
    }
    static size_t write_callback_wrapper(char *ptr, size_t size, size_t nmemb, void *userdata) {
        auto *self = static_cast<HttpClientRequest *>(userdata);
        return self->write_callback(ptr, size, nmemb);
    }
    static size_t header_callback_wrapper(char *ptr, size_t size, size_t nmemb, void *userdata) {
        auto *self = static_cast<HttpClientRequest *>(userdata);
        return self->header_callback(ptr, size, nmemb);
    }
    static size_t read_callback_wrapper(char *ptr, size_t size, size_t nmemb, void *userdata) {
        auto *self = static_cast<HttpClientRequest *>(userdata);
        return self->read_callback(ptr, size, nmemb);
    }

private:
    // ARGENT 2026-12-08 (issue #40 refactor): the doRequestAsync worker body
    // split out of the thread lambda.  Both run on the worker thread while
    // the worker's strong reference keeps the object alive.
    void LogResponseTrace(long response_code);
    void DispatchCallback(FakeJni::JLong sourceCall, int curlRet, long response_code);
    // ARGENT 905: set by whichever path reports the outcome first (worker or
    // watchdog); the loser returns without dispatching.
    std::atomic<bool> callback_fired{false};

    void *curl;
    struct curl_slist *header = nullptr;
    std::vector<signed char> response;
    std::vector<ResponseHeader> headers;
    std::vector<char> body;
    // ARGENT 2026-12-03: bounded copy of the response body, only filled
    // when MCPELAUNCHER_HTTP_TRACE=1 (see lib_http_client.cpp).
    std::vector<char> traceBody;
    // ARGENT 2026-12-03: bounded copy of the *request* body plus the request
    // headers, only filled when MCPELAUNCHER_HTTP_TRACE is set. A 403 on the
    // sisu endpoint does not say which ticket is missing - the request does.
    std::vector<char> traceReqBody;
    size_t traceReqBodyTotal = 0;
    std::vector<std::string> traceReqHeaders;
    std::string method;
    // ARGENT atfix13: CURLOPT_URL does not copy the string, so the URL must
    // outlive setHttpUrl until curl_easy_perform.
    std::string urlStr;
    FakeJni::JLong call_handle;

    size_t write_callback_old(char *ptr, size_t size, size_t nmemb);
    size_t write_callback(char *ptr, size_t size, size_t nmemb);
    size_t header_callback(char *buffer, size_t size, size_t nitems);
    size_t read_callback(char *ptr, size_t size, size_t nmemb);
    void TraceReqHeader(const std::string &line);
};

class HttpClientResponse : public FakeJni::JObject {
    FakeJni::JLong call_handle;

public:
    DEFINE_CLASS_NAME("com/xbox/httpclient/HttpClientResponse")

    HttpClientResponse(FakeJni::JLong call_handle, int response_code, std::vector<signed char> body, std::vector<ResponseHeader> headers);
    FakeJni::JInt getNumHeaders();
    std::shared_ptr<FakeJni::JString> getHeaderNameAtIndex(FakeJni::JInt index);
    std::shared_ptr<FakeJni::JString> getHeaderValueAtIndex(FakeJni::JInt index);
    std::shared_ptr<FakeJni::JByteArray> getResponseBodyBytes();
    void getResponseBodyBytes2();
    FakeJni::JInt getResponseCode();

private:
    int response_code;
    std::vector<signed char> body;
    std::vector<ResponseHeader> headers;
};

class NativeOutputStream : public FakeJni::JObject {
    FakeJni::JLong call_handle;

public:
    DEFINE_CLASS_NAME("com/xbox/httpclient/HttpClientResponse/00024NativeOutputStream")
    NativeOutputStream(FakeJni::JLong call_handle);
    void WriteAll(std::shared_ptr<FakeJni::JByteArray> data);
};

class NetworkObserver : public FakeJni::JObject {

public:
    DEFINE_CLASS_NAME("com/xbox/httpclient/NetworkObserver")

    // The guest resolves "Initialize(Landroid/content/Context;)V" when it brings the
    // HTTP client up, and "Cleanup(Landroid/content/Context;)V" during shutdown.
    // Both are logged unconditionally (release builds define NDEBUG).
    static void Initialize(std::shared_ptr<Context> context);
    static void Cleanup(std::shared_ptr<Context> context);
};
