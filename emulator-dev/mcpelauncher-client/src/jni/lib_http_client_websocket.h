#include <fake-jni/fake-jni.h>
#include "main_activity.h"
#include <log.h>
#include "lib_http_client.h"
#include <atomic>
#include <utility>
#include <jnivm/bytebuffer.h>
#include <curl/curl.h>

class HttpClientWebSocket : public FakeJni::JObject {
    FakeJni::JLong owner = 0;
    // LYRA 2026-12-02: the DEX declares this instance field (type J) next to
    // the setPingInterval(J)V setter.  The guest reads it, so it has to be
    // registered together with the setter.
    FakeJni::JLong pingInterval = 0;

public:
    DEFINE_CLASS_NAME("com/xbox/httpclient/HttpClientWebSocket")
    HttpClientWebSocket(FakeJni::JLong owner);
    ~HttpClientWebSocket();
    void connect(std::shared_ptr<FakeJni::JString>, std::shared_ptr<FakeJni::JString>);
    void addHeader(std::shared_ptr<FakeJni::JString>, std::shared_ptr<FakeJni::JString>);
    FakeJni::JBoolean sendMessage(std::shared_ptr<FakeJni::JString>);
    FakeJni::JBoolean sendBinaryMessage(std::shared_ptr<jnivm::ByteBuffer>);
    void disconnect(int id);
    // LYRA 2026-12-02: the guest sets the keep-alive interval on the socket
    // ("Unresolved symbol, Class=`com/xbox/httpclient/HttpClientWebSocket`,
    // Method=`setPingInterval`").  The port's websocket is a curl handle, so
    // the interval is only recorded.
    void setPingInterval(FakeJni::JLong interval);

private:
    void* curl;
    std::mutex curlMu;
    void* jvm;
    // §823 (2026-12-08, issue #40 lane): this flag is written by the guest
    // thread (disconnect) and read/written by the worker thread (the receive
    // loop, sendOpened/sendClosed), so it is atomic. It used to be a plain
    // bool - a data race, and with the worker now holding a strong reference
    // to the object the race window is real instead of being masked by the
    // object dying under the worker.
    std::atomic<bool> connected{false};
    struct curl_slist* header = nullptr;
    void sendOpened();
    void sendClosed();
};
