#include "xbox_live_helper_win32.h"
#include "xal_webview_factory.h"
#include <EnvPathUtil.h>
#include <log.h>
#include <rapidxml.hpp>
#include <base64.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <direct.h>

using namespace msa::client;
using namespace msa::network;
using namespace rapidxml;

namespace {

// Helper to generate random string for nonce
std::string generateNonce(size_t length = 32) {
    static const char charset[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    std::string result;
    result.reserve(length);
    for (size_t i = 0; i < length; ++i) {
        result += charset[rand() % (sizeof(charset) - 1)];
    }
    return result;
}

// Helper to get current timestamp
std::string getTimestamp() {
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    char buf[32];
    strftime(buf, sizeof(buf), "%FT%TZ", gmtime(&time));
    return std::string(buf);
}

// Helper to parse XML and extract values
std::string getXmlValue(rapidxml::xml_node<char>* node, const char* name) {
    if (!node) return "";
    auto child = node->first_node(name);
    return child ? child->value() : "";
}

// Create directory recursively on Windows
void mkdirRecursive(const std::string& path) {
    std::string current;
    for (size_t i = 0; i <= path.size(); ++i) {
        if (i == path.size() || path[i] == '/' || path[i] == '\\') {
            if (!current.empty() && i > 0) {
#ifdef _WIN32
                _mkdir(current.c_str());
#else
                mkdir(current.c_str(), 0755);
#endif
            }
        }
        if (i < path.size()) {
            current += path[i];
        }
    }
}

} // anonymous namespace

namespace msa {
namespace client {

ServiceClient::ServiceClient(std::string const& dataPath)
    : dataPath_(dataPath.empty() ? EnvPathUtil::getDataHome() + "/msa" : dataPath) {

    mkdirRecursive(dataPath_);

    storageManager_ = std::make_unique<msa::SimpleStorageManager>(dataPath_);
    loginManager_ = std::make_unique<msa::LoginManager>(storageManager_.get());

    accountManager_ = std::make_unique<msa::AccountManager>(*storageManager_);

    // Create CLI webview for OAuth
    webview_ = XalWebViewFactory::createXalWebView();
}

rpc_call<std::string> ServiceClient::pickAccount(std::string const& clientId,
                                                  std::string const& cobrandId) {
    return rpc_call<std::string>([this, clientId, cobrandId](auto cb) {
        std::lock_guard<std::mutex> lock(mutex_);

        try {
            // Get existing accounts
            auto accounts = accountManager_->getAccounts();

            if (!accounts.empty()) {
                // TODO: Show account picker UI
                // For now, just use the first account
                cb(rpc_result<std::string>::response(accounts[0].getCID()));
                return;
            }

            // No accounts - need to sign in via OAuth
            Log::info("XboxLiveHelper", "No accounts found, starting OAuth flow");

            // Build OAuth URL
            std::string oauthUrl = buildOAuthUrl(clientId, cobrandId);
            std::string endUrlPrefix = "https://login.live.com/oauth20_desktop.srf";

            // Show webview and get redirect URL
            std::string redirectUrl = webview_->show(oauthUrl, endUrlPrefix);

            if (redirectUrl.empty() || redirectUrl.find(endUrlPrefix) != 0) {
                cb(rpc_result<std::string>::error(rpc_error_codes::must_show_ui, "OAuth flow cancelled or failed"));
                return;
            }

            // Process OAuth response
            auto daToken = processOAuthResponse(redirectUrl);

            // Get device auth
            auto deviceAuth = loginManager_->requestDeviceAuth();

            // Exchange for Xbox Live token (this also creates the account)
            SecurityScope xblScope;
            xblScope.address = "user.auth.xboxlive.com";
            xblScope.policyRef = "mbi_ssl";
            auto xblToken = exchangeForXblToken(daToken, deviceAuth, xblScope);

            // Extract CID from the token or OAuth response
            // The CID should be in the OAuth response
            // For now, we'll need to extract it from the token response
            std::string cid = "unknown"; // TODO: extract from token

            // The account should have been created by the AccountTokenRequest
            // Let's get the accounts again
            accounts = accountManager_->getAccounts();
            if (!accounts.empty()) {
                cid = accounts.back().getCID(); // Get the newly added account
            }

            cb(rpc_result<std::string>::response(cid));

        } catch (std::exception const& e) {
            Log::error("XboxLiveHelper", "pickAccount failed: %s", e.what());
            cb(rpc_result<std::string>::error(rpc_error_codes::internal_error, e.what()));
        }
    });
}

rpc_call<std::shared_ptr<Token>> ServiceClient::requestToken(std::string const& cid,
                                                              SecurityScope const& scope,
                                                              std::string const& clientId,
                                                              bool silent) {
    return rpc_call<std::shared_ptr<Token>>([this, cid, scope, clientId, silent](auto cb) {
        std::lock_guard<std::mutex> lock(mutex_);

        try {
            auto account = accountManager_->findAccount(cid);
            if (!account) {
                cb(rpc_result<std::shared_ptr<Token>>::error(rpc_error_codes::internal_error, "No such account"));
                return;
            }

            // Request tokens from the account
            std::vector<SecurityScope> scopes = {scope};
            auto tokens = account->requestTokens(*loginManager_, scopes, clientId);

            if (tokens.count(scope) == 0) {
                cb(rpc_result<std::shared_ptr<Token>>::error(rpc_error_codes::internal_error, "Token not returned"));
                return;
            }

            auto tokenResp = tokens[scope];
            if (tokenResp.hasError()) {
                if (!tokenResp.getError()->inlineAuthUrl.empty() && !silent) {
                    // Need to show UI for re-authentication
                    std::string redirectUrl = webview_->show(tokenResp.getError()->inlineAuthUrl,
                                                            "https://login.live.com/oauth20_desktop.srf");
                    if (!redirectUrl.empty()) {
                        // Retry after re-auth
                        auto daToken = processOAuthResponse(redirectUrl);
                        account->updateDetails(account->getUsername(), daToken);
                        tokens = account->requestTokens(*loginManager_, scopes, clientId);
                        if (tokens.count(scope) > 0 && !tokens[scope].hasError()) {
                            cb(rpc_result<std::shared_ptr<Token>>::response(tokens[scope].getToken()));
                            return;
                        }
                    }
                }
                cb(rpc_result<std::shared_ptr<Token>>::error(rpc_error_codes::token_acquisition_server_error,
                    "Token acquisition failed"));
                return;
            }

            cb(rpc_result<std::shared_ptr<Token>>::response(tokenResp.getToken()));

        } catch (std::exception const& e) {
            Log::error("XboxLiveHelper", "requestToken failed: %s", e.what());
            cb(rpc_result<std::shared_ptr<Token>>::error(rpc_error_codes::internal_error, e.what()));
        }
    });
}

std::string ServiceClient::buildOAuthUrl(std::string const& clientId, std::string const& cobrandId) {
    std::string baseUrl = ServerConfig::ENDPOINT_INLINE_CONNECT_PARTNER;
    std::vector<std::pair<std::string, std::string>> params;
    params.emplace_back("platform", "android2.1.0504.0524");
    if (!clientId.empty())
        params.emplace_back("client_id", clientId);
    if (!cobrandId.empty())
        params.emplace_back("cobrandid", cobrandId);
    return baseUrl + "&" + RequestUtils::encodeUrlParams(params);
}

std::shared_ptr<msa::LegacyToken> ServiceClient::processOAuthResponse(std::string const& redirectUrl) {
    // Extract properties from redirect URL
    std::map<std::string, std::string> properties;

    // Find the query string part
    size_t queryPos = redirectUrl.find('?');
    if (queryPos != std::string::npos) {
        std::string query = redirectUrl.substr(queryPos + 1);
        std::istringstream iss(query);
        std::string pair;
        while (std::getline(iss, pair, '&')) {
            size_t eqPos = pair.find('=');
            if (eqPos != std::string::npos) {
                std::string key = pair.substr(0, eqPos);
                std::string value = pair.substr(eqPos + 1);
                // Simple URL decode
                properties[key] = value;
            }
        }
    }

    // Extract required fields
    std::string da_token = properties["da_token"];
    std::string da_session_key = properties["da_session_key"];
    std::string da_start_time = properties["da_start_time"];
    std::string da_expires = properties["da_expires"];
    std::string cid = properties["cid"];
    std::string puid = properties["puid"];
    std::string username = properties["username"];

    if (da_token.empty() || da_session_key.empty() || da_start_time.empty() || da_expires.empty()) {
        throw std::runtime_error("Missing required OAuth response parameters");
    }

    // Parse timestamps
    struct tm tm_start = {}, tm_expires = {};
    std::chrono::system_clock::time_point startTime, expiresTime;

    if (strptime(da_start_time.c_str(), "%FT%TZ", &tm_start)) {
        startTime = std::chrono::system_clock::from_time_t(timegm(&tm_start));
    } else {
        startTime = std::chrono::system_clock::now();
    }

    if (strptime(da_expires.c_str(), "%FT%TZ", &tm_expires)) {
        expiresTime = std::chrono::system_clock::from_time_t(timegm(&tm_expires));
    } else {
        expiresTime = startTime + std::chrono::hours(24);
    }

    // Decode session key
    std::string sessionKey = Base64::decode(da_session_key);

    // Create LegacyToken
    SecurityScope daScope;
    daScope.address = "http://Passport.NET/tb";
    daScope.policyRef = "";
    return std::make_shared<msa::LegacyToken>(
        daScope,
        startTime,
        expiresTime,
        da_token,
        sessionKey
    );
}

std::shared_ptr<Token> ServiceClient::exchangeForXblToken(
        std::shared_ptr<msa::LegacyToken> daToken,
        msa::DeviceAuth const& deviceAuth,
        SecurityScope const& scope) {

    // Create AccountTokenRequest
    std::vector<SecurityScope> scopes = {scope};
    AccountTokenRequest request(daToken, deviceAuth.token, scopes);
    request.clientAppUri = "android-app://com.mojang.minecraftpe.H62DKCBHJP6WXXIV7RBFOGOL4NAK4E6Y";

    auto response = request.send();

    if (response.error) {
        throw std::runtime_error("XSTS token request failed: " + response.error->inlineAuthUrl);
    }

    // Find the token for our requested scope
    for (auto const& tokenResp : response.tokens) {
        if (tokenResp.getSecurityScope().address == scope.address) {
            if (tokenResp.hasError()) {
                throw std::runtime_error("Token error for scope: " + scope.address);
            }
            return tokenResp.getToken();
        }
    }

    throw std::runtime_error("No token returned for requested scope");
}

} // namespace client
} // namespace msa