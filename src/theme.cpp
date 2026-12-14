#include "citron/theme.h"
#include "citron/font_data.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <array>

namespace citron {
namespace {

ImU32  g_accent = IM_COL32(0xc8, 0xf1, 0x35, 0xff);          // #c8f135
ImVec4 g_accentVec = ImVec4(0xc8/255.f, 0xf1/255.f, 0x35/255.f, 1.f);
std::array<ImFont*, (size_t)Font::Count> g_fonts{};

// The compiled-in face for an asset name, or nullptr for one we do not carry.
const unsigned char* EmbeddedFace(const char* asset, int& size) {
    struct Entry { const char* name; const unsigned char* data; int size; };
    static const Entry kFaces[] = {
        { "HankenGrotesk-Regular.ttf",     fontdata::kFontHankenRegular, (int)sizeof(fontdata::kFontHankenRegular) },
        { "SchibstedGrotesk-SemiBold.ttf", fontdata::kFontSchibstedSemi, (int)sizeof(fontdata::kFontSchibstedSemi) },
        { "SchibstedGrotesk-Bold.ttf",     fontdata::kFontSchibstedBold, (int)sizeof(fontdata::kFontSchibstedBold) },
        { "JetBrainsMono-Regular.ttf",     fontdata::kFontJetBrainsMono, (int)sizeof(fontdata::kFontJetBrainsMono) },
    };
    for (const auto& f : kFaces)
        if (std::strcmp(f.name, asset) == 0) { size = f.size; return f.data; }
    size = 0;
    return nullptr;
}

// Load a compiled-in face.  The atlas must NOT take ownership: these are static arrays and ImGui
// frees whatever it thinks it owns.
ImFont* TryEmbedded(ImFontAtlas* atlas, const char* asset, float px, const ImFontConfig* cfg) {
    int size = 0;
    const unsigned char* data = EmbeddedFace(asset, size);
    if (!data || size <= 0) return nullptr;
    ImFontConfig c = cfg ? *cfg : ImFontConfig();
    c.FontDataOwnedByAtlas = false;
    return atlas->AddFontFromMemoryTTF(const_cast<unsigned char*>(data), size, px, &c);
}

// Try a list of candidate paths; return the first that loads, else nullptr.
ImFont* TryLoad(ImFontAtlas* atlas, std::initializer_list<std::string> paths,
                float px, const ImFontConfig* cfg = nullptr) {
    for (const auto& p : paths) {
        if (FILE* fp = fopen(p.c_str(), "rb")) {
            fclose(fp);
            if (ImFont* f = atlas->AddFontFromFileTTF(p.c_str(), px, cfg))
                return f;
        }
    }
    return nullptr;
}

std::string Join(const char* dir, const char* file) {
    std::string s = dir ? dir : "";
    if (!s.empty() && s.back() != '/' && s.back() != '\\') s += '/';
    return s + file;
}

} // namespace

void SetAccent(ImU32 rgb) {
    g_accent = (rgb & 0x00FFFFFF) | 0xFF000000;
    g_accentVec = ImGui::ColorConvertU32ToFloat4(g_accent);
}
ImU32  Accent()         { return g_accent; }
ImVec4 AccentVec()      { return g_accentVec; }
ImU32  AccentA(float a) {
    ImVec4 c = g_accentVec; c.w = a;
    return ImGui::ColorConvertFloat4ToU32(c);
}

// ── Themes ───────────────────────────────────────────────────────────────────
namespace {

struct ThemeDef {
    const char* name;
    ImU32 bg;      // background / D3D clear
    ImU32 fg;      // brightest text
    ImU32 accent;  // signature accent (a suggestion)
    bool  light;   // light theme -> black surface overlays instead of white
    int   alpha;   // default window opacity 0..255 (255 = opaque)
    bool  backdrop;// paint the baked-in wallpaper behind the panels (OnionHop)
};

const ThemeDef kThemes[(size_t)ThemeId::Count] = {
    { "Citron",       IM_COL32(0x0d,0x10,0x0a,0xff), IM_COL32(0xf3,0xf6,0xe9,0xff), IM_COL32(0xc8,0xf1,0x35,0xff), false, 255, false },
    { "Midnight",     IM_COL32(0x0a,0x0d,0x18,0xff), IM_COL32(0xe9,0xed,0xf8,0xff), IM_COL32(0x5b,0x8c,0xff,0xff), false, 255, false },
    { "Amethyst",     IM_COL32(0x13,0x0b,0x1d,0xff), IM_COL32(0xf1,0xe9,0xf9,0xff), IM_COL32(0xb4,0x6c,0xff,0xff), false, 255, false },
    { "Ember",        IM_COL32(0x17,0x0c,0x09,0xff), IM_COL32(0xf9,0xed,0xe5,0xff), IM_COL32(0xff,0x7a,0x3c,0xff), false, 255, false },
    { "Rose",         IM_COL32(0x18,0x0a,0x11,0xff), IM_COL32(0xf9,0xe7,0xf0,0xff), IM_COL32(0xff,0x5c,0x8a,0xff), false, 255, false },
    { "Frost",        IM_COL32(0xea,0xed,0xf3,0xff), IM_COL32(0x1a,0x20,0x2b,0xff), IM_COL32(0x2b,0x7f,0xff,0xff), true,  255, false },
    { "OLED",         IM_COL32(0x00,0x00,0x00,0xff), IM_COL32(0xf1,0xf3,0xf6,0xff), IM_COL32(0xc8,0xf1,0x35,0xff), false, 255, false },
    { "OnionHop",     IM_COL32(0x0a,0x0b,0x16,0xff), IM_COL32(0xee,0xf1,0xfb,0xff), IM_COL32(0x9a,0x8c,0xff,0xff), false, 220, true  },
    { "Aurora",       IM_COL32(0x07,0x14,0x17,0xff), IM_COL32(0xe6,0xf5,0xf2,0xff), IM_COL32(0x3e,0xe9,0xc9,0xff), false, 255, false },
    { "Emerald",      IM_COL32(0x07,0x14,0x0e,0xff), IM_COL32(0xe6,0xf6,0xec,0xff), IM_COL32(0x2e,0xe6,0xa0,0xff), false, 255, false },
    { "Crimson",      IM_COL32(0x16,0x08,0x09,0xff), IM_COL32(0xf9,0xe8,0xe8,0xff), IM_COL32(0xff,0x4d,0x5e,0xff), false, 255, false },
    { "Sakura",       IM_COL32(0xf6,0xee,0xf1,0xff), IM_COL32(0x3a,0x25,0x30,0xff), IM_COL32(0xff,0x6f,0xa5,0xff), true,  255, false },
};

ThemeId g_themeId = ThemeId::Oled;
int     g_alphaOverride = -1;    // -1 = use the theme's default alpha

inline int   chan(ImU32 c, int i)          { return (c >> (i * 8)) & 0xFF; }
inline ImU32 rgba(int r, int g, int b, int a) { return IM_COL32(r, g, b, a); }
ImU32 mix(ImU32 a, ImU32 b, float t) {        // lerp two colours -> opaque
    auto L = [&](int i){ return (int)(chan(a,i) + (chan(b,i) - chan(a,i)) * t + 0.5f); };
    return rgba(L(0), L(1), L(2), 0xFF);
}
ImU32 ovl(bool light, int alpha) {            // surface overlay: white (dark UI) / black (light UI)
    int v = light ? 0 : 255; return rgba(v, v, v, alpha);
}

} // namespace

void SetTheme(ThemeId id) {
    if ((int)id < 0 || (int)id >= (int)ThemeId::Count) id = ThemeId::Citron;
    g_themeId = id;
    const ThemeDef& t = kThemes[(size_t)id];
    ImU32 bg = t.bg, fg = t.fg; bool L = t.light;

    col::WindowBg     = bg;
    col::RingShadow   = mix(bg, IM_COL32(0,0,0,255), 0.30f);
    col::PanelBg      = L ? ovl(true, 0x12) : IM_COL32(0, 0, 0, 0x47);
    col::GraphBg      = L ? ovl(true, 0x0e) : IM_COL32(0, 0, 0, 0x47);

    col::HairlineW    = ovl(L, 0x0d);
    col::HairlineW04  = ovl(L, 0x0a);
    col::CardBg       = ovl(L, 0x08);
    col::CardBorder   = ovl(L, 0x12);
    col::InsetBg      = ovl(L, 0x0a);
    col::InsetBorder  = ovl(L, 0x16);
    col::SettingRowBg = ovl(L, 0x08);
    col::ToggleOff    = ovl(L, 0x1a);
    col::TrackBg      = ovl(L, 0x14);
    col::CheckBorder  = ovl(L, 0x2c);
    col::ChipBorder   = ovl(L, 0x18);
    col::ChipBg       = ovl(L, 0x0c);

    col::TextHi     = fg;
    col::TextName   = mix(fg, bg, 0.04f);
    col::TextActive = mix(fg, bg, 0.03f);
    col::TextInput  = mix(fg, bg, 0.08f);
    col::TextBody   = mix(fg, bg, 0.26f);
    col::TextMute   = mix(fg, bg, 0.46f);
    col::TextDim    = mix(fg, bg, 0.56f);
    col::TextFaint  = mix(fg, bg, 0.70f);
    col::TextLabel  = mix(fg, bg, 0.74f);
    col::Chevron    = mix(fg, bg, 0.70f);

    col::KnobOff    = mix(fg, bg, 0.16f);
    col::KnobOn     = L ? IM_COL32(0xff,0xff,0xff,0xff) : mix(bg, IM_COL32(0,0,0,255), 0.25f);
    col::DotOff     = mix(fg, bg, 0.78f);
    col::CfgDotOff  = mix(fg, bg, 0.68f);
    col::Danger     = IM_COL32(0xff, 0x8a, 0x8a, 0xff);
    g_alphaOverride = -1;                     // new theme -> its own default opacity
}

ThemeId     CurrentTheme()          { return g_themeId; }
const char* ThemeName(ThemeId id)   { return kThemes[(size_t)((unsigned)id % (unsigned)ThemeId::Count)].name; }
ImU32       ThemeAccent(ThemeId id) { return kThemes[(size_t)((unsigned)id % (unsigned)ThemeId::Count)].accent; }
ImU32       ThemeBg(ThemeId id)     { return kThemes[(size_t)((unsigned)id % (unsigned)ThemeId::Count)].bg; }
ImVec4      ThemeClearColor()       { return ImGui::ColorConvertU32ToFloat4(kThemes[(size_t)g_themeId].bg); }
ImU32       ThemeLogoTint()         { return col::TextHi; }   // logo follows the text colour
bool        ThemeBackdrop()         { return kThemes[(size_t)g_themeId].backdrop; }
int         WindowOpacity()         { return g_alphaOverride >= 0 ? g_alphaOverride
                                             : kThemes[(size_t)g_themeId].alpha; }
void        SetWindowOpacity(int a) { g_alphaOverride = a < 60 ? 60 : (a > 255 ? 255 : a); }

static float g_uiScale = 1.0f;
static bool  g_uiScalePending = false;
static constexpr float kUiScaleMin = 0.75f, kUiScaleMax = 2.0f;   // min matches kMinWindowScale
float UiScale() { return g_uiScale; }
void  SetUiScale(float s) {
    s = s < kUiScaleMin ? kUiScaleMin : (s > kUiScaleMax ? kUiScaleMax : s);
    if (std::fabs(s - g_uiScale) < 0.001f) return;
    g_uiScale = s;
    g_uiScalePending = true;   // consumed once by the main loop, which resizes the window
}
// Only mirror when no slider change is in flight, or a just-set target would be overwritten by the
// pre-resize window size before the loop applies it.
void UiScaleMirror(float windowScale) { if (!g_uiScalePending && windowScale > 0.f) g_uiScale = windowScale; }
bool UiScaleTakePending(float& out) {
    if (!g_uiScalePending) return false;
    out = g_uiScale; g_uiScalePending = false; return true;
}

ImFont* GetFont(Font f) {
    ImFont* p = g_fonts[(size_t)f];
    return p ? p : ImGui::GetIO().FontDefault;
}

namespace {

std::string g_fontDir;            // remembered for density rebuilds
float       g_builtDensity = 0.f; // density the current atlas was rasterized at

// Clamp the rasterization density. Floor at 1x: when the window shrinks below the
// design size it's sharper to minify the 1x (3x-oversampled) atlas on the GPU than
// to rasterize 10-15px fonts even smaller, and sub-design rasterization turns hairline
// stems into mush. Above ~3x the atlas cost outgrows any visible gain.
float ClampDensity(float d) { return d < 1.f ? 1.f : (d > 3.f ? 3.f : d); }

// (Re)build the full atlas with glyphs rasterized at design-size × density.
// RasterizerDensity leaves every metric in design units, so layout is identical
// at any density; only the bitmap resolution changes.
void BuildAtlas(float density) {
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    atlas->Clear();

    // Windows system fallbacks (present on Win10/11) keep text crisp until the
    // real Google fonts are dropped into assets/fonts/.
    const char* WIN = "C:/Windows/Fonts/";
    auto sys = [&](const char* f){ return std::string(WIN) + f; };

    auto load = [&](Font slot, const char* asset, float px,
                    std::initializer_list<std::string> sysFallback) {
        ImFontConfig cfg;                 // sharper text when rendered at non-native sizes
        // High densities already supply the pixels; drop oversampling there to
        // keep the atlas texture from ballooning.
        const int ovs = density >= 2.f ? 2 : 3;
        cfg.OversampleH = ovs; cfg.OversampleV = ovs; cfg.PixelSnapH = false;
        cfg.RasterizerDensity = density;
        // assets/fonts/ first, so replacing a TTF beside the exe still works, then the compiled-in
        // copy, and only then whatever Windows can offer.
        ImFont* f = TryLoad(atlas, { Join(g_fontDir.c_str(), asset) }, px, &cfg);
        if (!f) f = TryEmbedded(atlas, asset, px, &cfg);
        if (!f) f = TryLoad(atlas, sysFallback, px, &cfg);
        if (!f) f = atlas->AddFontDefault();
        g_fonts[(size_t)slot] = f;
    };

    // family files expected in assets/fonts/ (OFL, see assets/fonts/README.txt)
    load(Font::Body,    "HankenGrotesk-Regular.ttf",     15.0f, { sys("segoeui.ttf") });
    load(Font::BodySm,  "HankenGrotesk-Regular.ttf",     13.0f, { sys("segoeui.ttf") });
    load(Font::Title,   "SchibstedGrotesk-SemiBold.ttf", 16.0f, { sys("seguisb.ttf"), sys("segoeuib.ttf"), sys("segoeui.ttf") });
    load(Font::TitleLg, "SchibstedGrotesk-SemiBold.ttf", 18.0f, { sys("seguisb.ttf"), sys("segoeuib.ttf"), sys("segoeui.ttf") });
    load(Font::Display, "SchibstedGrotesk-Bold.ttf",     40.0f, { sys("segoeuib.ttf"), sys("segoeui.ttf") });
    load(Font::Mono,    "JetBrainsMono-Regular.ttf",     14.0f, { sys("consola.ttf") });   // rasterize ≥ max draw size (13) → no upscale blur
    load(Font::MonoSm,  "JetBrainsMono-Regular.ttf",     10.0f, { sys("consola.ttf") });

    atlas->Build();
    g_builtDensity = density;
}

} // namespace

void LoadFonts(const char* dir, float rasterDensity) {
    g_fontDir = dir ? dir : "";
    BuildAtlas(ClampDensity(rasterDensity));
}

bool UpdateFontDensity(float rasterDensity) {
    const float d = ClampDensity(rasterDensity);
    // Rebuild only on a real change: one rebuild per completed resize gesture,
    // not per WM_SIZE tick (sub-1% steps aren't visible through bilinear sampling).
    if (g_builtDensity > 0.f && d > g_builtDensity * 0.99f && d < g_builtDensity * 1.01f)
        return false;
    BuildAtlas(d);
    return true;
}

} // namespace citron
