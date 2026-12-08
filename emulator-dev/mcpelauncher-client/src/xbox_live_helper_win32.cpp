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

#include <algorithm>
#include <cctype>
#include <map>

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

// ---------------------------------------------------------------------------
// OAuth redirect parsing
// ---------------------------------------------------------------------------

// Decodes the percent escapes of a query parameter value.
//
// "+" is deliberately left alone: the values that matter here (da_token,
// da_session_key) are base64, and a base64 "+" must not turn into a space.
std::string urlDecode(std::string const& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); i++) {
        if (in[i] == '%' && i + 2 < in.size() && isxdigit((unsigned char) in[i + 1]) &&
            isxdigit((unsigned char) in[i + 2])) {
            out.push_back((char) ((std::isdigit((unsigned char) in[i + 1]) ? in[i + 1] - '0'
                                   : (std::tolower((unsigned char) in[i + 1]) - 'a' + 10)) * 16 +
                                  (std::isdigit((unsigned char) in[i + 2]) ? in[i + 2] - '0'
                                   : (std::tolower((unsigned char) in[i + 2]) - 'a' + 10))));
            i += 2;
            continue;
        }
        out.push_back(in[i]);
    }
    return out;
}

std::string toLower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return (char) std::tolower(c); });
    return value;
}

// Reads the query parameters of the redirect URL.
//
// The keys are lower-cased, because the spellings of the account fields
// differ between the endpoints ("da_token", "daToken" and "DAToken" all
// occur), while the values keep their case.
std::map<std::string, std::string> parseOAuthProperties(std::string const& redirectUrl) {
    std::map<std::string, std::string> properties;
    size_t queryPos = redirectUrl.find('?');
    if (queryPos == std::string::npos) {
        return properties;
    }
    std::string query = redirectUrl.substr(queryPos + 1);
    size_t fragmentPos = query.find('#');
    if (fragmentPos != std::string::npos) {
        query = query.substr(0, fragmentPos);
    }
    std::istringstream iss(query);
    std::string pair;
    while (std::getline(iss, pair, '&')) {
        size_t eqPos = pair.find('=');
        if (eqPos == std::string::npos) {
            continue;
        }
        std::string key = toLower(urlDecode(pair.substr(0, eqPos)));
        std::string value = urlDecode(pair.substr(eqPos + 1));
        if (!key.empty()) {
            properties[key] = value;
        }
    }
    return properties;
}

// Looks a property up under the spellings that the Microsoft endpoints use.
std::string findProperty(std::map<std::string, std::string> const& properties,
                         std::initializer_list<const char*> names) {
    for (auto const& name : names) {
        auto it = properties.find(name);
        if (it != properties.end() && !it->second.empty()) {
            return it->second;
        }
    }
    return std::string();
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
                // The user closed the sign-in window (or the browser did not
                // come back to the expected address).
                cb(rpc_result<std::string>::error(rpc_error_codes::operation_cancelled,
                                                 "OAuth flow cancelled or failed"));
                return;
            }

            // The browser hands back the account information and the device
            // auth token of the account that signed in.
            auto account = processOAuthResponse(redirectUrl);

            if (account.cid.empty()) {
                cb(rpc_result<std::string>::error(rpc_error_codes::internal_error,
                                                 "The OAuth response contains no account id"));
                return;
            }

            // The account has to be known before a token can be requested for
            // it: requestToken() looks the account up by its CID. Without
            // this step the follow-up token request always failed with "No
            // such account" and the sign-in never finished.
            auto existing = accountManager_->findAccount(account.cid);
            if (existing) {
                existing->updateDetails(account.username, account.daToken);
            } else {
                try {
                    accountManager_->addAccount(account.username, account.cid, account.puid, account.daToken);
                } catch (msa::AccountAlreadyExistsException&) {
                    // Another thread added the same account first - fine.
                }
            }
            Log::info("XboxLiveHelper", "Microsoft account stored (cid=%s)", account.cid.c_str());

            cb(rpc_result<std::string>::response(account.cid));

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
                // The guest asked for a ticket of an account that this port
                // does not know yet. The upstream daemon answers with
                // NoSuchAccount, and the guest turns that into "show the
                // sign-in UI" - with an internal error the sign-in UI would
                // never appear.
                cb(rpc_result<std::shared_ptr<Token>>::error(rpc_error_codes::no_such_account, "No such account"));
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
                if (!tokenResp.getError()->inlineAuthUrl.empty()) {
                    if (silent) {
                        // The guest asked for a silent token, but the account
                        // has to be refreshed in the browser first.
                        cb(rpc_result<std::shared_ptr<Token>>::error(rpc_error_codes::must_show_ui,
                            "Must show UI to acquire token (silent mode is requested)"));
                        return;
                    }
                    // Need to show UI for re-authentication
                    std::string redirectUrl = webview_->show(tokenResp.getError()->inlineAuthUrl,
                                                            "https://login.live.com/oauth20_desktop.srf");
                    if (!redirectUrl.empty()) {
                        // Retry after re-auth
                        auto accountInfo = processOAuthResponse(redirectUrl);
                        account->updateDetails(accountInfo.username.empty() ? account->getUsername()
                                                                             : accountInfo.username,
                                               accountInfo.daToken);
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

OAuthAccountInfo ServiceClient::processOAuthResponse(std::string const& redirectUrl) {
    // Extract properties from redirect URL
    auto properties = parseOAuthProperties(redirectUrl);

    // Extract required fields. The names of the account fields differ
    // between the Microsoft endpoints, so every field is looked up under all
    // of the spellings that occur.
    std::string da_token = findProperty(properties, {"da_token", "datoken"});
    std::string da_session_key = findProperty(properties, {"da_session_key", "dasessionkey"});
    std::string da_start_time = findProperty(properties, {"da_start_time", "dastarttime"});
    std::string da_expires = findProperty(properties, {"da_expires", "daexpires"});
    std::string cid = findProperty(properties, {"cid"});
    std::string puid = findProperty(properties, {"puid"});
    std::string username = findProperty(properties, {"username"});

    if (da_token.empty() || da_session_key.empty() || da_start_time.empty() || da_expires.empty()) {
        // The names of the fields that were found are logged, because the
        // spelling is the only thing that can be wrong here.
        std::string found;
        for (auto const& property : properties) {
            if (!found.empty()) {
                found += ",";
            }
            found += property.first;
        }
        throw std::runtime_error("Missing required OAuth response parameters (fields: " + found + ")");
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

    OAuthAccountInfo info;
    info.cid = cid;
    info.puid = puid;
    info.username = username;
    info.daToken = std::make_shared<msa::LegacyToken>(
        daScope,
        startTime,
        expiresTime,
        da_token,
        sessionKey
    );
    return info;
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