#include <mcpelauncher/minecraft_version.h>
#include <sstream>

int MinecraftVersion::major;
int MinecraftVersion::minor;
int MinecraftVersion::patch;
int MinecraftVersion::revision;
int MinecraftVersion::code;
std::string MinecraftVersion::package;

void MinecraftVersion::init(std::string package, int versionCode) {
    major = minor = patch = revision = 0;
    code = versionCode;
    MinecraftVersion::package = package;

    // Modern version schema (used since the 1.21 line):
    //   versionCode = train * 10000000 + minor * 100000 + patch * 100 + revision
    // e.g. 962112004 -> train 96 -> 1.21.120.4
    //
    // The train number is not needed to build the version string: minor,
    // patch and revision live in the low 7 digits, so
    //   versionCode % 10000000 == minor * 100000 + patch * 100 + revision
    // and that holds for every train, today and in the future.  The ChromeOS
    // builds use the same layout with a train number that is 100 higher
    // (train 95 -> 1950000000), so they decode the same way.
    //
    // Only the question "is this the modern schema at all" needs an answer,
    // and every code from 950000000 upwards is.  The old upper bound
    // (990000000) meant that the first train 99 APK decoded as 0.0.0.0:
    // every version gated workaround (the NVIDIA volumetric fog fix, the
    // macOS ANGLE fix) was skipped and the version reported to Xbox Live
    // was bogus, which breaks the sign-in.
    if (versionCode >= 950000000) {
        int parts = versionCode % 10000000;
        major = 1;
        minor = parts / 100000;
        parts = parts % 100000;
        patch = parts / 100;
        parts = parts % 100;
        revision = parts;
    }
}

std::string MinecraftVersion::getString() {
    std::stringstream ss;
    ss << major << '.' << minor << '.' << patch << '.' << revision;
    return ss.str();
}