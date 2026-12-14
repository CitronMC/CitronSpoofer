// Citron Spoofer: Win32 borderless window + D3D11 device/swapchain.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d11.h>

namespace citron::platform {

// Posted to the owning UI thread to flip the window's taskbar visibility. WndProc performs the
// hide/style/frame-change/show sequence that makes Explorer re-evaluate the entry. wParam != 0 =
// hide from the taskbar (tool window); 0 = show (app window).
constexpr UINT WM_CITRON_TASKBARHIDE = WM_APP + 0x21;

struct Window {
    HWND                    hwnd       = nullptr;
    ID3D11Device*           device     = nullptr;
    ID3D11DeviceContext*    context    = nullptr;
    IDXGISwapChain*         swapchain  = nullptr;
    ID3D11RenderTargetView* rtv        = nullptr;
    int  width  = 0;
    int  height = 0;
    int  designWidth  = 0;                 // fixed UI canvas used for proportional resizing
    int  designHeight = 0;
    float scale = 1.f;                     // current client size / design size
    float appliedDpi = 1.f;                // monitor DPI factor the current size is based on; the
                                           // main loop rescales the window when the monitor's DPI
                                           // no longer matches (moves, monitor swaps, settings)
    bool wantClose = false;

    // Live resize: Windows runs an internal modal loop while the user drags a border, so the main
    // render loop is blocked and the layered surface would only recomposite on release ("blind"
    // resize).  The app registers a frame callback the WndProc fires on every WM_SIZE during that
    // loop, repainting the UI at the new size in real time.  inSizeMove brackets the modal drag.
    bool  inSizeMove = false;
    void* frameCtx   = nullptr;
    void  (*onFrame)(Window&, void*) = nullptr;

    // Per-pixel alpha compositing (UpdateLayeredWindow): the backbuffer is copied to a
    // CPU-readable staging texture each frame, premultiplied into a DIB with antialiased
    // rounded corners, and pushed to the layered window.  Gives smooth (non-jagged)
    // corners on Win10/11 and preserves uniform opacity via ULW's constant alpha.
    ID3D11Texture2D* staging = nullptr;   // CPU-read copy of the backbuffer
    HDC              memDC   = nullptr;    // DIB device context for ULW
    void*            dib     = nullptr;    // HBITMAP (DIB section)
    void*            dibBits = nullptr;    // top-down BGRA pixels
    int   layW = 0, layH = 0;              // size staging/DIB were built for
    float cornerR   = 0.f;                 // scaled antialiased corner radius
    float baseCornerR = 0.f;               // radius at the design size
    int   constAlpha = 255;                // uniform window opacity (ULW SourceConstantAlpha)
    bool  perPixelAlpha = false;           // honour the backbuffer's alpha channel (overlays);
                                           // false = opaque window, corners carved only
    bool  vsyncFlush = true;               // pace EndRender with DwmFlush; secondary windows
                                           // (ClickGUI) disable it so one loop waits only once
};

// width/height are the DESIGN canvas size; initialScale pre-scales the physical
// window (e.g. the monitor's DPI factor) so the client opens at its intended
// visual size on high-DPI displays and renders crisp from the first frame.
bool Init(Window& w, int width, int height, const wchar_t* title, float cornerRadius,
          float initialScale = 1.f);
// Bring the already-running main window forward. Used by the process-wide single-instance guard;
// class lookup still works when Taskbar Hide has changed the window to WS_EX_TOOLWINDOW.
bool ActivateExistingInstance(unsigned waitMs = 0);

// Is the foreground window Bedrock itself?
//
// `gamePid` is the attached Minecraft process id, or 0 when nothing is attached.
//
// Deliberately strict, because everything that sends synthetic input keys off this: a title
// containing "Minecraft" proves nothing on its own, and treating it as proof let the auto-clicker
// fire into a browser tab, a Discord server or an Explorer folder that happened to be named after
// the game.  Java is excluded outright (Citron is Bedrock-only), and the UWP title match is
// accepted only from ApplicationFrameHost, which is the one process that legitimately presents
// Bedrock's window.  Anything unidentifiable is false.
bool ForegroundIsBedrock(unsigned long gamePid);
bool Pump(Window& w);                 // process messages; false => quit requested
void BeginRender(Window& w, const float clearRGBA[4]);  // bind RTV + clear
void EndRender(Window& w);                              // composite to the layered window
void Shutdown(Window& w);

// The ImGui context the MAIN window's WndProc must route input into.  Windows with
// their own contexts (the ClickGUI overlay) switch contexts in their own WndProcs;
// registering the main one here keeps a re-entrant message (e.g. a synchronous
// WM_SIZE while the overlay's context is current) from polluting the wrong context.
void SetWndProcImGuiContext(void* imguiContext);

void BeginDrag(Window& w);            // start moving the borderless window
void Minimize(Window& w);
void Close(Window& w);

// Window opacity 0..255 (255 = opaque) via layered-window alpha. Keeps DWM rounded
// corners + normal dragging. (The trailing bool is a legacy no-op, kept for callers.)
void SetTranslucency(Window& w, int alpha, bool /*legacy*/);

} // namespace citron::platform
