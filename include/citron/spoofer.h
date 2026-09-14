// Citron Spoofer — device-id engine.
//
// Fully EXTERNAL (no injection): it attaches to Minecraft.Windows.exe with OpenProcess and rewrites
// every copy of the device id in the game's writable memory. Bedrock derives the device id at runtime
// and caches ~hundreds of copies, and the login reads one of those copies, so replacing a single
// member is not enough — the sweep overwrites all of them (proven on the wire). The persistent half
// (clientId.txt and cached tracking files) is handled by citron::identity.
#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace citron::spoof {

// ── pure helpers (no process state; unit-testable) ───────────────────────────
std::string GenerateDeviceId();                        // 32 lowercase hex chars
std::string SanitizeDeviceId(const std::string& in);   // strip "DID:", dashes, non-hex; lower; cap 32
bool        IsValidDeviceId(const std::string& id);    // exactly 32 hex chars

// ── process / memory (each opens its own handle) ─────────────────────────────
bool        FindMinecraft(unsigned long& pid);         // first Minecraft.Windows.exe, false if none
std::string ReadCredentialDeviceId();                  // CredReadW Microsoft\Xbox\Settings\DeviceId

// Identity read from the running game's memory: the device id (the "ClientId" value in the in-memory
// "BuildVersion":"…","ClientId":"…" blob) and the build version string. Either may be empty.
struct MemIdentity { std::string deviceId; std::string buildVersion; };
MemIdentity ScanIdentity(unsigned long pid);

// The server the game is currently connected to, read from the "ServerAddress" field the client data
// carries in memory. This string changing is the only honest join signal available without injecting
// into the process, so it is what auto mode watches. `cache` remembers where the field was found,
// turning later polls into one small read instead of a full sweep; pass the same variable back each
// time, and it self-heals to a rescan when the field moves.
std::string ScanServerAddress(unsigned long pid, unsigned long long& cache);

// Every "ServerAddress" occurrence with its address and value, empty ones included. ScanServerAddress
// returns only the first non-empty one, which is a guess about which copy is live; this is how to see
// whether the copies actually agree, and whether one of them is a stale cache that never updates.
struct ServerHit { unsigned long long addr; std::string value; };
std::vector<ServerHit> ScanServerAddressAll(unsigned long pid);

std::string DetectVersion(unsigned long pid);          // exe file version "a.b.c.d", or ""

// Diagnostic: how many copies of `id` are in the process right now, per encoding. Scans every
// READABLE region, not just the writable ones the sweep rewrites, so it can show a copy the sweep is
// structurally unable to reach (a UTF-16 display string, an upper-case or dashed rendering).
struct IdPresence { int ascii = 0; int asciiUpper = 0; int utf16 = 0; int dashed = 0; };
IdPresence  CountIdVariants(unsigned long pid, const std::string& id);

// Count literal ASCII and UTF-16 occurrences of an arbitrary string. This is how to check whether a
// JSON key the engine depends on (say "ServerAddress") is present in the process at all, rather than
// inferring its absence from a failed feature.
IdPresence  CountLiteral(unsigned long pid, const std::string& text);
int         CountId(unsigned long pid, const std::string& id);   // read-only: copies of `id` in memory
// Overwrite every occurrence of any `oldIds` with `newId` (same length). Returns copies written,
// or -1 if the process could not be opened for writing. `err` gets a short reason on failure.
int         SweepReplace(unsigned long pid, const std::vector<std::string>& oldIds,
                         const std::string& newId, std::string* err = nullptr);

// Always true: the sweep is version-agnostic, so a newer Bedrock is never blocked by version number.
// The real "this build cannot spoof" signal is a sweep that matches nothing. Kept as a hook in case a
// future build genuinely needs gating.
bool        IsSupported(const std::string& version);

// ── live attach state, published to the UI ───────────────────────────────────
enum class Attach { NotRunning, NoAccess, Unsupported, Ready };

struct Snapshot {
    Attach        attach     = Attach::NotRunning;
    unsigned long pid        = 0;
    std::string   version;                 // "1.26.45.01" or ""
    std::string   originalId;              // the machine's real device id (cred or memory), or ""
    std::string   spoofedId;               // the id currently written this session, or ""
    bool          applied    = false;      // a spoof has been written since attach
    bool          sweeping   = false;      // a sweep is in progress (UI shows a busy button)
    int           lastMatches = -1;        // copies written by the last sweep (-1 = none yet)
    std::string   statusLine;              // auto-mode status ("Ready · Next spoof on server join")
    std::string   resultText;              // manual-mode result ("Spoof applied · Reconnect to use it")
    bool          resultWarn = false;      // result is a warning (amber), e.g. zero matches
    std::string   error;                   // "Could not attach, run as administrator" etc
};

// Background engine: a worker thread owns every OpenProcess/sweep so the UI never blocks. The UI polls
// Get() each frame and calls the action methods, which queue onto the worker.
class Engine {
public:
    void Start();
    void Stop();
    Snapshot Get();

    void SpoofNow();                          // roll a fresh id + sweep
    void ApplyManual(const std::string& id);  // sweep with a specific id (sanitized here)
    void SetAutoJoin(bool on);                // keep the spoof applied across server joins
    bool AutoJoin() const { return autoJoin_.load(); }

    // Synchronous headless probe (see --probe). Read-only unless doSpoof.
    struct ProbeResult {
        bool running = false, attached = false, canWrite = false, supported = true;
        std::string version, credentialId, scannedId, spoofedId, serverAddress, error;
        int matchesBefore = -1, matchesAfterOld = -1, matchesAfterNew = -1;
    };
    ProbeResult Probe(bool doSpoof);

private:
    enum class Act { SpoofNow, ApplyManual };
    struct Action { Act kind; std::string arg; };

    void Worker();
    void Refresh();                           // recompute snapshot from live process state
    void DoSweep(const std::string& newId, bool manual);

    std::thread       thread_;
    std::atomic<bool> run_{false};
    std::atomic<bool> autoJoin_{false};

    std::mutex              mx_;              // guards snap_ and queue_
    std::condition_variable cv_;
    Snapshot                snap_;
    std::vector<Action>     queue_;

    // known ids to hunt for (real id from cred/memory + any previous spoof), so a re-sweep after a
    // server join catches copies the game rebuilt.
    std::vector<std::string> knownIds_;
    unsigned long long lastAutoSweepMs_ = 0;
    unsigned long long lastManualMs_    = 0;   // rate limit for the hotkey and Spoof now

    // join watch: a change of ServerAddress is a join. The first observation only takes a baseline,
    // so attaching while already in a game does not count as one.
    std::string        lastServer_;
    bool               serverSeen_    = false;
    unsigned long long serverCache_   = 0;
    unsigned long long lastJoinPollMs_ = 0;
    unsigned long long serverFullScanMs_ = 0;
};

} // namespace citron::spoof
