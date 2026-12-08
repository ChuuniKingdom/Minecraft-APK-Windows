#pragma once

#include <string>

// The sign-in redirect of the XAL sign-in.
//
// The sign-in ends with a redirect to an address of the form
// ms-xal-<client id>://auth?code=...&state=....  On Android the system hands
// that address back to the application, because the manifest of the game
// declares an intent filter for the scheme.  Windows has no such mechanism,
// so this helper does the same job:
//
//   1. the scheme is taken from the prefix that the guest hands to the host
//      (it is part of the flow and therefore never a constant),
//   2. it is registered as a URL protocol for the current user, pointing at
//      this program, so that the browser starts it with the final address,
//   3. the copy of the program that the browser starts writes the address
//      into a small "inbox" file and exits, and
//   4. the dialog that waits for the sign-in reads that file and accepts the
//      address.
//
// The inbox file is used instead of the clipboard because the clipboard
// belongs to the browser while the sign-in page is open: measured runs never
// saw the address there.
namespace XalRedirect {

// The scheme of `prefix` ("ms-xal-0000000048183522://auth" ->
// "ms-xal-0000000048183522").  Empty when the prefix has no scheme.
std::string schemeOf(const std::string& prefix);

// A path for the inbox file of this run.  The file is unique per run, so two
// emulators that sign in at the same time do not see each other's address.
std::string createInboxPath();

// The command line that the browser has to run for `scheme`: this program,
// the final address and the inbox file it has to write.
std::string buildCommand(const std::string& scheme, const std::string& inboxPath);

// Registers `scheme` as a URL protocol for the current user, so that the
// browser starts `command` with the final address.
bool registerScheme(const std::string& scheme, const std::string& command);

// Removes the registration of `scheme` again.
bool unregisterScheme(const std::string& scheme);

// Writes `url` into the inbox file.  Used by the copy of the program that
// the browser starts.
bool writeInbox(const std::string& inboxPath, const std::string& url);

// Reads the inbox file.  Empty when the file does not exist (yet).
std::string readInbox(const std::string& inboxPath);

// Removes the inbox file.
void removeInbox(const std::string& inboxPath);

// Puts `text` on the clipboard.  Used as a fallback for the case where the
// user copies the address out of the browser by hand.  Returns false when
// the clipboard is owned by another program.
bool writeClipboard(const std::string& text);

}
