"""Apply LYRA's patches to the HEAD versions of the shared port files.

The shared work tree carries other agents' uncommitted edits, so LYRA's changes
are applied to the committed (HEAD) content and staged as blobs instead of
being written into the work tree.  This keeps the other agents' work intact
and makes the commit contain exactly LYRA's hunks.

Usage:
    python -I lyra_patch_head.py <in-dir> <out-dir>
"""

import os
import sys

DESC = "jni_descriptors.cpp"
SUPPORT = "jni_support.cpp"
ACTIVITY = "main_activity.cpp"

ANDROID_LOG_DESC = '''
// android/util/Log - the guest's native code logs through it.  Without the
// fake every Log.d/e lookup resolves to a silent no-op stub and the guest's
// own diagnostics are lost.
BEGIN_NATIVE_DESCRIPTOR(AndroidLog){Function<&AndroidLog::v>{}, "v", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::d>{}, "d", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::i>{}, "i", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::w>{}, "w", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::e>{}, "e", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::w2>{}, "w", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::e2>{}, "e", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::wtf>{}, "wtf", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::println>{}, "println", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::isLoggable>{}, "isLoggable", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::getStackTraceString>{}, "getStackTraceString", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR
'''

OLD_MAIN_ACTIVITY_NATIVES = (
    '{"nativeRegisterThis", "()V"}, '
    '{"nativeWaitCrashManagementSetupComplete", "()V"}, '
    '{"nativeInitializeWithApplicationContext", "(Landroid/content/Context;)V"}, '
    '{"nativeShutdown", "()V"}, '
    '{"nativeUnregisterThis", "()V"}, '
    '{"nativeStopThis", "()V"}, '
    '{"nativeOnDestroy", "()V"}, '
    '{"nativeResize", "(II)V"}, '
    '{"nativeSetTextboxText", "(Ljava/lang/String;II)V"}, '
    '{"nativeCaretPosition", "(I)V"}, '
    '{"nativeBackPressed", "()V"}, '
    '{"nativeReturnKeyPressed", "()V"}, '
    '{"nativeOnPickImageSuccess", "(JLjava/lang/String;)V"}, '
    '{"nativeOnPickImageCanceled", "(J)V"}, '
    '{"nativeOnPickFileSuccess", "(Ljava/lang/String;)V"}, '
    '{"nativeOnPickFileCanceled", "()V"}, '
    '{"nativeInitializeXboxLive", "(JJ)V"}, '
    '{"nativeinitializeLibHttpClient", "(J)J"}, '
    '{"nativeInitializeLibHttpClient", "(J)J"}, '
)

NEW_MAIN_ACTIVITY_NATIVES = (
    '{"nativeWaitCrashManagementSetupComplete", "()V"}, '
    '{"nativeShutdown", "()V"}, '
    '{"nativeStopThis", "()V"}, '
    '{"nativeOnDestroy", "()V"}, '
    '{"nativeResize", "(II)V"}, '
    '{"nativeSetTextboxText", "(Ljava/lang/String;II)V"}, '
    '{"nativeBackPressed", "()V"}, '
    '{"nativeReturnKeyPressed", "()V"}, '
    '{"nativeOnPickImageSuccess", "(JLjava/lang/String;)V"}, '
    '{"nativeOnPickImageCanceled", "(J)V"}, '
    '{"nativeOnPickFileSuccess", "(Ljava/lang/String;)V"}, '
    '{"nativeOnPickFileCanceled", "()V"}, '
)

DEAD_NATIVE_COMMENT = (
    "    // The guest (Minecraft PE 1.26.62.1) no longer exports these MainActivity\n"
    "    // natives: libminecraftpe.so has no nativeRegisterThis,\n"
    "    // nativeInitializeWithApplicationContext, nativeUnregisterThis,\n"
    "    // nativeCaretPosition, nativeInitializeXboxLive,\n"
    "    // nativeinitializeLibHttpClient or nativeInitializeLibHttpClient symbol,\n"
    "    // and the APK's DEX does not declare them either (checked with the dex\n"
    "    // class parser).  They were left over from an older release and only\n"
    "    // produced a \"Missing native symbol\" error on every start.\n"
)

HTTP_COMMENT = (
    "    // The descriptor below is the one the guest's own DEX declares for\n"
    "    // com/xbox/httpclient/HttpClientRequest.OnRequestFailed\n"
    "    // (JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V.  The old\n"
    "    // two-string variant is gone: it was never in the guest and invoking the\n"
    "    // native implementation with it would pass garbage to it.\n"
)

OLD_HTTP_ENTRY = (
    '{"OnRequestCompleted", "(JLcom/xbox/httpclient/HttpClientResponse;)V"}, '
    '{"OnRequestFailed", "(JLjava/lang/String;)V"}, '
    '{"OnRequestFailed", "(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V"}'
)

NEW_HTTP_ENTRY = (
    '{"OnRequestCompleted", "(JLcom/xbox/httpclient/HttpClientResponse;)V"}, '
    '{"OnRequestFailed", "(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V"}'
)

OLD_XBOX_LIVE = """void MainActivity::initializeXboxLive(FakeJni::JLong xalinit, FakeJni::JLong xblinit) {
    auto method = getClass().getMethod("(JJ)V", "nativeInitializeXboxLive");
    FakeJni::LocalFrame frame;
    method->invoke(frame.getJniEnv(), this, xalinit, xblinit);
}"""

NEW_XBOX_LIVE = """void MainActivity::initializeXboxLive(FakeJni::JLong xalinit, FakeJni::JLong xblinit) {
    auto method = getClass().getMethod("(JJ)V", "nativeInitializeXboxLive");
    if(!method) {
        // The guest does not export nativeInitializeXboxLive (1.26.62.1), so
        // there is nothing to call.  Invoking the missing method would throw
        // "No such Method!" out of the guest's native frame.
        Log::trace("MainActivity", "nativeInitializeXboxLive is not available in this guest");
        return;
    }
    FakeJni::LocalFrame frame;
    method->invoke(frame.getJniEnv(), this, xalinit, xblinit);
}"""

OLD_XBOX_LIVE2 = """FakeJni::JLong MainActivity::initializeXboxLive2(FakeJni::JLong xalinit, FakeJni::JLong xblinit) {
    auto method = getClass().getMethod("(JJ)V", "nativeInitializeXboxLive");
    FakeJni::LocalFrame frame;
    auto ret = method->invoke(frame.getJniEnv(), this, xalinit, xblinit);
    return ret.j;
}"""

NEW_XBOX_LIVE2 = """FakeJni::JLong MainActivity::initializeXboxLive2(FakeJni::JLong xalinit, FakeJni::JLong xblinit) {
    auto method = getClass().getMethod("(JJ)V", "nativeInitializeXboxLive");
    if(!method) {
        Log::trace("MainActivity", "nativeInitializeXboxLive is not available in this guest");
        return 0;
    }
    FakeJni::LocalFrame frame;
    auto ret = method->invoke(frame.getJniEnv(), this, xalinit, xblinit);
    return ret.j;
}"""

OLD_HTTP_INIT = """FakeJni::JLong MainActivity::initializeLibHttpClient(FakeJni::JLong init) {
    auto method = getClass().getMethod("(J)J", "nativeinitializeLibHttpClient");
    if(!method) {
        method = getClass().getMethod("(J)J", "nativeInitializeLibHttpClient");
    }
    FakeJni::LocalFrame frame;
    auto ret = method->invoke(frame.getJniEnv(), this, init);
    return ret.j;
}"""

NEW_HTTP_INIT = """FakeJni::JLong MainActivity::initializeLibHttpClient(FakeJni::JLong init) {
    auto method = getClass().getMethod("(J)J", "nativeinitializeLibHttpClient");
    if(!method) {
        method = getClass().getMethod("(J)J", "nativeInitializeLibHttpClient");
    }
    if(!method) {
        // The guest (1.26.62.1) exports neither nativeinitializeLibHttpClient
        // nor nativeInitializeLibHttpClient, so the guest's HTTP client is
        // driven entirely through the port's own fake in lib_http_client.cpp.
        Log::trace("MainActivity", "nativeInitializeLibHttpClient is not available in this guest");
        return 0;
    }
    FakeJni::LocalFrame frame;
    auto ret = method->invoke(frame.getJniEnv(), this, init);
    return ret.j;
}"""


def patch(text, old, new, label):
    if old not in text:
        raise SystemExit("anchor not found: %s" % label)
    if text.count(old) != 1:
        raise SystemExit("anchor not unique: %s (%d)" % (label, text.count(old)))
    return text.replace(old, new)


def main():
    args = sys.argv[1:]
    crlf = "--crlf" in args
    args = [a for a in args if a != "--crlf"]
    if len(args) < 2:
        sys.stderr.write(__doc__)
        return 2
    src, dst = args[0], args[1]

    # The work tree is checked out with CRLF (core.autocrlf=true) while the
    # repository stores LF, so the text is read with universal newlines and
    # written back in the requested shape.
    newline = "\r\n" if crlf else "\n"

    def read(name):
        with open(os.path.join(src, name), "r", encoding="utf-8", newline=None) as fh:
            return fh.read()

    def write(name, text):
        with open(os.path.join(dst, name), "w", encoding="utf-8", newline="") as fh:
            fh.write(text.replace("\n", newline))

    desc = read(DESC)
    desc = patch(desc, '#include "securerandom.h"\n',
                 '#include "securerandom.h"\n#include "android_log.h"\n', "desc include")
    anchor = ("BEGIN_NATIVE_DESCRIPTOR(NetworkObserver)\n"
              '    {Function<&NetworkObserver::Initialize>{}, "Initialize", JMethodID::PUBLIC | JMethodID::STATIC},\n'
              '    {Function<&NetworkObserver::Cleanup>{}, "Cleanup", JMethodID::PUBLIC | JMethodID::STATIC},\n'
              "END_NATIVE_DESCRIPTOR\n")
    desc = patch(desc, anchor, anchor + ANDROID_LOG_DESC, "desc android log")
    write(DESC, desc)

    support = read(SUPPORT)
    support = patch(support, '#include "securerandom.h"\n',
                    '#include "securerandom.h"\n#include "android_log.h"\n', "support include")
    support = patch(support, "    vm.registerClass<MainActivity>();\n",
                    "    vm.registerClass<MainActivity>();\n"
                    "    // android/util/Log - see android_log.h\n"
                    "    vm.registerClass<AndroidLog>();\n", "support register")
    support = patch(support, OLD_MAIN_ACTIVITY_NATIVES, NEW_MAIN_ACTIVITY_NATIVES, "main activity natives")
    support = patch(support,
                    "    registerNatives(MainActivity::getDescriptor(), {",
                    DEAD_NATIVE_COMMENT + "    registerNatives(MainActivity::getDescriptor(), {",
                    "dead native comment")
    support = patch(support, OLD_HTTP_ENTRY, NEW_HTTP_ENTRY, "http entry")
    support = patch(support,
                    "    registerNatives(HttpClientRequest::getDescriptor(), {",
                    HTTP_COMMENT + "    registerNatives(HttpClientRequest::getDescriptor(), {",
                    "http comment")
    write(SUPPORT, support)

    activity = read(ACTIVITY)
    activity = patch(activity, OLD_XBOX_LIVE, NEW_XBOX_LIVE, "initializeXboxLive")
    activity = patch(activity, OLD_XBOX_LIVE2, NEW_XBOX_LIVE2, "initializeXboxLive2")
    activity = patch(activity, OLD_HTTP_INIT, NEW_HTTP_INIT, "initializeLibHttpClient")
    write(ACTIVITY, activity)

    print("patched: %s %s %s" % (DESC, SUPPORT, ACTIVITY))
    return 0


if __name__ == "__main__":
    sys.exit(main())
