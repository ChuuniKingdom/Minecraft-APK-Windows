#pragma once

#include <memory>
#include <functional>
#include <string>
#include <mutex>
#include <atomic>
#include <cll/event_manager.h>
#include "cll_upload_auth_step.h"
#include <fake-jni/jvm.h>

#ifdef MCPELAUNCHER_NO_DAEMON
// Windows implementation without daemon - uses msa library directly via xbox_live_helper_win32.h
#include "xbox_live_helper_win32.h"
namespace msa {
namespace client {
    using ServiceClient = msa::client::ServiceClient;
    // Token, CompactToken, LegacyToken, token_pointer_cast are provided by msa library via xbox_live_helper_win32.h
}
}
#else
// Linux implementation with daemon
#include <msa/client/service_launcher.h>
#include <msa/client/service_client.h>
#include <simpleipc/client/rpc_call.h>
#include <simpleipc/client/rpc_result.h>
#endif

class XboxLiveHelper {
private:
    static std::string const MSA_CLIENT_ID;
    static std::string const MSA_COBRAND_ID;

    static XboxLiveHelper instance;

#ifdef MCPELAUNCHER_NO_DAEMON
    // Windows: use local ServiceClient
    std::unique_ptr<msa::client::ServiceClient> client;
    std::atomic_bool triedToCreateClient;
    std::mutex clientMutex;
#else
    // Linux: use daemon via simpleipc
    msa::client::ServiceLauncher launcher;
    std::unique_ptr<msa::client::ServiceClient> client;
    std::atomic_bool triedToCreateClient;
    std::mutex clientMutex;
#endif
    std::mutex cllMutex;
    std::unique_ptr<cll::EventManager> cll;
    CllUploadAuthStep cllAuthStep;
    FakeJni::Jvm* vm;

    msa::client::ServiceClient* getMsaClientOrNull();
    msa::client::ServiceClient& getMsaClient();

public:
    static XboxLiveHelper& getInstance() {
        return instance;
    }

    static std::string findMsa();

    XboxLiveHelper();

    void shutdown() {
        cll.reset();
        client.reset();
    }

    void invokeMsaAuthFlow(std::function<void(std::string const& cid, std::string const& binaryToken)> success_cb,
                           std::function<void(int, std::string const&)> error_cb);

#ifdef MCPELAUNCHER_NO_DAEMON
    using TokenResult = msa::client::rpc_result<std::shared_ptr<msa::client::Token>>;
    using TokenCall = msa::client::rpc_call<std::shared_ptr<msa::client::Token>>;
    TokenCall requestXblToken(std::string const& cid, bool silent);
#else
    simpleipc::client::rpc_call<std::shared_ptr<msa::client::Token>> requestXblToken(std::string const& cid,
                                                                                     bool silent);
#endif

    void requestXblToken(std::string const& cid, bool silent,
                         std::function<void(std::string const& cid, std::string const& binaryToken)> success_cb,
                         std::function<void(int, std::string const&)> error_cb);

    std::string getCllMsaToken(std::string const& cid);

    void setJvm(FakeJni::Jvm* vm);

    std::string getCllXToken(bool refresh);

    std::string getCllXTicket(std::string const& xuid);

    void initCll(std::string const& cid = std::string());

    void logCll(cll::Event const& event);
};
