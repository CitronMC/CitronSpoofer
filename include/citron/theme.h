// Citron Spoofer: theme tokens (colors, accent, fonts).
#pragma once
#include "imgui.h"
#include <string>

namespace citron {

// ── Font registry ────────────────────────────────────────────────────────────
// One atlas font per (family, representative size). Off-sizes are rendered with
// ImDrawList::AddText(font, size, ...) which scales from the nearest atlas entry.
enum class Font {
    Body,       // Hanken Grotesk 15, body and labels
    BodySm,     // Hanken Grotesk 13, small captions
    Title,      // Schibsted Grotesk SemiBold 16, section titles
    TitleLg,    // Schibsted Grotesk SemiBold 18, header title
    Display,    // Schibsted Grotesk Bold 40, the large figures
    Mono,       // JetBrains Mono 12
    MonoSm,     // JetBrains Mono 10
    Count
};

// Loads the three families (with system fallback) into the ImGui atlas.
// Call once after the ImGui context exists, before the first frame.
// rasterDensity: glyphs are rasterized at design-size × density (metrics stay in
// design units), so text stays crisp when the whole canvas is scaled up to the
// window / monitor DPI instead of being bilinear-stretched from a 1x atlas.
void LoadFonts(const char* assetsFontDir, float rasterDensity = 1.f);
// Re-rasterize the atlas when the window scale settled on a new value. Returns
// true when the atlas was rebuilt; the caller must then recreate the renderer's
// font texture. Never call between ImGui::NewFrame and ImGui::Render.
bool UpdateFontDensity(float rasterDensity);
ImFont* GetFont(Font f);

// ── Accent (runtime-configurable) ────────────────────────────────────────────
void  SetAccent(ImU32 rgb);          // rgb without alpha; alpha forced opaque
ImU32 Accent();                      // opaque accent
ImU32 AccentA(float a);              // accent at alpha a (0..1)
ImVec4 AccentVec();

// ── Themes (runtime palette presets) ─────────────────────────────────────────
// SetTheme rewrites the whole col:: palette below; every widget reads those live,
// so a theme swap re-skins the entire UI. OnionHop additionally paints a baked-in
// wallpaper behind the panels (see ThemeBackdrop + glass.cpp).
enum class ThemeId {
    Citron, Midnight, Amethyst, Ember, Rose, Frost, Oled, OnionHop, Aurora,
    Emerald, Crimson, Sakura, Count
};
void        SetTheme(ThemeId id);        // rewrites col:: (does NOT touch the accent)
ThemeId     CurrentTheme();
const char* ThemeName(ThemeId id);
ImU32       ThemeAccent(ThemeId id);     // the theme's signature accent (a suggestion)
ImU32       ThemeBg(ThemeId id);         // the theme's background (for swatches)
ImVec4      ThemeClearColor();           // background for the D3D clear this frame
ImU32       ThemeLogoTint();             // logo tint = text colour (keeps contrast on any bg)
bool        ThemeBackdrop();             // current theme paints a wallpaper backdrop (OnionHop)
int         WindowOpacity();             // effective window alpha 0..255 (per-theme, adjustable)
void        SetWindowOpacity(int alpha); // user opacity override (clamped)

// GUI scale (design canvas -> physical window pixels), driven by the Settings slider. SetUiScale marks a
// pending resize the main loop applies; UiScaleMirror keeps the value in sync with the real window
// size (border drags, DPI changes) when no slider change is pending.
float       UiScale();
void        SetUiScale(float scale);
void        UiScaleMirror(float windowScale);
bool        UiScaleTakePending(float& out);

// ── Live palette (rewritten by SetTheme; default = Citron) ───────────────────
namespace col {
    inline ImU32 WindowBg     = IM_COL32(0x0d, 0x10, 0x0a, 0xff); // #0d100a
    inline ImU32 HairlineW    = IM_COL32(0xff, 0xff, 0xff, 0x0d); // rgba(255,255,255,.05)
    inline ImU32 HairlineW04  = IM_COL32(0xff, 0xff, 0xff, 0x0a); // .04
    inline ImU32 CardBg       = IM_COL32(0xff, 0xff, 0xff, 0x05); // .018 ≈ 0x05
    inline ImU32 CardBorder   = IM_COL32(0xff, 0xff, 0xff, 0x0f); // .06
    inline ImU32 PanelBg      = IM_COL32(0x00, 0x00, 0x00, 0x47); // rgba(0,0,0,.28)
    inline ImU32 InsetBg      = IM_COL32(0xff, 0xff, 0xff, 0x08); // .03
    inline ImU32 InsetBorder  = IM_COL32(0xff, 0xff, 0xff, 0x12); // .07
    inline ImU32 SettingRowBg = IM_COL32(0xff, 0xff, 0xff, 0x05); // .02

    inline ImU32 TextHi       = IM_COL32(0xf3, 0xf6, 0xe9, 0xff); // #f3f6e9 header title
    inline ImU32 TextName     = IM_COL32(0xee, 0xf2, 0xe2, 0xff); // #eef2e2 module name
    inline ImU32 TextActive   = IM_COL32(0xf1, 0xf4, 0xe6, 0xff); // #f1f4e6 active label
    inline ImU32 TextBody     = IM_COL32(0xc3, 0xc9, 0xb4, 0xff); // #c3c9b4 check label
    inline ImU32 TextInput    = IM_COL32(0xe9, 0xee, 0xde, 0xff); // #e9eede
    inline ImU32 TextMute     = IM_COL32(0x9a, 0xa2, 0x88, 0xff); // #9aa288
    inline ImU32 TextDim      = IM_COL32(0x7f, 0x88, 0x70, 0xff); // #7f8870 subtitle/desc
    inline ImU32 TextFaint    = IM_COL32(0x56, 0x5c, 0x4b, 0xff); // #565c4b placeholder/chevron
    inline ImU32 TextLabel    = IM_COL32(0x4f, 0x55, 0x43, 0xff); // #4f5543 CATEGORIES
    inline ImU32 Chevron      = IM_COL32(0x56, 0x5c, 0x4b, 0xff);

    inline ImU32 ToggleOff    = IM_COL32(0xff, 0xff, 0xff, 0x1a); // .10
    inline ImU32 KnobOff      = IM_COL32(0xcf, 0xd4, 0xc2, 0xff); // #cfd4c2
    inline ImU32 KnobOn       = IM_COL32(0x10, 0x14, 0x0b, 0xff); // #10140b
    inline ImU32 TrackBg      = IM_COL32(0xff, 0xff, 0xff, 0x12); // .07
    inline ImU32 CheckBorder  = IM_COL32(0xff, 0xff, 0xff, 0x29); // .16
    inline ImU32 ChipBorder   = IM_COL32(0xff, 0xff, 0xff, 0x14); // .08
    inline ImU32 ChipBg       = IM_COL32(0xff, 0xff, 0xff, 0x0a); // .04
    inline ImU32 DotOff       = IM_COL32(0x2c, 0x32, 0x20, 0xff); // #2c3220
    inline ImU32 CfgDotOff    = IM_COL32(0x3a, 0x40, 0x30, 0xff); // #3a4030

    inline ImU32 RingShadow   = IM_COL32(0x0a, 0x0c, 0x06, 0xff); // #0a0c06
    inline ImU32 GraphBg      = IM_COL32(0x00, 0x00, 0x00, 0x47);
    inline ImU32 Danger       = IM_COL32(0xff, 0x8a, 0x8a, 0xff); // #ff8a8a
}

} // namespace citron
