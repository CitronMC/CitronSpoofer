// Citron Spoofer - optional self-update from citron.lol, the scheme Citron Lite uses.
#pragma once
#include <string>

namespace citron::updater {

// Where the update sits right now. The settings row renders straight from this, so every state a
// user can be in has to be one of these; there is no "something happened" catch-all.
enum class Stage {
    Idle,          // nothing has been checked this run
    Checking,
    UpToDate,
    Available,     // a newer release exists and has not been fetched (the switch is off)
    Downloading,
    Ready,         // the new build is in place; the next launch runs it
    Failed
};

struct Status {
    Stage stage = Stage::Idle;
    std::string latest;   // "1.1.0" once a check has answered, else empty
    std::string detail;   // one short line, already phrased for the user
    int percent = 0;      // 0..100 while downloading
};

// Sweeps the files a previous update left behind, then checks if the switch is on.
void Start();
void Stop();

bool Enabled();
void SetEnabled(bool enabled);

Status Get();

// Explicit user actions. CheckNow works with the switch off; that is the point of it.
void CheckNow();
void InstallNow();

// Starts the freshly installed build, telling it to wait for this process to go away first (one
// instance is allowed at a time). Returns true when the caller should now quit.
bool RestartToApply();

} // namespace citron::updater
