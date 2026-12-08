#include "lib_http_client_websocket.h"
#include "../util.h"
#include <log.h>
#include <curl/curl.h>
#include <thread>
#include <unistd.h>
#include <poll.h>

#if defined(CURLWS_TEXT) && defined(CURLWS_BINARY)
#define ENABLE_WEBSOCKETS
#if LIBCURL_VERSION_NUM >= 0x080200
/* curl 8.2.0 and newer → const version */
#define CURL_WS_META_CONST const
#else
/* curl 8.0.x and 8.1.x → non-const version */
#define CURL_WS_META_CONST
#endif
#endif

typedef struct {
    char* data;
    size_t len;
    size_t cap;
} ws_msg;

void ws_append(ws_msg* m, const void* src, size_t n) {
    if(m->len + n > m->cap) {
        size_t newcap = (m->len + n) * 2;
        // §823 (2026-12-08, issue #40 lane): a failed realloc used to store
        // null into m->data and memcpy to null + m->len right after.
        void *p = realloc(m->data, newcap);
        if(!p) {
            return;
        }
        m->data = (char*)p;
        m->cap = newcap;
    }
    memcpy(m->data + m->len, src, n);
    m->len += n;
}

void poll_socket(curl_socket_t sock, int timeout_ms) {
    struct pollfd pfd = {
        .fd = sock,
        .events = POLLIN | POLLERR | POLLHUP};

    poll(&pfd, 1, timeout_ms);
}

HttpClientWebSocket::HttpClientWebSocket(FakeJni::JLong owner) {
    HttpClientWebSocket::owner = owner;

#ifdef ENABLE_WEBSOCKETS
    // The libcurl global state has to exist before the first easy handle is
    // created, and the guest opens its first websocket (the Xbox Live RTA
    // channel) before it makes any HTTP request.
    static std::once_flag curlInitFlag;
    std::call_once(curlInitFlag, []() { curl_global_init(CURL_GLOBAL_DEFAULT); });

    curl = curl_easy_init();
    curl_easy_setopt(curl, CURLOPT_CONNECT_ONLY, 2L);

    // ARGENT (2026-12-04): TLS trust for the websocket handle.
    //
    // The HTTP request path points libcurl at the CA bundle that ships next
    // to the executable (see HttpClientRequest's constructor), but this
    // handle was created without it.  The shipped libcurl is the MSYS2
    // OpenSSL build: without CURLOPT_CAINFO it falls back to a CA path that
    // does not exist in the release layout, and every websocket then failed
    // with CURLE_SSL_CACERT_BADFILE (77) "Problem with the SSL CA cert
    // (path? access rights?)" before a single byte was exchanged.
    //
    // That killed the two websockets the multiplayer session needs:
    //   wss://signaling-*.minecraft-services.net/ws/v1.0/messaging/connect
    //   wss://rta.xboxlive.com/connect
    // so the session could never be established and the client reported
    // "Multiplayer Connection Failed".
    std::string caBundle = FindCaBundlePath();
    if(!caBundle.empty()) {
        curl_easy_setopt(curl, CURLOPT_CAINFO, caBundle.c_str());
    }
    // A handshake that never completes must not hold the thread forever.
    // There is no overall timeout here: the websocket stays open for as long
    // as the guest keeps it.
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
#endif

    jvm = (void*)&FakeJni::JniEnvContext().getJniEnv().getVM();
}
HttpClientWebSocket::~HttpClientWebSocket() {
#ifdef ENABLE_WEBSOCKETS
    curl_slist_free_all(header);
    curl_easy_cleanup(curl);
#endif
}

void HttpClientWebSocket::connect(std::shared_ptr<FakeJni::JString> url, std::shared_ptr<FakeJni::JString> wst) {
#ifndef NDEBUG
    Log::trace("HttpClientWebSocket", "connect called, url: %s, wst: %s",
               url ? url->asStdString().c_str() : "(null)",
               wst ? wst->asStdString().c_str() : "(null)");
#endif
    // §823 (2026-12-08, issue #40 lane): the worker now holds a STRONG
    // reference for its whole body - the same fix the HTTP request worker
    // got (§750).  The old lambda captured the raw `this`: the guest can
    // drop its last reference to the socket while the thread is still inside
    // curl_ws_recv or dispatching onMessage / onClose, the destructor then
    // runs curl_easy_cleanup and frees the object, and the thread keeps
    // reading freed members and calls getClass() on freed memory -
    // dispatching through whatever the reuse left behind.  That is the same
    // shape as the issue #40 crash (execute fault at a garbage address such
    // as 0xe1) in a live multiplayer session, where the RTA websocket stays
    // open for minutes while the guest tears down and replaces sockets.
    //
    // Holding the reference also restores the platform contract: on Android
    // the JVM keeps the object alive until its callbacks fired, so the guest
    // may rely on onOpen / onMessage / onClose arriving for every socket it
    // connected.  The destructor (curl_easy_cleanup) now runs only after the
    // worker is done with the handle.
    auto base = this->shared_from_this();
    // jnivm's own idiom (jnitypes.h UnpackJObject): the aliasing constructor
    // keeps the control block of the base shared_ptr alive while the pointer
    // points at the derived type.
    auto self = std::shared_ptr<HttpClientWebSocket>(
            base, dynamic_cast<HttpClientWebSocket *>(base.get()));
    std::thread([self, url, wst]() {
        // The strings are materialised once on the worker; CURLOPT_URL and
        // curl_slist_append both copy what they keep, so nothing outlives
        // these locals here.
        const std::string urlStr = url ? url->asStdString() : std::string();
        const std::string wstStr = wst ? wst->asStdString() : std::string();
#ifdef ENABLE_WEBSOCKETS
        curl_easy_setopt(self->curl, CURLOPT_URL, urlStr.c_str());
        self->header = curl_slist_append(self->header, ("Sec-WebSocket-Protocol: " + wstStr).c_str());
        curl_easy_setopt(self->curl, CURLOPT_HTTPHEADER, self->header);
        auto ret = curl_easy_perform(self->curl);
        if(ret != CURLE_OK) {
            // ARGENT (2026-12-04): the URL and the curl error are the only
            // way to tell *which* websocket failed.  The guest opens several
            // of them (the CoHTML bridge, the NetherNet signalling), and a
            // failing one makes the guest give up on the multiplayer
            // session, so the reason belongs in the log.
            Log::error("HTTPClientWebSocket", "websocket connect failed url=%s curl=%d (%s)",
                       urlStr.c_str(), (int)ret, curl_easy_strerror(ret));
        }
        if(ret == CURLE_OK) {
            self->sendOpened();

            ws_msg msg = {0};

            while(self->connected) {
                char buf[512];
                size_t n;
                CURL_WS_META_CONST struct curl_ws_frame* meta;

                self->curlMu.lock();
                CURLcode rc = curl_ws_recv(self->curl, buf, sizeof(buf), &n, &meta);
                curl_socket_t sock;
                curl_easy_getinfo(self->curl, CURLINFO_ACTIVESOCKET, &sock);
                self->curlMu.unlock();

                if(rc == CURLE_AGAIN) {
                    poll_socket(sock, 100);  // sleep until readable
                    continue;
                }

                if(rc != CURLE_OK) {
                    break;
                }

                if(meta->flags & CURLWS_CLOSE) {
                    break;
                }

                if(meta->flags & CURLWS_PING) {
                    self->curlMu.lock();
                    curl_ws_send(self->curl, buf, n, NULL, 0, CURLWS_PONG);
                    self->curlMu.unlock();
                    continue;
                }

                ws_append(&msg, buf, n);

                if(meta->bytesleft == 0 && !(meta->flags & CURLWS_CONT)) {
                    // full message assembled
                    if(meta->flags & CURLWS_TEXT) {
                        std::string cont((const char*)msg.data, msg.len);
#ifndef NDEBUG
                        Log::trace("HttpClientWebSocket", "Got message: %s", cont.c_str());
#endif
                        FakeJni::LocalFrame frame(*(FakeJni::Jvm*)self->jvm);
                        auto method = self->getClass().getMethod("(Ljava/lang/String;)V", "onMessage");
                        if(method) {
                            method->invoke(frame.getJniEnv(), self.get(), frame.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>(cont)));
                        }
                    } else if(meta->flags & CURLWS_BINARY) {
#ifndef NDEBUG
                        Log::trace("HttpClientWebSocket", "Got binary message");
#endif
                        FakeJni::LocalFrame frame(*(FakeJni::Jvm*)self->jvm);
                        auto method = self->getClass().getMethod("(Ljava/nio/ByteBuffer;)V", "onBinaryMessage");
                        if(method) {
                            method->invoke(frame.getJniEnv(), self.get(), frame.getJniEnv().createLocalReference(std::make_shared<jnivm::ByteBuffer>(msg.data, msg.len)));
                        }
                    }
                    msg.len = 0;  // reuse buffer
                }
            }

            if(msg.data) {
                free(msg.data);
                msg.data = nullptr;
                msg.len = 0;
                msg.cap = 0;
            }
            self->sendClosed();
        } else {
            Log::error("HTTPClientWebSocket", "websocket connection closed with an error url=%s",
                       urlStr.c_str());
            self->connected = false;
            FakeJni::LocalFrame frame(*(FakeJni::Jvm*)self->jvm);
            auto method = self->getClass().getMethod("()V", "onFailure");
            if(method) {
                method->invoke(frame.getJniEnv(), self.get());
            }
        }
#else
        Log::error("HTTPClientWebSocket", "Missing curl websocket support");
        self->sendOpened();
#endif
    }).detach();
}

void HttpClientWebSocket::addHeader(std::shared_ptr<FakeJni::JString> name, std::shared_ptr<FakeJni::JString> value) {
#ifndef NDEBUG
    Log::trace("HttpClientWebSocket", "addHeader called, name: %s, value: %s",
               name ? name->asStdString().c_str() : "(null)",
               value ? value->asStdString().c_str() : "(null)");
#endif
    // §823: the pointers come from the guest; a null one used to be a null
    // deref in asStdString() (the same class as setHttpHeader's null header,
    // atfix13).
    if(!name)
        return;
    header = curl_slist_append(header, (name->asStdString() + ": " + (value ? value->asStdString() : std::string())).c_str());
}

FakeJni::JBoolean HttpClientWebSocket::sendMessage(std::shared_ptr<FakeJni::JString> msg) {
#ifndef NDEBUG
    Log::trace("HttpClientWebSocket", "sendMessage called, message: %s", msg ? msg->asStdString().c_str() : "(null)");
#endif
    if(!msg)
        return false;
#ifdef ENABLE_WEBSOCKETS
    if(!connected) {
        return false;
    }
    size_t sent = 0;
    curlMu.lock();
    curl_ws_send(curl, msg->asStdString().c_str(), msg->asStdString().length(), &sent, 0, CURLWS_TEXT);
    curlMu.unlock();
#endif
    return true;
}

FakeJni::JBoolean HttpClientWebSocket::sendBinaryMessage(std::shared_ptr<jnivm::ByteBuffer> msg) {
#ifndef NDEBUG
    Log::trace("HttpClientWebSocket", "sendBinaryMessage called");
#endif
    // §823: guest-provided pointer, same null guard as sendMessage.
    if(!msg)
        return false;
#ifdef ENABLE_WEBSOCKETS
    if(!connected) {
        return false;
    }
    size_t sent = 0;
    curlMu.lock();
    curl_ws_send(curl, msg->buffer, msg->capacity, &sent, 0, CURLWS_BINARY);
    curlMu.unlock();
#endif
    return true;
}

void HttpClientWebSocket::disconnect(int id) {
#ifndef NDEBUG
    Log::trace("HttpClientWebSocket", "disconnect called, id: %d", id);
#endif
#ifdef ENABLE_WEBSOCKETS
    connected = false;
    size_t sent;
    curlMu.lock();
    curl_ws_send(curl, "", 0, &sent, 0, CURLWS_CLOSE);
    curlMu.unlock();
#endif
}

// LYRA 2026-12-02: the guest sets the websocket keep-alive interval.  The
// port's websocket is a curl handle and curl has no equivalent knob, so the
// value is only recorded (the guest reads the field back).
void HttpClientWebSocket::setPingInterval(FakeJni::JLong interval) {
    pingInterval = interval;
}

void HttpClientWebSocket::sendOpened() {
    if(!connected) {
#ifndef NDEBUG
        Log::trace("HttpClientWebSocket", "Sending onOpen");
#endif
        FakeJni::LocalFrame frame(*(FakeJni::Jvm*)jvm);
        auto method = getClass().getMethod("()V", "onOpen");
        // §823: the callback lookup can come back unresolved; dispatching a
        // null MethodProxy used to be unguarded here (the request path has
        // checked OnRequestCompleted / OnRequestFailed since §750).
        if(method) {
            method->invoke(frame.getJniEnv(), this);
        }
        connected = true;
    }
}

void HttpClientWebSocket::sendClosed() {
#ifndef NDEBUG
    Log::trace("HttpClientWebSocket", "Sending onClose");
#endif
    connected = false;
    FakeJni::LocalFrame frame(*(FakeJni::Jvm*)jvm);
    auto method = getClass().getMethod("(I)V", "onClose");
    // Same guard as sendOpened.
    if(method) {
        method->invoke(frame.getJniEnv(), this, 0);
    }
}
