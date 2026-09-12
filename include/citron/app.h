// Citron Spoofer — application shell. One fixed window (780x450), drawn in design space and scaled
// to the physical window by the renderer, exactly like the Citron client.
#pragma once
#include "citron/identity_clean.h"
#include "citron/platform.h"
#include "citron/spoofer.h"
#include <string>
#include <vector>

namespace citron {

namespace layout {
    constexpr float WinW = 780, WinH = 450, CornerR = 16;
    constexpr float TitleH = 52;
}

// Forced UI state for headless capture (--scene). Live = render the real engine state.
enum class Scene {
    Live, Auto, AutoApplied, Hover, Manual, ManualApplied, Zero, Hidden,
    Closed, Roots, Confirm, Unsupported, Settings
};

class App {
public:
    void Init();
    void Shutdown();
    void Render(platform::Window& win);
    void SetScene(Scene s) { scene_ = s; }   // --scene=<name>
    void OpenRoots() { rootsOpen_ = true; }  // --roots-open: list the REAL data roots in a headless shot

private:
    spoof::Engine engine_;
    Scene scene_ = Scene::Live;

    // UI state
    bool  manualTab_   = false;      // false = Auto tab, true = Manual tab
    bool  hideId_      = false;      // mask the current id
    bool  settingsOpen_= false;
    bool  confirmOpen_ = false;
    bool  rootsOpen_   = false;
    int   cleanAll_    = 1;          // 0 = current version only, 1 = all versions
    bool  editingField_= false;      // the New ID field has focus
    std::string manualBuf_;          // the editable New ID (32 hex)
    std::string toast_;              // transient message
    unsigned long long toastUntil_ = 0;

    // settings (persisted)
    bool  triggerOnJoin_ = true;     // auto trigger: true = on server join, false = on startup
    bool  hotkeyOn_      = true;     // Ctrl+Shift+R -> spoof now
    bool  launchWithWin_ = false;
    bool  alwaysOnTop_   = false;

    // cached disk info (refreshed on demand, not every frame)
    std::vector<identity::DataRoot> roots_;
    int   identityFiles_ = 0;
    unsigned long long rootsStamp_ = 0;
    bool  cleanBusy_ = false;

    HWND  hwnd_ = nullptr;
    bool  hotkeyPrev_ = false;

    // the resolved per-frame view (live snapshot or a forced scene), see app.cpp
    struct View;
    View BuildView();

    void Titlebar(platform::Window& win, const View& v);
    void StatusPill(const View& v);
    void WindowControls(platform::Window& win);
    void PrimarySurface(const View& v);
    void MemoryAuto(const View& v, float x, float top);
    void MemoryManual(const View& v, float x, float top);
    void DiskIdentity(const View& v, float x, float top, float cardBottom);
    void UnsupportedCard(const View& v, float x, float top);
    void Footer(const View& v);
    void SettingsPopover();
    void ConfirmDialog(const View& v);
    void DrawToast();

    void RefreshRoots();
    void DoClean();
    void LoadConfig();
    void SaveConfig();
    void ApplyLaunchWithWindows(bool on);
    void PollHotkey();
    void SetToast(const std::string& msg);
};

} // namespace citron
