// Self test for the Minecraft versionCode -> version string decoder.
//
// The launcher needs the version for three things:
//   * the version gated workarounds (the NVIDIA volumetric fog fix needs
//     >= 1.21.130.0, the macOS ANGLE fix needs >= 1.26.10.0)
//   * the version string that is reported to Xbox Live
//     (xbox_live_helper.cpp: cll->setApp("A:com.mojang.minecraftpe", ...))
//   * the emutls fix, which is bound to exactly 1.26.0.2
//
// The modern schema packs the version as
//   versionCode = train * 10000000 + minor * 100000 + patch * 100 + revision
// so only the low 7 digits carry minor/patch/revision and the train number
// can change without breaking the decode.  The decoder used to carry an
// upper bound of 990000000 (train 99), which made every newer APK decode as
// 0.0.0.0 - the workarounds were skipped and Xbox Live was told the game
// was version 0.0.0.0.
//
// Build and run (MSYS2 clang64, from emulator-dev):
//   clang++ -std=c++17 -I mcpelauncher-core/include \
//           tools/apk-version/minecraft_version_selftest.cpp \
//           mcpelauncher-core/src/minecraft_version.cpp \
//           -o minecraft_version_selftest.exe
//   ./minecraft_version_selftest.exe
//
// Expected output: MINECRAFT_VERSION_SELFTEST_OK

#include <mcpelauncher/minecraft_version.h>

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void expectVersion(int versionCode, const char* expected, const char* what) {
    MinecraftVersion::init("com.mojang.minecraftpe", versionCode);
    std::string got = MinecraftVersion::getString();
    if (got == expected) {
        printf("ok   - %s (%d -> %s)\n", what, versionCode, got.c_str());
    } else {
        printf("FAIL - %s (%d -> %s, expected %s)\n", what, versionCode, got.c_str(), expected);
        failures++;
    }
}

void expectTrue(bool condition, const char* what) {
    if (condition) {
        printf("ok   - %s\n", what);
    } else {
        printf("FAIL - %s\n", what);
        failures++;
    }
}

}  // namespace

int main() {
    // the three APKs the user put into apks/
    expectVersion(982604501, "1.26.45.1", "train 98");
    expectVersion(982605203, "1.26.52.3", "train 98");
    expectVersion(982606201, "1.26.62.1", "train 98");

    // an older line, from the comment in the original source
    expectVersion(962112004, "1.21.120.4", "train 96");

    // the versions the workarounds are bound to
    expectVersion(982601002, "1.26.10.2", "the macOS ANGLE fix boundary");
    expectVersion(982601300, "1.26.13.0", "the NVIDIA volumetric fog fix boundary");

    // trains that do not exist yet: they have to decode, otherwise the
    // version gated workarounds are switched off and Xbox Live is told
    // the wrong version
    expectVersion(992606201, "1.26.62.1", "train 99 (the first train the old code rejected)");
    expectVersion(1000500307, "1.5.3.7", "train 100");
    expectVersion(1236708900, "1.67.89.0", "train 123");

    // the ChromeOS builds use the same layout with 1000000000 added
    // (train 95 -> 1950000000)
    expectVersion(1952100504, "1.21.5.4", "ChromeOS train 95");
    expectVersion(1982606201, "1.26.62.1", "ChromeOS train 98");
    expectVersion(1992606201, "1.26.62.1", "ChromeOS train 99 (the old code rejected it)");

    // an old style version code keeps decoding as "no version"
    expectVersion(1168, "0.0.0.0", "an old style version code");

    // the gates themselves
    MinecraftVersion::init("com.mojang.minecraftpe", 982604501);
    expectTrue(MinecraftVersion::isAtLeast(1, 21, 130, 0), "1.26.45.1 needs the NVIDIA fix");
    expectTrue(MinecraftVersion::isAtLeast(1, 26, 10, 0), "1.26.45.1 needs the ANGLE fix");
    expectTrue(!MinecraftVersion::isExactly(1, 26, 0, 2), "1.26.45.1 must not get the emutls fix");

    MinecraftVersion::init("com.mojang.minecraftpe", 982600002);
    expectTrue(MinecraftVersion::isExactly(1, 26, 0, 2), "1.26.0.2 gets the emutls fix");

    // a future train must keep the gates on - this is what the old upper
    // bound broke
    MinecraftVersion::init("com.mojang.minecraftpe", 992606201);
    expectTrue(MinecraftVersion::isAtLeast(1, 21, 130, 0), "train 99 keeps the NVIDIA fix on");
    expectTrue(MinecraftVersion::isAtLeast(1, 26, 10, 0), "train 99 keeps the ANGLE fix on");

    MinecraftVersion::init("com.mojang.minecraftpe", 1002601002);
    expectTrue(MinecraftVersion::isAtLeast(1, 21, 130, 0), "train 100 keeps the NVIDIA fix on");
    expectTrue(MinecraftVersion::isAtLeast(1, 26, 10, 0), "train 100 keeps the ANGLE fix on");

    if (failures) {
        printf("MINECRAFT_VERSION_SELFTEST_FAILED (%d)\n", failures);
        return 1;
    }
    printf("MINECRAFT_VERSION_SELFTEST_OK\n");
    return 0;
}
