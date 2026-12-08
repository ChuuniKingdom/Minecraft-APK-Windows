#pragma once

#include <string>
#include <vector>
#include <functional>

class PathHelper {

private:
    static std::string const appDirName;

    struct PathInfo {
        std::string appDir;
        std::string homeDir;
        std::string dataHome;
        std::vector<std::string> dataDirs;
        std::string cacheHome;
        std::string overrideDataDir;
        std::string overrideCacheDir;
        std::string gameDir;

        PathInfo();

        void findAppleDirectories();
    };

    static PathInfo pathInfo;

    static std::string findUserHome();

    static std::string findAppDir();

    // LYRA 2026-12-01: turn a directory into an absolute path.
    //
    // A relative path is resolved against the process working directory and
    // the "." and ".." segments are folded away, so the result is a plain
    // path that the guest can build file names on top of.
    static std::string makeAbsolute(std::string const& path);

public:

    // LYRA 2026-12-01: the Android path of the guest's data directory.
    //
    // The guest is an Android app, so it has to see Android paths. The
    // client publishes the redirect from this path to the host directory in
    // its redirect table, and the shim translates the guest's file names
    // with it.
    static std::string const guestDataPath;

    static bool fileExists(std::string const& path);

    static std::string getParentDir(std::string const& path);

    static std::string getWorkingDir();

    static std::string findDataFile(std::string const& path);

    static void findAllDataFiles(std::string const& path, std::function<void (std::string)> f);

    static std::string getPrimaryDataDirectory() {
        if (!pathInfo.overrideDataDir.empty())
            return pathInfo.overrideDataDir;
        return pathInfo.dataHome + "/" + appDirName + "/";
    }

    // LYRA 2026-12-01: the data directory as the guest sees it.
    //
    // On Windows the guest gets the Android path, because the host path is
    // not a path the guest can use: it walks the storage directory's
    // ancestors to create the tree below it, and a Windows path would be
    // mangled by the redirect for relative paths. On Linux the host path
    // already is a valid path for the guest.
    static std::string getGuestDataDirectory() {
#ifdef _WIN32
        return guestDataPath + "/";
#else
        return getPrimaryDataDirectory();
#endif
    }

    static std::string getCacheDirectory() {
        if (!pathInfo.overrideCacheDir.empty())
            return pathInfo.overrideCacheDir;
        return pathInfo.cacheHome + "/" + appDirName + "/";
    }

    static std::string getGameDir() {
        if (!pathInfo.gameDir.empty())
            return pathInfo.gameDir;
        return getPrimaryDataDirectory();
    }

    static std::string findGameFile(std::string const& path) {
        if (!pathInfo.gameDir.empty())
            return pathInfo.gameDir + path;
        return findDataFile(path);
    }

    static void setGameDir(std::string gameDir) {
        if (!gameDir.empty() && gameDir[gameDir.length() - 1] != '/')
            gameDir += '/';
        pathInfo.gameDir = std::move(gameDir);
    }

    static void setDataDir(std::string dataDir) {
        if (!dataDir.empty() && dataDir[dataDir.length() - 1] != '/')
            dataDir += '/';
        // LYRA 2026-12-01: the data directory has to be absolute.
        //
        // The guest builds its own file paths from the storage directory it
        // is given, and the shim resolves a relative guest path against the
        // assets directory - which is one level deeper than the process
        // working directory. A relative data directory therefore puts the
        // guest's saves and caches one directory too deep: they land next to
        // the game instead of next to the data directory.
        pathInfo.overrideDataDir = makeAbsolute(dataDir);
    }

    static void setCacheDir(std::string cacheDir) {
        if (!cacheDir.empty() && cacheDir[cacheDir.length() - 1] != '/')
            cacheDir += '/';
        pathInfo.overrideCacheDir = std::move(cacheDir);
    }

    static std::string getIconPath() {
        return findGameFile("assets/icon.png");
    }

    static std::string getAppDir() {
        return pathInfo.appDir;
    }

    static const char *getAbiDir();

};
