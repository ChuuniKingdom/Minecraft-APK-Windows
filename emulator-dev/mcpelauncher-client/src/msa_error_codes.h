#pragma once

// Error codes of the Microsoft Account (MSA) client.
//
// The values are the ones of upstream msa::client::ErrorCodes
// (external/msa-daemon-client/include/msa/client/error.h). The JNI layer
// (jni/xbox_live.cpp) has to tell the guest apart between "there is no
// account yet, so the sign-in UI has to be shown" and "something went
// wrong", so the Windows in-process client has to report the same codes as
// the upstream daemon does.

namespace msa {
namespace client {
namespace rpc_error_codes {

// The account is not known (yet) - the guest has to ask the user to sign in.
constexpr int no_such_account = -100;
// An account with this CID exists already.
constexpr int account_already_exists = -101;
// The token cannot be acquired without showing the UI.
constexpr int must_show_ui = -102;
// The token server answered with an error.
constexpr int token_acquisition_server_error = -110;
// Something went wrong inside the client.
constexpr int internal_error = -200;
// The sign-in UI could not be started.
constexpr int internal_ui_start_error = -201;
// The user closed the sign-in window.
constexpr int operation_cancelled = -501;

}  // namespace rpc_error_codes
}  // namespace client
}  // namespace msa
