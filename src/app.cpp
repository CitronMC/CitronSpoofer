#include "citron/app.h"
#include "citron/widgets.h"
#include "citron/logo.h"
#include "citron/paths.h"
#include "citron/gear_path.h"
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
constexpr float kPi = 3.14159265f;

const char* kUrlGithub  = "https://github.com/center2055/CitronSpoofer";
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

void IconCopy(ImVec2 c, ImU32 col) {
    cui::RectBorder(ImVec2(c.x - 1, c.y - 1), ImVec2(c.x + 6, c.y + 6), col, 2.f, 1.4f);
    cui::RectBorder(ImVec2(c.x - 6, c.y - 6), ImVec2(c.x + 1, c.y + 1), col, 2.f, 1.4f);
}

void IconEye(ImVec2 c, ImU32 col, bool off) {
    cui::DL()->AddEllipse(cui::S(c), ImVec2(8, 5), col, 0.f, 24, 1.4f);
    cui::CircleF(c, 2.2f, col);
    if (off) cui::Line(ImVec2(c.x - 8, c.y - 6), ImVec2(c.x + 8, c.y + 6), col, 1.4f);
}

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

// Lucide "refresh": two opposed arcs, each with an arrow head on its leading end.
void IconRefresh(ImVec2 c, float px, ImU32 col) {
    const float th = 1.6f, R = px * 0.32f;
    ImDrawList* dl = cui::DL();
    const ImVec2 s = cui::S(c);
    dl->PathArcTo(s, R, kPi * 1.15f, kPi * 1.95f, 22); dl->PathStroke(col, 0, th);
    dl->PathArcTo(s, R, kPi * 0.15f, kPi * 0.95f, 22); dl->PathStroke(col, 0, th);
    auto head = [&](float ang) {
        const float ca = std::cos(ang), sa = std::sin(ang);
        const ImVec2 p(c.x + ca * R, c.y + sa * R);
        const float w = px * 0.15f;
        const ImVec2 t(p.x - sa * w * 1.6f, p.y + ca * w * 1.6f);   // along the tangent
        dl->AddTriangleFilled(cui::S(t), cui::S(ImVec2(p.x + ca * w, p.y + sa * w)),
                              cui::S(ImVec2(p.x - ca * w, p.y - sa * w)), col);
    };
    head(kPi * 1.95f);
    head(kPi * 0.95f);
}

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
        v.autoStatus = scene_ == Scene::AutoApplied ? "Spoof applied to 248 copies, reconnect to use it"
                                                    : "Ready, no ID applied yet";
        v.newId      = "7f3a9c1e5b2d48e0a6c4f19b3d7e2a58";
        if (scene_ == Scene::ManualApplied) v.resultText = "Spoof applied to 248 copies, reconnect to use it";
        if (scene_ == Scene::Zero) {
            v.resultText = "Current ID not found in memory";
            v.resultWarn = true; v.zero = true; v.applyLabel = "Apply again";
        }
        v.settingsOpen = scene_ == Scene::Settings;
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
    const float x = 20.f, right = WinW - 20.f, top = TitleH + 14.f;
    float height = 174.f;                                       // Auto
    if (v.surface == View::Surface::Manual)           height = 190.f;
    else if (v.surface == View::Surface::Waiting)     height = 118.f;
    else if (v.surface == View::Surface::Unsupported) height = 118.f;

    cui::Rect(ImVec2(x, top), ImVec2(right, top + height), col::CardBg, 12.f);
    cui::RectBorder(ImVec2(x, top), ImVec2(right, top + height), col::CardBorder, 12.f, 1.f);

    const float ix = x + 24.f, iy = top + 18.f;
    switch (v.surface) {
        case View::Surface::Auto:        MemoryAuto(v, ix, iy); break;
        case View::Surface::Manual:      MemoryManual(v, ix, iy); break;
        case View::Surface::Waiting:     WaitingCard(ix, iy); break;
        case View::Surface::Unsupported: UnsupportedCard(v, ix, iy); break;
    }
}

// heading plus the Auto | Manual tab switch on the right
void App::MemoryAuto(const View& v, float x, float top) {
    cui::Text(Font::Title, 15.f, ImVec2(x, top), col::TextName, "Device ID");
    float tabsRight = WinW - 20.f - 24.f;
    float mW = cui::Measure(Font::BodySm, 13.f, "Manual").x;
    float aW = cui::Measure(Font::BodySm, 13.f, "Auto").x;
    float manX = tabsRight - mW, divX = manX - 14.f, autX = divX - 14.f - aW;
    if (cui::Item("tabAuto", ImVec2(autX, top - 2), ImVec2(autX + aW, top + 16)).clicked) manualTab_ = false;
    cui::Text(Font::BodySm, 13.f, ImVec2(autX, top), col::TextName, "Auto");
    cui::Line(ImVec2(divX, top + 1), ImVec2(divX, top + 13), col::HairlineW, 1.f);
    if (cui::Item("tabManual", ImVec2(manX, top - 2), ImVec2(manX + mW, top + 16)).clicked) manualTab_ = true;
    cui::Text(Font::BodySm, 13.f, ImVec2(manX, top), col::TextDim, "Manual");

    float y = top + 30.f;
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
    IconEye(ImVec2(cxi + 32, y + 6), col::TextDim, hideId_);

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
    cui::Text(Font::Title, 15.f, ImVec2(x, top), col::TextName, "Device ID");
    float tabsRight = WinW - 20.f - 24.f;
    float mW = cui::Measure(Font::BodySm, 13.f, "Manual").x;
    float aW = cui::Measure(Font::BodySm, 13.f, "Auto").x;
    float manX = tabsRight - mW, divX = manX - 14.f, autX = divX - 14.f - aW;
    if (cui::Item("tabAuto2", ImVec2(autX, top - 2), ImVec2(autX + aW, top + 16)).clicked) manualTab_ = false;
    cui::Text(Font::BodySm, 13.f, ImVec2(autX, top), col::TextDim, "Auto");
    cui::Line(ImVec2(divX, top + 1), ImVec2(divX, top + 13), col::HairlineW, 1.f);
    if (cui::Item("tabManual2", ImVec2(manX, top - 2), ImVec2(manX + mW, top + 16)).clicked) manualTab_ = true;
    cui::Text(Font::BodySm, 13.f, ImVec2(manX, top), col::TextName, "Manual");

    float y = top + 26.f;
    cui::Text(Font::BodySm, 13.f, ImVec2(x, y), col::TextDim, "Current");
    y += 20.f;
    cui::Text(Font::Mono, 16.f, ImVec2(x, y), col::TextInput, v.currentId.c_str());
    float idW = cui::Measure(Font::Mono, 16.f, v.currentId.c_str()).x;
    if (IconSlot("copyM", ImVec2(x + idW + 22, y + 6)).clicked) { ImGui::SetClipboardText(v.currentId.c_str()); SetToast("Copied ID"); }
    IconCopy(ImVec2(x + idW + 22, y + 6), col::TextDim);
    if (IconSlot("eyeM", ImVec2(x + idW + 54, y + 6)).clicked) hideId_ = !hideId_;
    IconEye(ImVec2(x + idW + 54, y + 6), col::TextDim, hideId_);

    y += 28.f;
    cui::Text(Font::BodySm, 13.f, ImVec2(x, y), col::TextDim, "New ID");
    y += 20.f;
    const float fw = 400.f, fh = 40.f;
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
    const float h = 6.f + 46.f * 3 + 36.f;   // the links row needs 36, not a whole 58
    cui::Rect(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(0x12, 0x16, 0x0e, 0xff), 12.f);
    cui::RectBorder(ImVec2(x, y), ImVec2(x + w, y + h), col::InsetBorder, 12.f, 1.f);
    float px = x + 18.f, rw = x + w - 18.f;
    float ry = y + 6.f;
    auto rowLabel = [&](const char* s){ cui::Text(Font::Body, 14.f, ImVec2(px, ry + 14), col::TextBody, s); };

    rowLabel("Spoof now hotkey");
    { const char* hk = "Ctrl + Shift + R";
      float hw = cui::Measure(Font::Mono, 12.f, hk).x;
      cui::Text(Font::Mono, 12.f, ImVec2(rw - 40 - 12 - hw, ry + 15), hotkeyOn_ ? col::TextBody : col::TextFaint, hk);
      if (cui::Toggle("hkTog", ImVec2(rw - 40, ry + 12), hotkeyOn_)) { hotkeyOn_ = !hotkeyOn_; SaveConfig(); } }
    ry += 46.f;

    rowLabel("Launch with Windows");
    if (cui::Toggle("lwTog", ImVec2(rw - 40, ry + 12), launchWithWin_)) {
        launchWithWin_ = !launchWithWin_; ApplyLaunchWithWindows(launchWithWin_); SaveConfig();
    }
    ry += 46.f;

    rowLabel("Always on top");
    if (cui::Toggle("aotTog", ImVec2(rw - 40, ry + 12), alwaysOnTop_)) {
        alwaysOnTop_ = !alwaysOnTop_;
        if (hwnd_) SetWindowPos(hwnd_, alwaysOnTop_ ? HWND_TOPMOST : HWND_NOTOPMOST, 0,0,0,0, SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        SaveConfig();
    }
    ry += 46.f;

    // links, same set the Citron Launcher carries
    cui::Line(ImVec2(px, ry - 2), ImVec2(rw, ry - 2), col::HairlineW, 1.f);
    struct Link { const char* label; const char* url; };
    const Link links[] = { { "GitHub", kUrlGithub }, { "Discord", kUrlDiscord }, { "Ko-fi", kUrlKofi } };
    float lx = px;
    for (int i = 0; i < 3; ++i) {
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
    if (ImGui::IsMouseClicked(0) && !overGear && !Contains(ImVec2(x, y), ImVec2(x + w, y + h)))
        settingsOpen_ = false;
}

void App::DrawToast() {
    if (toast_.empty() || NowMs() > toastUntil_) { toast_.clear(); return; }
    float tw = cui::Measure(Font::Body, 14.f, toast_.c_str()).x + 32.f;
    float x = (WinW - tw) / 2, y = WinH - 44.f;
    cui::Rect(ImVec2(x, y), ImVec2(x + tw, y + 34), IM_COL32(0x15, 0x1a, 0x10, 0xff), 8.f);
    cui::RectBorder(ImVec2(x, y), ImVec2(x + tw, y + 34), col::InsetBorder, 8.f, 1.f);
    cui::TextBox(Font::Body, 14.f, ImVec2(x, y), ImVec2(x + tw, y + 34), col::TextBody, toast_.c_str(), 0.5f, 0.5f);
}

// ── helpers ──────────────────────────────────────────────────────────────────
void App::SetToast(const std::string& msg) { toast_ = msg; toastUntil_ = NowMs() + 2000; }

void App::PollHotkey() {
    if (!hotkeyOn_) { hotkeyPrev_ = false; return; }
    bool down = (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_SHIFT) & 0x8000) &&
                (GetAsyncKeyState('R') & 0x8000);
    if (down && !hotkeyPrev_) { engine_.SpoofNow(); SetToast("Sweeping memory..."); }
    hotkeyPrev_ = down;
}

void App::ApplyLaunchWithWindows(bool on) {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS)
        return;
    if (on) {
        wchar_t path[MAX_PATH]; GetModuleFileNameW(nullptr, path, MAX_PATH);
        RegSetValueExW(k, L"CitronSpoofer", 0, REG_SZ, (const BYTE*)path, (DWORD)((wcslen(path) + 1) * sizeof(wchar_t)));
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
            else if (k == "launchWithWin") launchWithWin_ = val;
            else if (k == "alwaysOnTop")   alwaysOnTop_ = val;
            else if (k == "hideId")        hideId_ = val;
        }
    }
    std::fclose(f);
}

void App::SaveConfig() {
    FILE* f = std::fopen(paths::ConfigPath().c_str(), "w");
    if (!f) return;
    std::fprintf(f, "hotkey=%d\n", hotkeyOn_ ? 1 : 0);
    std::fprintf(f, "launchWithWin=%d\n", launchWithWin_ ? 1 : 0);
    std::fprintf(f, "alwaysOnTop=%d\n", alwaysOnTop_ ? 1 : 0);
    std::fprintf(f, "hideId=%d\n", hideId_ ? 1 : 0);
    std::fclose(f);
}
