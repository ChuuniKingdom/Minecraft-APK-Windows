#pragma once

// Windows-compatible Xbox Live authentication without msa-daemon
// This implementation uses the msa library directly and the CLI webview for OAuth

#include <memory>
#include <string>
#include <vector>
#include <mutex>
#include <functional>
#include <map>
#include <chrono>
#include <ctime>

#include <msa/account.h>
#include <msa/legacy_token.h>
#include <msa/token.h>
#include <msa/compact_token.h>
#include <msa/token_cache.h>
#include <msa/login_manager.h>
#include <msa/simple_storage_manager.h>
#include <msa/simple_token_cache.h>
#include <msa/device_auth.h>
#include <msa/account_manager.h>
#include <msa/network/security_token_request.h>
#include <msa/network/account_token_request.h>
#include <msa/network/server_config.h>
#include <msa/network/request_utils.h>
#include <msa/network/server_time.h>
#include <msa/network/crypto_utils.h>
#include <msa/xml_utils.h>
#include <msa/win32_compat.h>
#include <cll/event_manager.h>
#include "xal_webview.h"
#include "msa_error_codes.h"
#include "EnvPathUtil.h"

namespace msa {
namespace client {

// Token interface expected by xbox_live_helper.cpp
using msa::Token;
using msa::LegacyToken;
using msa::CompactToken;
using msa::SecurityScope;
using msa::TokenType;
using msa::token_pointer_cast;

// RPC result wrapper for compatibility
template<typename T>
class rpc_result {
public:
    rpc_result() : success_(false) {}
    static rpc_result response(T const& data) {
        rpc_result r;
        r.success_ = true;
        r.data_ = data;
        return r;
    }
    static rpc_result error(int code, std::string const& text) {
        rpc_result r;
        r.success_ = false;
        r.error_code_ = code;
        r.error_text_ = text;
        return r;
    }
    bool success() const { return success_; }
    T const& data() const { return data_; }
    int error_code() const { return error_code_; }
    std::string error_text() const { return error_text_; }
private:
    bool success_;
    T data_;
    int error_code_ = 0;
    std::string error_text_;
};

// Specialization for void
template<>
class rpc_result<void> {
public:
    rpc_result() : success_(false) {}
    static rpc_result response() {
        rpc_result r;
        r.success_ = true;
        return r;
    }
    static rpc_result error(int code, std::string const& text) {
        rpc_result r;
        r.success_ = false;
        r.error_code_ = code;
        r.error_text_ = text;
        return r;
    }
    bool success() const { return success_; }
    int error_code() const { return error_code_; }
    std::string error_text() const { return error_text_; }
private:
    bool success_;
    int error_code_ = 0;
    std::string error_text_;
};

// RPC call wrapper for compatibility
template<typename T>
class rpc_call {
public:
    rpc_call() = default;
    template<typename F>
    rpc_call(F&& f) : func_(std::forward<F>(f)) {}

    void call(std::function<void(rpc_result<T>)> cb) {
        if (func_) {
            func_(cb);
        }
    }

    rpc_result<T> call() {
        // Synchronous call for compatibility
        rpc_result<T> result;
        bool done = false;
        call([&result, &done](rpc_result<T> r) {
            result = std::move(r);
            done = true;
        });
        return result;
    }
private:
    std::function<void(std::function<void(rpc_result<T>)>)> func_;
};

// Error codes
// The namespace rpc_error_codes lives in msa_error_codes.h: the values have
// to match the ones of the upstream daemon, because jni/xbox_live.cpp maps
// them onto the codes the guest expects.

// The account information the browser hands back after the OAuth round trip.
struct OAuthAccountInfo {
    std::string cid;
    std::string puid;
    std::string username;
    std::shared_ptr<msa::LegacyToken> daToken;
};

// ServiceClient implementation for Windows (no daemon)
class ServiceClient {
public:
    explicit ServiceClient(std::string const& dataPath = "");

    // Account management
    rpc_call<std::string> pickAccount(std::string const& clientId,
                                      std::string const& cobrandId = std::string());

    // Token requests
    rpc_call<std::shared_ptr<Token>> requestToken(std::string const& cid,
                                                   SecurityScope const& scope,
                                                   std::string const& clientId,
                                                   bool silent = false);

private:
    std::string dataPath_;
    std::unique_ptr<msa::SimpleStorageManager> storageManager_;
    std::unique_ptr<msa::LoginManager> loginManager_;
    std::unique_ptr<msa::AccountManager> accountManager_;
    std::mutex mutex_;

    // CLI webview for OAuth
    std::unique_ptr<XalWebView> webview_;

    // Helper methods
    std::string buildOAuthUrl(std::string const& clientId, std::string const& cobrandId);
    OAuthAccountInfo processOAuthResponse(std::string const& redirectUrl);
    std::shared_ptr<Token> exchangeForXblToken(std::shared_ptr<msa::LegacyToken> daToken,
                                                msa::DeviceAuth const& deviceAuth,
                                                SecurityScope const& scope);
};

} // namespace client
} // namespace msa