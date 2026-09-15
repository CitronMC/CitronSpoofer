// Citron Spoofer - application shell. One fixed window (680x248), drawn in design space and scaled
// to the physical window by the renderer, exactly like the Citron client.
#pragma once
#include "citron/platform.h"
#include "citron/spoofer.h"
#include "citron/updater.h"
#include "citron/version.h"
#include <string>

namespace citron {

namespace layout {
    // Sized to the content. With the disk lane gone there is only ever one card, so the old 780x450
    // canvas was mostly empty ground below it.
    constexpr float WinW = 680, WinH = 248, CornerR = 16;
    constexpr float TitleH = 52;
}

// Forced UI state for headless capture (--scene). Live = render the real engine state. The Update*
// scenes open settings with the update line forced into that stage, so every line the row can show
// gets checked against the popover's width.
enum class Scene {
    Live, Auto, AutoApplied, Hover, Manual, ManualApplied, Zero, Hidden,
    Waiting, Unsupported, Settings,
    UpdateAvailable, UpdateDownloading, UpdateReady, UpdateFailed
};

class App {
public:
    void Init();
    void Shutdown();
    void Render(platform::Window& win);
    void SetScene(Scene s) { scene_ = s; }   // --scene=<name>

private:
    spoof::Engine engine_;
    Scene scene_ = Scene::Live;

    // UI state
    bool  manualTab_    = false;     // false = Auto tab, true = Manual tab
    bool  hideId_       = false;     // mask the current id
    bool  settingsOpen_ = false;
    bool  editingField_ = false;     // the New ID field has focus
    std::string manualBuf_;          // the editable New ID (32 hex)
    std::string toast_;              // transient message
    unsigned long long toastUntil_ = 0;

    // settings (persisted)
    bool  hotkeyOn_      = true;     // spoof-now hotkey enabled
    int   hotkeyVk_      = 'R';      // virtual-key code, 0 = unbound
    int   hotkeyMods_    = 1 | 2;    // bit1 Ctrl, bit2 Shift, bit4 Alt
    bool  hotkeyListening_ = false;  // capturing the next key press
    int   hotkeyPendingMod_ = 0;     // a lone modifier held during capture, bound when released
    bool  launchWithWin_ = false;

    HWND  hwnd_ = nullptr;
    bool  hotkeyPrev_ = false;

    // the resolved per-frame view (live snapshot or a forced scene), see app.cpp
    struct View;
    View BuildView();

    void Titlebar(platform::Window& win, const View& v);
    void StatusPill(const View& v);
    void WindowControls(platform::Window& win);
    void PrimarySurface(const View& v);
    void TabBar(float x, float top, bool manual);
    void MemoryAuto(const View& v, float x, float top);
    void MemoryManual(const View& v, float x, float top);
    void WaitingCard(float x, float top);
    void UnsupportedCard(const View& v, float x, float top);
    void SettingsPopover();
    void DrawToast();

    void LoadConfig();
    void SaveConfig();
    void ApplyLaunchWithWindows(bool on);
    void PollHotkey();
    std::string HotkeyName() const;
    void SetToast(const std::string& msg);
};

} // namespace citron
