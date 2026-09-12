#include "citron/identity_clean.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <tlhelp32.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace citron::identity {

static fs::path EnvDir(const char* var, const char* leaf) {
    const char* base = std::getenv(var);
    if (!base || !*base) return {};
    return fs::path(base) / leaf;
}

// The per-user identity files. clientId.txt holds the CID as a SIGNED DECIMAL int64 in plain text
// (19 chars, 20 with the leading '-'), no newline and no BOM — it is not hex and not a UUID, unlike
// the DeviceId. deviceid.txt / anonymousDeviceId.txt appear in the game binary's filename table next
// to clientId.txt but are not written on every platform; listing them costs nothing.
static const char* const kIdentityFiles[] = {
    "clientId.txt", "deviceid.txt", "anonymousDeviceId.txt",
    "telemetry_info.json", "catalog_info.json",
    "NonAssertErrorLog.txt", "splitscreen_appearance.json",
};

// A labelled data root, before it is flattened to a path.  The label is the version a clean will
// report against, which the bare-path FindDataRoots throws away.
struct LabelledRoot { std::string label; fs::path path; };

static std::vector<LabelledRoot> DiscoverRoots() {
    std::vector<LabelledRoot> out;
    std::error_code ec;
    auto add = [&](const std::string& label, const fs::path& p) {
        if (p.empty() || !fs::is_directory(p, ec)) return;
        out.push_back({ label, p });
    };

    // 1. Store / unpackaged: one shared root.
    add("Store", EnvDir("APPDATA", "Minecraft Bedrock"));

    // 2. LeviLauncher: EVERY installed version gets its OWN data root, so a machine has as many CIDs
    //    as it has versions installed. Cleaning only the shared root above misses all of them.
    const fs::path versions = EnvDir("APPDATA", "levilauncher.exe") / "versions";
    if (fs::is_directory(versions, ec)) {
        for (auto it = fs::directory_iterator(versions, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            if (it->is_directory(ec)) add(it->path().filename().string(), it->path() / "Minecraft Bedrock");
        }
    }

    // 3. Classic UWP package storage (games/ sits directly under LocalState, no Users/ level).
    const char* local = std::getenv("LOCALAPPDATA");
    if (local && *local)
        add("UWP", fs::path(local) / "Packages" / "Microsoft.MinecraftUWP_8wekyb3d8bbwe" / "LocalState");

    return out;
}

std::vector<std::string> FindDataRoots() {
    std::vector<std::string> out;
    for (const auto& r : DiscoverRoots()) out.push_back(r.path.string());
    return out;
}

// Both directory shapes Bedrock uses for a profile: the classic single-profile layout, and the
// per-XUID layout. Deliberately not a recursive walk: minecraftWorlds under these roots can be
// gigabytes, and we only ever need these two fixed depths.
static std::vector<fs::path> ProfileDirs(const fs::path& root) {
    std::vector<fs::path> dirs;
    std::error_code ec;

    const fs::path direct = root / "games" / "com.mojang" / "minecraftpe";
    if (fs::is_directory(direct, ec)) dirs.push_back(direct);

    const fs::path users = root / "Users";
    if (fs::is_directory(users, ec)) {
        for (auto it = fs::directory_iterator(users, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            if (!it->is_directory(ec)) continue;
            const fs::path mp = it->path() / "games" / "com.mojang" / "minecraftpe";
            if (fs::is_directory(mp, ec)) dirs.push_back(mp);
        }
    }
    return dirs;
}

static std::string ReadClientId(const fs::path& mp) {
    std::error_code ec;
    const fs::path f = mp / "clientId.txt";
    if (!fs::is_regular_file(f, ec)) return {};
    std::ifstream in(f, std::ios::binary);
    if (!in) return {};
    std::string v((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    while (!v.empty() && (v.back() == '\n' || v.back() == '\r' || v.back() == ' ')) v.pop_back();
    return v;
}

std::vector<DataRoot> ListDataRoots() {
    std::vector<DataRoot> out;
    std::error_code ec;
    for (const auto& r : DiscoverRoots()) {
        DataRoot dr;
        dr.version = r.label;
        for (const fs::path& mp : ProfileDirs(r.path)) {
            if (dr.path.empty()) dr.path = mp.string();
            if (dr.clientId.empty()) dr.clientId = ReadClientId(mp);
            for (const char* f : kIdentityFiles)
                if (fs::is_regular_file(mp / f, ec)) ++dr.files;
        }
        if (dr.path.empty()) dr.path = r.path.string();
        out.push_back(std::move(dr));
    }
    return out;
}

int CountIdentityFiles() {
    int total = 0;
    std::error_code ec;
    for (const auto& r : DiscoverRoots())
        for (const fs::path& mp : ProfileDirs(r.path))
            for (const char* f : kIdentityFiles)
                if (fs::is_regular_file(mp / f, ec)) ++total;
    return total;
}

int CleanIdentityFiles(std::string* summary, bool* clientIdRemoved, bool includeCaches) {
    int removed = 0;
    int cidCount = 0;
    int rootsTouched = 0;
    auto rm = [&](const fs::path& p) -> std::uintmax_t {
        std::error_code ec;
        if (!fs::exists(p, ec)) return 0;
        std::uintmax_t n = fs::remove_all(p, ec);   // recursive; never throws with the ec overload
        if (!ec) removed += (int)n;
        return ec ? 0 : n;
    };

    std::error_code ec;

    for (const auto& r : DiscoverRoots()) {
        const fs::path root = r.path;
        bool touched = false;

        // Per-profile identity files. The CID regenerates on the next launch, so these are safe to
        // delete mid-session (the game read them at startup) — they take effect on relaunch.
        for (const fs::path& mp : ProfileDirs(root)) {
            for (const char* f : kIdentityFiles) {
                const std::uintmax_t n = rm(mp / f);
                if (!n) continue;
                touched = true;
                if (std::string(f) == "clientId.txt") ++cidCount;
            }
        }

        if (includeCaches) {
            // Stray *.ent / *.cache in the root (entitlement + misc caches).
            for (auto it = fs::directory_iterator(root, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
                if (!it->is_regular_file(ec)) continue;
                const std::string ext = it->path().extension().string();
                if ((ext == ".ent" || ext == ".cache") && rm(it->path())) touched = true;
            }
            for (const char* d : { "logs", "premium_cache", "treatments", "cdn", "PackManifestFactoryCache" })
                if (rm(root / d)) touched = true;
        }

        if (touched) ++rootsTouched;
    }

    // %TEMP%\minecraftpe is shared across every install, so it is cleaned once rather than per root.
    const fs::path temp = EnvDir("TEMP", "minecraftpe");
    if (includeCaches && !temp.empty() && fs::is_directory(temp, ec)) {
        for (const char* d : { "ContentCache", "CatalogCache", "CatalogScratch", "blob_cache", "packcache",
                               "ResPackDownloads", "persona", "images", "font", "MCProfileCache",
                               "MessagingService", "XblProfileCache", "AchievementIcons" })
            rm(temp / d);
        rm(temp / "lastSessionPlayed.json");
    }

    if (clientIdRemoved) *clientIdRemoved = cidCount > 0;
    if (summary) {
        *summary = cidCount
            ? ("Cleared identity: " + std::to_string(cidCount) + " clientId + "
               + std::to_string(removed - cidCount) + " items across "
               + std::to_string(rootsTouched) + (rootsTouched == 1 ? " root" : " roots"))
            : ("Cleared " + std::to_string(removed) + " items, no clientId found");
    }
    return removed;
}

bool MinecraftRunning() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    bool found = false;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"Minecraft.Windows.exe") == 0) { found = true; break; }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

} // namespace citron::identity
