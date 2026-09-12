// Citron Spoofer — data directory (%LOCALAPPDATA%\CitronSpoofer\).
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string>

namespace citron::paths {

// Absolute path of the data directory, trailing slash included. Created on first call.
inline std::string DataDir() {
    static std::string dir = [] {
        std::string base;
        if (const char* la = std::getenv("LOCALAPPDATA")) base = la;
        else base = ".";
        std::string d = base + "\\CitronSpoofer\\";
        CreateDirectoryA(d.c_str(), nullptr);
        return d;
    }();
    return dir;
}

inline std::string ConfigPath() { return DataDir() + "config.ini"; }

} // namespace citron::paths
