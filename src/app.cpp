#include "citron/app.h"
#include "citron/widgets.h"
#include "citron/logo.h"
#include "citron/paths.h"
#include "citron/gear_path.h"
#include "citron/icons_path.h"
#include "imgui_internal.h"
#include <windows.h>
#include <shellapi.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

using namespace citron;
using namespace citron::layout;

namespace {

ImU32 kAmber = IM_COL32(0xe5, 0xc1, 0x5a, 0xff);   // #e5c15a "not supported"

const char* kUrlGithub  = "https://github.com/CitronMC/CitronSpoofer";
const char* kUrlDiscord = "https://discord.gg/y3MVspPzKQ";
const char* kUrlKofi    = "https://ko-fi.com/center2055";

unsigned long long NowMs() {
    using namespace std::chrono;
    return (unsigned long long)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

bool Contains(ImVec2 a, ImVec2 b) {
    ImVec2 m = ImGui::GetIO().MousePos;
    ImVec2 sa = cui::S(a), sb = cui::S(b);
    return m.x >= sa.x && m.x < sb.x && m.y >= sa.y && m.y < sb.y;
}

// A rounded action button. Returns true when clicked (only for the interactive kind).
enum class Btn { Primary, Busy, Disabled };
bool Button(const char* id, ImVec2 tl, float w, float h, const char* label, Btn kind) {
    ImVec2 a = tl, b(tl.x + w, tl.y + h);
    cui::Hit hit = (kind == Btn::Primary) ? cui::Item(id, a, b) : cui::Hit{};
    switch (kind) {
        case Btn::Primary:
            cui::Rect(a, b, hit.hovered ? IM_COL32(0xd4, 0xf7, 0x55, 0xff) : Accent(), 8.f);
            cui::TextBox(Font::Body, 15.f, a, b, IM_COL32(0x10, 0x14, 0x0b, 0xff), label, 0.5f, 0.5f);
            break;
        case Btn::Busy:
            cui::Rect(a, b, AccentA(0.28f), 8.f);
            cui::TextBox(Font::Body, 15.f, a, b, Accent(), label, 0.5f, 0.5f);
            break;
        case Btn::Disabled:
            cui::Rect(a, b, IM_COL32(0xff, 0xff, 0xff, 0x0a), 8.f);
            cui::TextBox(Font::Body, 15.f, a, b, col::TextFaint, label, 0.5f, 0.5f);
            break;
    }
    return hit.clicked;
}

// Small 28px icon slot; returns the hit. Hover paints a white .06 rounded square.
cui::Hit IconSlot(const char* id, ImVec2 center) {
    const float R = 14.f;
    cui::Hit h = cui::Item(id, ImVec2(center.x - R, center.y - R), ImVec2(center.x + R, center.y + R));
    if (h.hovered) cui::Rect(ImVec2(center.x - R, center.y - R), ImVec2(center.x + R, center.y + R),
                             IM_COL32(0xff, 0xff, 0xff, 0x10), 6.f);
    return h;
}

// Draw a flattened Lucide glyph (tools/gen_icons.py) centred on `c` at `px`. Each subpath keeps its
// own closed flag, because these are open strokes rather than filled outlines.
void DrawGlyph(const icons::Glyph& g, ImVec2 c, float px, ImU32 col) {
    const float s = px / icons::kViewBox;
    const float th = (icons::kStroke * s) < 1.2f ? 1.2f : icons::kStroke * s;
    ImDrawList* dl = cui::DL();
    const ImVec2 o = cui::S(ImVec2(c.x - px * 0.5f, c.y - px * 0.5f));
    for (int i = 0; i < g.strokeCount; ++i) {
        const icons::Stroke& st = g.strokes[i];
        for (int k = 0; k < st.count; ++k)
            dl->PathLineTo(ImVec2(o.x + st.pts[k][0] * s, o.y + st.pts[k][1] * s));
        dl->PathStroke(col, st.closed ? ImDrawFlags_Closed : 0, th);
    }
    for (int i = 0; i < g.circleCount; ++i) {
        const icons::Circle& ci = g.circles[i];
        dl->AddCircle(ImVec2(o.x + ci.cx * s, o.y + ci.cy * s), ci.r * s, col, 20, th);
    }
}

void IconCopy(ImVec2 c, ImU32 col)          { DrawGlyph(icons::kCopy, c, 16.f, col); }
void IconEye(ImVec2 c, ImU32 col, bool off) { DrawGlyph(off ? icons::kEyeOff : icons::kEye, c, 16.f, col); }

// The real Lucide "settings" gear, stroked from its flattened SVG outline (see tools/gen_gear.py).
// Approximating it with a ring and radial teeth looked like a blob at this size.
void IconGear(ImVec2 c, float px, ImU32 col) {
    const float s = px / gear::kViewBox;
    ImDrawList* dl = cui::DL();
    const ImVec2 o = cui::S(ImVec2(c.x - px * 0.5f, c.y - px * 0.5f));
    const int n = (int)(sizeof(gear::kOutline) / sizeof(gear::kOutline[0]));
    for (int i = 0; i < n; ++i)
        dl->PathLineTo(ImVec2(o.x + gear::kOutline[i][0] * s, o.y + gear::kOutline[i][1] * s));
    dl->PathStroke(col, ImDrawFlags_Closed, gear::kStroke * s);
    dl->AddCircle(ImVec2(o.x + 12.f * s, o.y + 12.f * s), gear::kHubR * s, col, 20, gear::kStroke * s);
}

void IconRefresh(ImVec2 c, float px, ImU32 col) { DrawGlyph(icons::kRefresh, c, px, col); }

std::string ClipboardText() {
    std::string out;
    if (!OpenClipboard(nullptr)) return out;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* w = (const wchar_t*)GlobalLock(h)) {
            int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
            if (n > 0) { out.resize(n - 1); WideCharToMultiByte(CP_UTF8, 0, w, -1, out.data(), n, nullptr, nullptr); }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}

bool IsModifierVk(int vk) {
    return vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU ||
           vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_LSHIFT || vk == VK_RSHIFT ||
           vk == VK_LMENU || vk == VK_RMENU || vk == VK_LWIN || vk == VK_RWIN;
}

// A printable name for a virtual key. GetKeyNameText is LOCALISED, so on this machine it can hand
// back bytes the font atlas has no glyph for; anything outside plain ASCII falls back to a number.
std::string KeyLabel(int vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, (char)vk);
    if (vk >= VK_F1 && vk <= VK_F24) { char b[8]; std::snprintf(b, sizeof(b), "F%d", vk - VK_F1 + 1); return b; }
    switch (vk) {
        case VK_SPACE:  return "Space";
        case VK_TAB:    return "Tab";
        case VK_RETURN: return "Enter";
        case VK_BACK:   return "Backspace";
        case VK_INSERT: return "Insert";
        case VK_DELETE: return "Delete";
        case VK_HOME:   return "Home";
        case VK_END:    return "End";
        case VK_PRIOR:  return "PageUp";
        case VK_NEXT:   return "PageDown";
        case VK_LEFT:   return "Left";
        case VK_RIGHT:  return "Right";
        case VK_UP:     return "Up";
        case VK_DOWN:   return "Down";
        case VK_XBUTTON1: return "Mouse4";
        case VK_XBUTTON2: return "Mouse5";
        case VK_CONTROL:  return "Ctrl";
        case VK_SHIFT:    return "Shift";
        case VK_MENU:     return "Alt";
        default: break;
    }
    const UINT sc = MapVirtualKeyA((UINT)vk, MAPVK_VK_TO_VSC);
    char name[64] = {};
    if (sc && GetKeyNameTextA((LONG)(sc << 16), name, sizeof(name)) && name[0]) {
        bool ascii = true;
        for (const char* p = name; *p; ++p)
            if ((unsigned char)*p > 0x7E || (unsigned char)*p < 0x20) { ascii = false; break; }
        if (ascii) return name;
    }
    char b[16]; std::snprintf(b, sizeof(b), "Key %d", vk);
    return b;
}

std::string Mask(const std::string& id) {
    if (id.size() < 8) return id;
    return id.substr(0, 4) + std::string(id.size() - 8, '*') + id.substr(id.size() - 4);
}

} // namespace

// ── per-frame view model ─────────────────────────────────────────────────────
struct App::View {
    enum class Pill { Connected, Searching, Unsupported } pill = Pill::Searching;
    bool showTooltip = false;
    std::string tooltip;
    enum class Surface { Auto, Manual, Waiting, Unsupported } surface = Surface::Waiting;
    std::string currentId;           // already masked if hidden
    bool idHidden = false;           // drives the eye / eye-off glyph, so a forced scene matches its id
    bool autoToggle = true;
    std::string autoStatus;
    std::string newId, applyLabel = "Apply spoof";
    std::string resultText;
    bool resultWarn = false, zero = false, sweeping = false;
    bool settingsOpen = false;
};

App::View App::BuildView() {
    View v;
    v.settingsOpen = settingsOpen_;
    v.autoToggle   = engine_.AutoJoin();

    if (scene_ == Scene::Live) {
        spoof::Snapshot s = engine_.Get();
        const bool running = s.attach != spoof::Attach::NotRunning;
        v.sweeping = s.sweeping;

        if (s.attach == spoof::Attach::Ready) {
            v.pill = View::Pill::Connected;
            v.tooltip = "Minecraft " + (s.version.empty() ? std::string("unknown") : s.version) + ", attached";
        } else if (s.attach == spoof::Attach::Unsupported) {
            v.pill = View::Pill::Unsupported;
            v.tooltip = "Minecraft " + s.version + ", needs an update";
        } else {
            v.pill = View::Pill::Searching;
            v.tooltip = s.attach == spoof::Attach::NoAccess ? "Running, but could not attach. Run as administrator."
                                                            : "Minecraft is not running";
        }

        if (!running)                                    v.surface = View::Surface::Waiting;
        else if (s.attach == spoof::Attach::Unsupported) v.surface = View::Surface::Unsupported;
        else v.surface = manualTab_ ? View::Surface::Manual : View::Surface::Auto;

        std::string cur = s.applied && !s.spoofedId.empty() ? s.spoofedId : s.originalId;
        v.currentId  = cur.empty() ? std::string("reading...") : (hideId_ ? Mask(cur) : cur);
        v.idHidden   = hideId_;
        v.autoStatus = s.sweeping ? "Sweeping memory..." : (s.statusLine.empty() ? "Ready" : s.statusLine);
        v.newId      = manualBuf_;
        v.resultText = s.resultText;
        v.resultWarn = s.resultWarn;
        v.zero       = s.resultWarn && s.lastMatches == 0;
        v.applyLabel = v.zero ? "Apply again" : "Apply spoof";
    } else {
        // ── forced design scenes (headless capture; no Minecraft required) ──
        const std::string cur = "3e6a1f9c0b7d4e25a8c1f06b9d3e7a42";
        const bool waiting = scene_ == Scene::Waiting;
        v.pill = waiting ? View::Pill::Searching
                         : (scene_ == Scene::Unsupported ? View::Pill::Unsupported : View::Pill::Connected);
        v.showTooltip = scene_ == Scene::Hover;
        v.tooltip = "Minecraft 1.26.45.01, attached";
        if (scene_ == Scene::Unsupported) v.tooltip = "Minecraft 1.27.0.22, needs an update";
        if (waiting) v.tooltip = "Minecraft is not running";

        const bool manual = scene_ == Scene::Manual || scene_ == Scene::ManualApplied ||
                            scene_ == Scene::Zero || scene_ == Scene::Hidden;
        if (waiting) v.surface = View::Surface::Waiting;
        else if (scene_ == Scene::Unsupported) v.surface = View::Surface::Unsupported;
        else v.surface = manual ? View::Surface::Manual : View::Surface::Auto;

        v.currentId  = scene_ == Scene::Hidden ? Mask(cur) : cur;
        v.idHidden   = scene_ == Scene::Hidden;
        v.autoStatus = scene_ == Scene::AutoApplied ? "Spoof applied to 248 copies, reconnect to use it"
                                                    : "Ready, no ID applied yet";
        v.newId      = "7f3a9c1e5b2d48e0a6c4f19b3d7e2a58";
        if (scene_ == Scene::ManualApplied) v.resultText = "Spoof applied to 248 copies, reconnect to use it";
        if (scene_ == Scene::Zero) {
            v.resultText = "Current ID not found in memory";
            v.resultWarn = true; v.zero = true; v.applyLabel = "Apply again";
        }
        v.settingsOpen = scene_ == Scene::Settings || scene_ == Scene::UpdateAvailable ||
                         scene_ == Scene::UpdateDownloading || scene_ == Scene::UpdateReady ||
                         scene_ == Scene::UpdateFailed;
    }
    return v;
}

// ── lifecycle ────────────────────────────────────────────────────────────────
void App::Init() {
    LoadConfig();
    manualBuf_ = spoof::GenerateDeviceId();
    engine_.SetAutoJoin(true);   // keep one id pinned; the first write still needs an explicit Spoof now
    engine_.Start();
}

void App::Shutdown() {
    SaveConfig();
    engine_.Stop();
}

void App::Render(platform::Window& win) {
    hwnd_ = win.hwnd;
    PollHotkey();

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);   // fixed design canvas; framebuffer scaling handles resize
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground;
    ImGui::Begin("##spoofer", nullptr, flags);
    cui::Begin(ImGui::GetWindowPos());

    cui::Rect(ImVec2(0, 0), ImVec2(WinW, WinH), col::WindowBg, CornerR);
    cui::RectBorder(ImVec2(0, 0), ImVec2(WinW, WinH), col::CardBorder, CornerR, 1.f);

    View v = BuildView();
    Titlebar(win, v);
    PrimarySurface(v);
    if (v.settingsOpen) SettingsPopover();
    DrawToast();

    ImGui::End();
    ImGui::PopStyleVar(2);
}

// ── titlebar: wordmark + product marker + status pill + controls ─────────────
void App::Titlebar(platform::Window& win, const View& v) {
    float cy = TitleH * 0.5f;
    // Citron wordmark, then the "Spoofer" product marker, matching the Citron Launcher lockup.
    float logoX = 20.f, logoH = 18.f, logoW = logoH * LogoAspect();
    if (LogoReady())
        cui::DL()->AddImage(LogoTex(), cui::S(ImVec2(logoX, cy - logoH / 2)),
                            cui::S(ImVec2(logoX + logoW, cy + logoH / 2)),
                            ImVec2(0, 0), ImVec2(1, 1), col::TextHi);
    cui::Text(Font::Body, 13.5f, ImVec2(logoX + logoW + 11.f, cy - 8.f), col::TextDim, "Spoofer");

    cui::Line(ImVec2(0, TitleH), ImVec2(WinW, TitleH), col::HairlineW, 1.f);

    StatusPill(v);
    WindowControls(win);
}

void App::StatusPill(const View& v) {
    ImU32 dot; const char* label;
    switch (v.pill) {
        case View::Pill::Connected:   dot = Accent();    label = "Connected"; break;
        case View::Pill::Unsupported: dot = kAmber;      label = "Unsupported"; break;
        default:                      dot = col::Danger; label = "Searching"; break;
    }
    const float h = 26.f, cy = TitleH * 0.5f;
    const float padX = 12.f, dotR = 3.5f, gap = 8.f;
    float textW = cui::Measure(Font::MonoSm, 12.f, label).x;
    float w = padX + dotR * 2 + gap + textW + padX;
    float gearLeft = WinW - 12.f - 28.f - 4.f - 28.f - 8.f - 28.f;
    float x = gearLeft - 10.f - w;
    float y = cy - h / 2;
    cui::Rect(ImVec2(x, y), ImVec2(x + w, y + h), col::ChipBg, h * 0.5f);
    cui::RectBorder(ImVec2(x, y), ImVec2(x + w, y + h), col::ChipBorder, h * 0.5f, 1.f);
    cui::CircleF(ImVec2(x + padX + dotR, cy), dotR, dot);
    cui::Text(Font::MonoSm, 12.f, ImVec2(x + padX + dotR * 2 + gap, cy - 6.f), col::TextBody, label);

    cui::Hit hit = cui::Item("pill", ImVec2(x, y), ImVec2(x + w, y + h));
    if ((v.showTooltip || hit.hovered) && !v.tooltip.empty()) {
        float tw = cui::Measure(Font::BodySm, 12.5f, v.tooltip.c_str()).x + 22.f;
        float tx = x + w - tw, ty = y + h + 6.f;
        if (tx < 8) tx = 8;
        cui::Rect(ImVec2(tx, ty), ImVec2(tx + tw, ty + 28.f), IM_COL32(0x15, 0x1a, 0x10, 0xff), 7.f);
        cui::RectBorder(ImVec2(tx, ty), ImVec2(tx + tw, ty + 28.f), col::InsetBorder, 7.f, 1.f);
        cui::Text(Font::BodySm, 12.5f, ImVec2(tx + 11, ty + 8), col::TextBody, v.tooltip.c_str());
    }
}

void App::WindowControls(platform::Window& win) {
    float cy = TitleH * 0.5f;
    const float BS = 28.f;
    float closeX = WinW - 12.f - BS;
    float minX   = closeX - 4.f - BS;
    float gearX  = minX - 8.f - BS;

    cui::AllowOverlap();
    cui::Hit bar = cui::Item("titlebar", ImVec2(0, 0), ImVec2(WinW, TitleH));

    cui::Hit hg = cui::Item("gear", ImVec2(gearX, cy - BS / 2), ImVec2(gearX + BS, cy + BS / 2));
    if (hg.hovered || settingsOpen_)
        cui::Rect(ImVec2(gearX, cy - BS/2), ImVec2(gearX + BS, cy + BS/2), IM_COL32(0xff,0xff,0xff,0x10), 6.f);
    IconGear(ImVec2(gearX + BS/2, cy), 18.f, (hg.hovered || settingsOpen_) ? col::TextBody : col::TextDim);
    if (hg.clicked) settingsOpen_ = !settingsOpen_;

    cui::Hit hm = cui::Item("win_min", ImVec2(minX, cy - BS/2), ImVec2(minX + BS, cy + BS/2));
    if (hm.hovered) cui::Rect(ImVec2(minX, cy - BS/2), ImVec2(minX+BS, cy+BS/2), col::InsetBg, 6.f);
    cui::IconMinimize(ImVec2(minX + BS/2, cy + 1), 12.f, hm.hovered ? col::TextBody : col::TextDim);

    cui::Hit hc = cui::Item("win_close", ImVec2(closeX, cy - BS/2), ImVec2(closeX + BS, cy + BS/2));
    if (hc.hovered) cui::Rect(ImVec2(closeX, cy-BS/2), ImVec2(closeX+BS, cy+BS/2), IM_COL32(0xff,0x50,0x50,0x29), 6.f);
    cui::IconClose(ImVec2(closeX + BS/2, cy), 12.f, hc.hovered ? col::Danger : col::TextDim);

    if (hm.clicked)      platform::Minimize(win);
    else if (hc.clicked) platform::Close(win);
    else if (bar.clicked && !settingsOpen_) {
        platform::BeginDrag(win);
        ImGui::GetIO().AddMouseButtonEvent(0, false);
        ImGui::ClearActiveID();
    }
}

// ── primary surface ──────────────────────────────────────────────────────────
void App::PrimarySurface(const View& v) {
    // No card. There is only one panel, so boxing it off from nothing just drew a border and a second
    // background colour around the whole window's content; the content now sits on the window itself.
    const float ix = 28.f, iy = TitleH + 24.f;
    if (v.surface == View::Surface::Waiting)     { WaitingCard(ix, iy); return; }
    if (v.surface == View::Surface::Unsupported) { UnsupportedCard(v, ix, iy); return; }

    // Drive the switch from the VIEW, never the member: a forced --scene sets the surface without
    // touching manualTab_, so reading the member made every manual scene render the auto panel.
    const bool wantManual = v.surface == View::Surface::Manual;
    TabBar(ix, iy, wantManual);

    // Only the body animates. It slides a little and crosses through the window background, swapping
    // panels at the midpoint so just one is ever drawn (two at once would fight over hit testing).
    const float bodyTop = iy + 30.f;
    const float phase   = cui::Anim("tabPhase", wantManual ? 1.f : 0.f, 18.f);
    const bool  manual  = phase >= 0.5f;
    const float vis     = std::fabs(phase - 0.5f) * 2.f;              // 1 settled, 0 at the swap
    const float slide   = (manual ? (1.f - phase) : -phase) * 44.f;

    if (manual) MemoryManual(v, ix + slide, bodyTop);
    else        MemoryAuto(v, ix + slide, bodyTop);

    // The content sits directly on the window, so painting the background over it at 1-vis is a real
    // cross-fade without threading an alpha argument through every draw call.
    const int fade = (int)((1.f - vis) * 255.f);
    if (fade > 2)
        cui::Rect(ImVec2(2, bodyTop - 10), ImVec2(WinW - 2, WinH - 2),
                  (col::WindowBg & 0x00FFFFFFu) | ((ImU32)fade << 24));
}

// heading plus the Auto | Manual tab switch on the right
// Heading plus the Auto | Manual switch. Drawn outside the animated body, so the control you just
// clicked stays still while the panel beneath it transitions.
void App::TabBar(float x, float top, bool manual) {
    cui::Text(Font::Title, 15.f, ImVec2(x, top), col::TextName, "Device ID");
    const float tabsRight = WinW - 28.f;
    const float mW = cui::Measure(Font::BodySm, 13.f, "Manual").x;
    const float aW = cui::Measure(Font::BodySm, 13.f, "Auto").x;
    const float manX = tabsRight - mW, divX = manX - 14.f, autX = divX - 14.f - aW;
    if (cui::Item("tabAuto", ImVec2(autX, top - 2), ImVec2(autX + aW, top + 16)).clicked) manualTab_ = false;
    cui::Text(Font::BodySm, 13.f, ImVec2(autX, top), manual ? col::TextDim : col::TextName, "Auto");
    cui::Line(ImVec2(divX, top + 1), ImVec2(divX, top + 13), col::HairlineW, 1.f);
    if (cui::Item("tabManual", ImVec2(manX, top - 2), ImVec2(manX + mW, top + 16)).clicked) manualTab_ = true;
    cui::Text(Font::BodySm, 13.f, ImVec2(manX, top), manual ? col::TextName : col::TextDim, "Manual");
}

void App::MemoryAuto(const View& v, float x, float top) {
    float y = top;
    if (cui::Toggle("autoTog", ImVec2(x, y), v.autoToggle)) engine_.SetAutoJoin(!v.autoToggle);
    cui::Text(Font::TitleLg, 17.f, ImVec2(x + 54, y - 2), col::TextName,
              v.autoToggle ? "Spoofing automatically" : "Auto spoof off");
    cui::Text(Font::Body, 13.f,
              ImVec2(x + 54 + cui::Measure(Font::TitleLg, 17.f, "Spoofing automatically").x + 14, y + 1),
              col::TextDim, "New ID on every server join");

    y += 42.f;
    cui::Text(Font::BodySm, 13.f, ImVec2(x, y), col::TextDim, "Current");
    y += 20.f;
    cui::Text(Font::Mono, 16.f, ImVec2(x, y), col::TextInput, v.currentId.c_str());
    float idW = cui::Measure(Font::Mono, 16.f, v.currentId.c_str()).x;
    float cxi = x + idW + 22.f;
    if (IconSlot("copyA", ImVec2(cxi, y + 6)).clicked) { ImGui::SetClipboardText(v.currentId.c_str()); SetToast("Copied ID"); }
    IconCopy(ImVec2(cxi, y + 6), col::TextDim);
    if (IconSlot("eyeA", ImVec2(cxi + 32, y + 6)).clicked) hideId_ = !hideId_;
    IconEye(ImVec2(cxi + 32, y + 6), col::TextDim, v.idHidden);

    y += 30.f;
    // While the sweep runs the status turns lime and the link is withheld, so a click always has a
    // visible consequence. The finished line carries the copy count, which is the actual proof.
    cui::Text(Font::Body, 14.f, ImVec2(x, y), v.sweeping ? Accent() : col::TextDim, v.autoStatus.c_str());
    float sW = cui::Measure(Font::Body, 14.f, v.autoStatus.c_str()).x;
    if (!v.sweeping) {
        cui::Hit sn = cui::Item("spoofNow", ImVec2(x + sW + 16, y - 2), ImVec2(x + sW + 16 + 70, y + 18));
        cui::Text(Font::BodySm, 13.f, ImVec2(x + sW + 16, y + 1), sn.hovered ? col::TextBody : col::TextMute, "Spoof now");
        cui::Line(ImVec2(x + sW + 16, y + 17),
                  ImVec2(x + sW + 16 + cui::Measure(Font::BodySm, 13.f, "Spoof now").x, y + 17),
                  IM_COL32(0x9a,0xa2,0x88,0x66), 1.f);
        if (sn.clicked) { engine_.SpoofNow(); SetToast("Sweeping memory..."); }
    }
}

void App::MemoryManual(const View& v, float x, float top) {
    float y = top;
    cui::Text(Font::BodySm, 13.f, ImVec2(x, y), col::TextDim, "Current");
    y += 20.f;
    cui::Text(Font::Mono, 16.f, ImVec2(x, y), col::TextInput, v.currentId.c_str());
    float idW = cui::Measure(Font::Mono, 16.f, v.currentId.c_str()).x;
    if (IconSlot("copyM", ImVec2(x + idW + 22, y + 6)).clicked) { ImGui::SetClipboardText(v.currentId.c_str()); SetToast("Copied ID"); }
    IconCopy(ImVec2(x + idW + 22, y + 6), col::TextDim);
    if (IconSlot("eyeM", ImVec2(x + idW + 54, y + 6)).clicked) hideId_ = !hideId_;
    IconEye(ImVec2(x + idW + 54, y + 6), col::TextDim, v.idHidden);

    y += 28.f;
    cui::Text(Font::BodySm, 13.f, ImVec2(x, y), col::TextDim, "New ID");
    y += 20.f;
    const float fw = 430.f, fh = 40.f;
    ImVec2 fa(x, y), fb(x + fw, y + fh);
    const bool valid = manualBuf_.size() == 32;
    cui::Rect(fa, fb, col::InsetBg, 8.f);
    cui::RectBorder(fa, fb, valid ? col::InsetBorder : IM_COL32(0xff,0x8a,0x8a,0x73), 8.f, 1.f);
    if (cui::Item("newIdField", fa, fb).clicked) editingField_ = true;
    if (editingField_) {
        ImGuiIO& io = ImGui::GetIO();
        for (int i = 0; i < io.InputQueueCharacters.Size; ++i) {
            const char c = (char)io.InputQueueCharacters[i];
            if (manualBuf_.size() >= 32) break;
            if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')) manualBuf_ += c;
            else if (c >= 'A' && c <= 'F') manualBuf_ += (char)(c + 32);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Backspace) && !manualBuf_.empty()) manualBuf_.pop_back();
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V)) manualBuf_ = spoof::SanitizeDeviceId(ClipboardText());
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A)) manualBuf_.clear();
    }
    cui::Text(Font::Mono, 16.f, ImVec2(x + 14, y + 11), col::TextInput, manualBuf_.c_str());
    if (editingField_ && (NowMs() / 500) % 2 == 0) {
        float cw = cui::Measure(Font::Mono, 16.f, manualBuf_.c_str()).x;
        cui::Line(ImVec2(x + 14 + cw + 1, y + 10), ImVec2(x + 14 + cw + 1, y + 30), col::TextInput, 1.f);
    }
    if (IconSlot("reroll", ImVec2(x + fw + 20, y + fh/2)).clicked) { manualBuf_ = spoof::GenerateDeviceId(); editingField_ = false; }
    IconRefresh(ImVec2(x + fw + 20, y + fh/2), 16.f, col::TextDim);

    // Apply sits on the field's own row. A separate row below it was most of this card's height.
    const bool busy = v.sweeping;
    if (Button("applyBtn", ImVec2(x + fw + 44, y), 150.f, fh, busy ? "Sweeping" : v.applyLabel.c_str(),
               busy ? Btn::Busy : (valid ? Btn::Primary : Btn::Disabled)) && valid && !busy) {
        editingField_ = false;
        engine_.ApplyManual(manualBuf_);
        SetToast("Sweeping memory...");
    }

    y += fh + 10.f;
    if (!valid) {
        cui::Text(Font::BodySm, 13.f, ImVec2(x, y), col::Danger,
                  (std::to_string(manualBuf_.size()) + " of 32 characters").c_str());
    } else if (!v.resultText.empty()) {
        cui::Text(Font::Body, 14.f, ImVec2(x, y), v.resultWarn ? kAmber : col::TextBody, v.resultText.c_str());
        if (v.zero) {
            const float rw = cui::Measure(Font::Body, 14.f, v.resultText.c_str()).x;
            if (cui::Item("refreshId", ImVec2(x + rw + 16, y - 2), ImVec2(x + rw + 16 + 74, y + 18)).clicked)
                manualBuf_ = spoof::GenerateDeviceId();
            cui::Text(Font::BodySm, 13.f, ImVec2(x + rw + 16, y + 1), col::TextMute, "Refresh ID");
        }
    }
}

void App::WaitingCard(float x, float top) {
    cui::Text(Font::Title, 15.f, ImVec2(x, top), col::TextName, "Device ID");
    cui::Text(Font::Display, 20.f, ImVec2(x, top + 26), col::TextName, "Minecraft is not running");
    cui::Text(Font::Body, 14.f, ImVec2(x, top + 58), col::TextDim,
              "Start the game and this attaches on its own.");
}

void App::UnsupportedCard(const View& v, float x, float top) {
    cui::Text(Font::Title, 15.f, ImVec2(x, top), col::TextName, "Device ID");
    const std::string head = "Not available on " +
        (v.tooltip.find("1.27") != std::string::npos ? std::string("1.27.0.22") : std::string("this build"));
    cui::Text(Font::Display, 20.f, ImVec2(x, top + 26), col::TextName, head.c_str());
    cui::Text(Font::Body, 14.f, ImVec2(x, top + 58), col::TextDim, "Memory spoofing needs an update for this version.");
}

// ── settings popover ─────────────────────────────────────────────────────────
void App::SettingsPopover() {
    const float w = 310.f, x = WinW - 12.f - w, y = 48.f;
    const float h = 6.f + 46.f * 2 + 58.f + 36.f;   // the update row is two lines; links need 36
    cui::Rect(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(0x12, 0x16, 0x0e, 0xff), 12.f);
    cui::RectBorder(ImVec2(x, y), ImVec2(x + w, y + h), col::InsetBorder, 12.f, 1.f);
    float px = x + 18.f, rw = x + w - 18.f;
    float ry = y + 6.f;
    auto rowLabel = [&](const char* s){ cui::Text(Font::Body, 14.f, ImVec2(px, ry + 14), col::TextBody, s); };

    // Capture runs before the chip is drawn so the new binding shows the same frame it is pressed.
    if (hotkeyListening_) {
        if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) {
            hotkeyVk_ = 0;                  // Escape clears the bind
            hotkeyMods_ = 0;
            hotkeyPendingMod_ = 0;
            hotkeyListening_ = false;
            SaveConfig();
        } else {
            auto bind = [&](int vk, int mods) {
                hotkeyVk_ = vk;
                hotkeyMods_ = mods;
                hotkeyPendingMod_ = 0;
                hotkeyListening_ = false;
                // The key may still be physically down. Seed the edge detector as already pressed so
                // choosing a bind does not itself spoof; it waits for a release first.
                hotkeyPrev_ = true;
                SaveConfig();
            };

            // Scan from 0x05 so Mouse4 / Mouse5 (XBUTTON1/2) can be bound. The three main mouse
            // buttons sit below that and are therefore skipped, which is deliberate: the click that
            // starts capture would otherwise bind itself instantly.
            int key = 0;
            for (int vk = 0x05; vk <= 0xFE && !key; ++vk)
                if (!IsModifierVk(vk) && (GetAsyncKeyState(vk) & 0x8000)) key = vk;

            if (key) {
                int mods = 0;
                if (GetAsyncKeyState(VK_CONTROL) & 0x8000) mods |= 1;
                if (GetAsyncKeyState(VK_SHIFT)   & 0x8000) mods |= 2;
                if (GetAsyncKeyState(VK_MENU)    & 0x8000) mods |= 4;
                bind(key, mods);
            } else {
                // A lone modifier becomes the bind itself, but only once RELEASED. Binding it the
                // moment it goes down would make Ctrl on the way to Ctrl+R bind Ctrl instead.
                const int held = (GetAsyncKeyState(VK_CONTROL) & 0x8000) ? VK_CONTROL
                               : (GetAsyncKeyState(VK_SHIFT)   & 0x8000) ? VK_SHIFT
                               : (GetAsyncKeyState(VK_MENU)    & 0x8000) ? VK_MENU : 0;
                if (held)                   hotkeyPendingMod_ = held;
                else if (hotkeyPendingMod_) bind(hotkeyPendingMod_, 0);
            }
        }
    }

    rowLabel("Spoof now hotkey");
    { const std::string hk = hotkeyListening_ ? std::string("Press a key") : HotkeyName();
      float cw = cui::Measure(Font::Mono, 12.f, hk.c_str()).x + 20.f;
      if (cw < 62.f) cw = 62.f;
      const float cx = rw - 40.f - 12.f - cw;
      const ImVec2 a(cx, ry + 11), b(cx + cw, ry + 35);
      cui::Hit hit = cui::Item("hkChip", a, b);
      cui::Rect(a, b, col::InsetBg, 7.f);
      cui::RectBorder(a, b, hotkeyListening_ ? AccentA(0.75f) : col::InsetBorder, 7.f, 1.f);
      cui::TextBox(Font::Mono, 12.f, a, b,
                   hotkeyListening_ ? Accent() : (hotkeyOn_ ? col::TextBody : col::TextFaint),
                   hk.c_str(), 0.5f, 0.5f);
      if (hit.clicked) { hotkeyListening_ = true; hotkeyPendingMod_ = 0; }
      if (cui::Toggle("hkTog", ImVec2(rw - 40, ry + 12), hotkeyOn_)) { hotkeyOn_ = !hotkeyOn_; SaveConfig(); } }
    ry += 46.f;

    rowLabel("Launch with Windows");
    if (cui::Toggle("lwTog", ImVec2(rw - 40, ry + 12), launchWithWin_)) {
        launchWithWin_ = !launchWithWin_; ApplyLaunchWithWindows(launchWithWin_); SaveConfig();
    }
    ry += 46.f;

    // Auto update: the switch, and a line saying what the updater has actually done, the same two
    // pieces as Citron Lite's row, because a silent updater cannot be told apart from a broken one.
    // A forced Update* scene stands in for the live state so every line can be captured headless.
    {
        using updater::Stage;
        updater::Status u = updater::Get();
        if (scene_ != Scene::Live) {
            u = updater::Status{};
            u.stage = Stage::UpToDate;
            if (scene_ == Scene::UpdateAvailable)   { u.stage = Stage::Available;   u.latest = "1.2.0"; }
            if (scene_ == Scene::UpdateDownloading) { u.stage = Stage::Downloading; u.latest = "1.2.0"; u.percent = 45; }
            if (scene_ == Scene::UpdateReady)       { u.stage = Stage::Ready;       u.latest = "1.2.0"; }
            if (scene_ == Scene::UpdateFailed)      { u.stage = Stage::Failed;      u.detail = "Could not reach the site"; }
        }
        cui::Text(Font::Body, 14.f, ImVec2(px, ry + 10), col::TextBody, "Auto update");
        const bool on = updater::Enabled();
        if (cui::Toggle("upTog", ImVec2(rw - 40, ry + 18), on)) updater::SetEnabled(!on);

        char line[96];
        const char* action = nullptr;
        switch (u.stage) {
            case Stage::Checking:    std::snprintf(line, sizeof line, "Checking for updates..."); break;
            case Stage::UpToDate:    std::snprintf(line, sizeof line, "v%s, up to date", kVersionName); action = "Check again"; break;
            case Stage::Available:   std::snprintf(line, sizeof line, "v%s is available", u.latest.c_str()); action = "Install"; break;
            case Stage::Downloading: std::snprintf(line, sizeof line, "Downloading v%s, %d%%", u.latest.c_str(), u.percent); break;
            case Stage::Ready:       std::snprintf(line, sizeof line, "v%s is ready", u.latest.c_str()); action = "Restart"; break;
            case Stage::Failed:      std::snprintf(line, sizeof line, "%s", u.detail.empty() ? "Update check failed" : u.detail.c_str()); action = "Retry"; break;
            default:                 std::snprintf(line, sizeof line, "Not checked yet"); action = "Check now"; break;
        }
        // The two states that want the user to do something are the two that get the accent.
        const bool wants = u.stage == Stage::Available || u.stage == Stage::Ready;
        const float fs = 12.5f, gap = 10.f, ty = ry + 32.f;
        const float budget = rw - 40.f - 14.f - px;          // everything left of the toggle
        std::string shown = line;
        // Never run under the toggle: drop the action first, then shorten the line itself.
        const float actW = action ? cui::Measure(Font::BodySm, fs, action).x : 0.f;
        if (action && cui::Measure(Font::BodySm, fs, shown.c_str()).x + gap + actW > budget) action = nullptr;
        if (cui::Measure(Font::BodySm, fs, shown.c_str()).x > budget) {
            while (shown.size() > 1 && cui::Measure(Font::BodySm, fs, (shown + "...").c_str()).x > budget)
                shown.pop_back();
            shown += "...";
        }
        cui::Text(Font::BodySm, fs, ImVec2(px, ty), wants ? Accent() : col::TextDim, shown.c_str());
        if (action) {
            const float ax = px + cui::Measure(Font::BodySm, fs, shown.c_str()).x + gap;
            cui::Hit ah = cui::Item("upAct", ImVec2(ax, ty - 3), ImVec2(ax + actW, ty + 18));
            cui::Text(Font::BodySm, fs, ImVec2(ax, ty), ah.hovered ? col::TextHi : col::TextBody, action);
            cui::Line(ImVec2(ax, ty + 16), ImVec2(ax + actW, ty + 16), IM_COL32(0x9a,0xa2,0x88,0x55), 1.f);
            if (ah.clicked) {
                if (u.stage == Stage::Available) updater::InstallNow();
                // Quitting is what applies it: the copy just launched is waiting on this process.
                else if (u.stage == Stage::Ready) { if (updater::RestartToApply()) PostQuitMessage(0); }
                else updater::CheckNow();
            }
        }
    }
    ry += 58.f;

    // links, same set the Citron Launcher carries
    cui::Line(ImVec2(px, ry - 2), ImVec2(rw, ry - 2), col::HairlineW, 1.f);
    struct Link { const char* label; const char* url; };
    const Link links[] = { { "GitHub", kUrlGithub }, { "Discord", kUrlDiscord }, { "Ko-fi", kUrlKofi } };
    float lx = px;
    for (int i = 0; i < (int)(sizeof(links) / sizeof(links[0])); ++i) {
        const float lw = cui::Measure(Font::BodySm, 13.f, links[i].label).x;
        cui::Hit lh = cui::Item(links[i].label, ImVec2(lx, ry + 6), ImVec2(lx + lw, ry + 26));
        cui::Text(Font::BodySm, 13.f, ImVec2(lx, ry + 9), lh.hovered ? col::TextBody : col::TextMute, links[i].label);
        cui::Line(ImVec2(lx, ry + 25), ImVec2(lx + lw, ry + 25), IM_COL32(0x9a,0xa2,0x88,0x55), 1.f);
        if (lh.clicked) ShellExecuteA(nullptr, "open", links[i].url, nullptr, nullptr, SW_SHOWNORMAL);
        lx += lw + 22.f;
    }

    // Close on a click outside the panel. A full-window scrim ITEM used to do this, but it was
    // registered before the controls above, so it swallowed every click aimed at a toggle and the
    // whole popup closed instead. A plain bounds test cannot steal input. The gear is excluded
    // because it already owns the open/close toggle.
    const float BS = 28.f, cy = TitleH * 0.5f;
    const float gearX = WinW - 12.f - BS - 4.f - BS - 8.f - BS;
    const bool overGear = Contains(ImVec2(gearX, cy - BS / 2), ImVec2(gearX + BS, cy + BS / 2));
    if (ImGui::IsMouseClicked(0) && !overGear && !Contains(ImVec2(x, y), ImVec2(x + w, y + h))) {
        settingsOpen_ = false;
        hotkeyListening_ = false;   // a click elsewhere abandons an in-progress capture
    }
}

void App::DrawToast() {
    if (toast_.empty() || NowMs() > toastUntil_) { toast_.clear(); return; }
    float tw = cui::Measure(Font::Body, 14.f, toast_.c_str()).x + 32.f;
    float x = (WinW - tw) / 2, y = WinH - 40.f;
    cui::Rect(ImVec2(x, y), ImVec2(x + tw, y + 34), IM_COL32(0x15, 0x1a, 0x10, 0xff), 8.f);
    cui::RectBorder(ImVec2(x, y), ImVec2(x + tw, y + 34), col::InsetBorder, 8.f, 1.f);
    cui::TextBox(Font::Body, 14.f, ImVec2(x, y), ImVec2(x + tw, y + 34), col::TextBody, toast_.c_str(), 0.5f, 0.5f);
}

// ── helpers ──────────────────────────────────────────────────────────────────
void App::SetToast(const std::string& msg) { toast_ = msg; toastUntil_ = NowMs() + 2000; }

std::string App::HotkeyName() const {
    if (hotkeyVk_ == 0) return "None";
    std::string s;
    if (hotkeyMods_ & 1) s += "Ctrl + ";
    if (hotkeyMods_ & 2) s += "Shift + ";
    if (hotkeyMods_ & 4) s += "Alt + ";
    return s + KeyLabel(hotkeyVk_);
}

void App::PollHotkey() {
    // Never fire while the bind is being captured, or pressing the new key would also spoof.
    if (!hotkeyOn_ || hotkeyVk_ == 0 || hotkeyListening_) { hotkeyPrev_ = false; return; }
    bool ctrl  = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    bool shift = (GetAsyncKeyState(VK_SHIFT)   & 0x8000) != 0;
    bool alt   = (GetAsyncKeyState(VK_MENU)    & 0x8000) != 0;
    // When the bind IS a modifier, that key being down is the press itself, not an extra modifier,
    // so a bare Alt bind could otherwise never match its own requirement of Alt being up.
    if (hotkeyVk_ == VK_CONTROL) ctrl  = false;
    if (hotkeyVk_ == VK_SHIFT)   shift = false;
    if (hotkeyVk_ == VK_MENU)    alt   = false;
    // Exact match, so a bare R does not fire a binding of Ctrl+R and vice versa.
    const bool modsOk = ctrl == !!(hotkeyMods_ & 1) && shift == !!(hotkeyMods_ & 2) && alt == !!(hotkeyMods_ & 4);
    const bool down = modsOk && (GetAsyncKeyState(hotkeyVk_) & 0x8000) != 0;
    if (down && !hotkeyPrev_) { engine_.SpoofNow(); SetToast("Sweeping memory..."); }
    hotkeyPrev_ = down;
}

void App::ApplyLaunchWithWindows(bool on) {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS)
        return;
    if (on) {
        wchar_t path[MAX_PATH] = {};
        const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
        if (n && n < MAX_PATH) {
            // Quoted: an unquoted Run entry under a folder with a space in its name is split at the
            // space, so Windows tries C:\Program.exe and the like before the real path.
            const std::wstring command = L"\"" + std::wstring(path) + L"\"";
            RegSetValueExW(k, L"CitronSpoofer", 0, REG_SZ, (const BYTE*)command.c_str(),
                           (DWORD)((command.size() + 1) * sizeof(wchar_t)));
        }
    } else {
        RegDeleteValueW(k, L"CitronSpoofer");
    }
    RegCloseKey(k);
}

void App::LoadConfig() {
    FILE* f = std::fopen(paths::ConfigPath().c_str(), "r");
    if (!f) return;
    char line[256];
    while (std::fgets(line, sizeof(line), f)) {
        int val = 0; char key[64];
        if (std::sscanf(line, "%63[^=]=%d", key, &val) == 2) {
            const std::string k = key;
            if (k == "hotkey")             hotkeyOn_ = val;
            else if (k == "hotkeyVk")      hotkeyVk_ = val;
            else if (k == "hotkeyMods")    hotkeyMods_ = val;
            else if (k == "launchWithWin") launchWithWin_ = val;
            else if (k == "hideId")        hideId_ = val;
        }
    }
    std::fclose(f);
}

void App::SaveConfig() {
    FILE* f = std::fopen(paths::ConfigPath().c_str(), "w");
    if (!f) return;
    std::fprintf(f, "hotkey=%d\n", hotkeyOn_ ? 1 : 0);
    std::fprintf(f, "hotkeyVk=%d\n", hotkeyVk_);
    std::fprintf(f, "hotkeyMods=%d\n", hotkeyMods_);
    std::fprintf(f, "launchWithWin=%d\n", launchWithWin_ ? 1 : 0);
    std::fprintf(f, "hideId=%d\n", hideId_ ? 1 : 0);
    std::fclose(f);
}
