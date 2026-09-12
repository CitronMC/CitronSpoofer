// Bedrock identity/tracking file cleaner — the persistent half of device spoofing.
// Spoofing only the in-memory DeviceId does NOT beat a ban that keys on the persistent CID
// (clientId.txt) or cached tracking files; those survive a DeviceId change. This removes them so
// Minecraft regenerates a fresh identity. clientId.txt is read at STARTUP, so RESTART Minecraft after
// cleaning for the new CID to take effect.
#pragma once
#include <string>
#include <vector>

namespace citron::identity {

// One Bedrock data root as the UI shows it: which version it belongs to, the CID it currently holds,
// and where it lives on disk. There is NOT one fixed path (see FindDataRoots).
struct DataRoot {
    std::string version;    // "1.26.45.01" (a LeviLauncher version folder), "Store", or "UWP"
    std::string clientId;   // the CID from clientId.txt (a signed decimal int64 as text), or ""
    std::string path;       // the on-disk profile directory (…\games\com.mojang\minecraftpe)
    int         files = 0;  // identity files present in this root's profiles
};

// Remove Bedrock's persistent identity + tracking data from EVERY data root on the machine (see
// FindDataRoots) and, when includeCaches, from %TEMP%\minecraftpe. Best-effort: anything the running
// game holds open is skipped.
//  - Always: per-profile clientId.txt (CID), deviceid.txt, anonymousDeviceId.txt, telemetry_info.json,
//    catalog_info.json, NonAssertErrorLog.txt, splitscreen_appearance.json.
//  - includeCaches (only safe with the game CLOSED): stray *.ent/*.cache and the cache folders.
// `summary` gets a short human message; `clientIdRemoved` is set true if a clientId.txt was deleted.
// Returns the total number of filesystem entries removed.
int CleanIdentityFiles(std::string* summary = nullptr, bool* clientIdRemoved = nullptr,
                       bool includeCaches = true);

// Every Bedrock data root on this machine, as bare paths (see DataRoot for the shape).
std::vector<std::string> FindDataRoots();

// Every data root with its version label, current CID and profile path — what the disk panel lists.
std::vector<DataRoot> ListDataRoots();

// Total identity files present across every root (the "35 identity files" figure).
int CountIdentityFiles();

// True if Minecraft.Windows.exe is currently running (cleaning caches is only safe when it is not).
bool MinecraftRunning();

} // namespace citron::identity
