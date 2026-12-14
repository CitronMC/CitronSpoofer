// Citron Spoofer: immediate-mode widget helpers.
// All coordinates are DESIGN-SPACE (relative to the window top-left, 1:1 with
// the 924x604 mock). Helpers convert to screen space internally.
#pragma once
#include "imgui.h"
#include "citron/theme.h"

namespace cui {

// frame setup: origin is the window content top-left in screen space
void        Begin(ImVec2 origin);
ImVec2      Origin();
ImDrawList* DL();
ImVec2      S(ImVec2 p);
ImVec2      S(float x, float y);

// ── primitives (design coords) ───────────────────────────────────────────────
void Rect(ImVec2 a, ImVec2 b, ImU32 col, float rounding = 0.f, ImDrawFlags flags = 0);
void RectBorder(ImVec2 a, ImVec2 b, ImU32 col, float rounding = 0.f, float thick = 1.f, ImDrawFlags flags = 0);
void Line(ImVec2 a, ImVec2 b, ImU32 col, float thick = 1.f);
void Circle(ImVec2 c, float r, ImU32 col, float thick = 1.f, int seg = 0);
void CircleF(ImVec2 c, float r, ImU32 col, int seg = 0);

ImVec2 Measure(citron::Font f, float size, const char* s);
void   Text(citron::Font f, float size, ImVec2 topLeft, ImU32 col, const char* s);
// align: ax/ay in [0,1] within the box a..b (0=left/top, .5=center, 1=right/bottom)
void   TextBox(citron::Font f, float size, ImVec2 a, ImVec2 b, ImU32 col, const char* s,
               float ax = 0.f, float ay = 0.5f);

// ── interaction (registers real ImGui items so hover/active/drag work) ───────
struct Hit { bool hovered = false; bool held = false; bool clicked = false; };
Hit  Item(const char* id, ImVec2 a, ImVec2 b);
void AllowOverlap();                                  // next Item may be overlapped
void PushClip(ImVec2 a, ImVec2 b, bool intersect = true);
void PopClip();
bool WheelOverSlider();   // mouse was over a slider last frame → panels give it the wheel (fine nudge)
void WheelClaim();        // a scrollable sub-region claims the wheel this frame (same routing as sliders)
float Anim(const char* id, float target, float speed = 14.f);   // smoothed value store

// ── composite widgets ────────────────────────────────────────────────────────
bool Toggle(const char* id, ImVec2 topLeft, bool on);            // 40x22, returns clicked
bool CheckRow(const char* id, ImVec2 topLeft, bool on, const char* label, float* outW = nullptr);
// What CheckRow will occupy, without drawing it. Callers that wrap a row of checks need the width
// before they commit to a position, and must not re-derive it from CheckRow's private constants.
float CheckRowWidth(const char* label);
bool KeyChip(const char* id, ImVec2 topLeft, const char* text, bool listening, float* outW = nullptr);
bool Swatch(const char* id, ImVec2 topLeft, ImU32 color, bool active);
void Chevron(ImVec2 center, float rot01, ImU32 col);            // rot01: 0=down, 1=up

// label row + slider track in [x, x+width]; returns possibly-updated value and
// advances *y past the block.
// True while the number on this row's right-hand side is being typed into.
bool  ValueFieldOpen(const char* id);
float SliderRow(const char* id, float x, float* y, float width,
                const char* label, float value, float mn, float mx, float step, const char* unit);

// two-thumb range slider (o--o); edits *lo/*hi in place, advances *y past the block.
void RangeRow(const char* id, float x, float* y, float width, const char* label,
              float* lo, float* hi, float mn, float mx, float step, const char* unit);

// ── glyphs / icons (design-coord center) ─────────────────────────────────────
void IconCombat(ImVec2 c, ImU32 col, float px = 18.f);
void IconMovement(ImVec2 c, ImU32 col, float px = 18.f);
void IconWorld(ImVec2 c, ImU32 col);
void IconVisuals(ImVec2 c, ImU32 col);
void IconLegit(ImVec2 c, ImU32 col);
void IconSettings(ImVec2 c, ImU32 col);
void IconSearch(ImVec2 c, float s, ImU32 col);
void IconPlus(ImVec2 c, float s, ImU32 col, float th = 2.f);
void IconCheck(ImVec2 c, float s, ImU32 col, float th = 3.f);
void IconClose(ImVec2 c, float s, ImU32 col, float th = 1.4f);
void IconPencil(ImVec2 c, float s, ImU32 col, float th = 1.8f);
void IconSaveInto(ImVec2 c, float s, ImU32 col, float th = 1.7f);   // down-arrow into a tray ("save into this config")
void IconMinimize(ImVec2 c, float s, ImU32 col, float th = 1.4f);
void IconGraph(ImVec2 c, float s, ImU32 col);
void LogoMark(ImVec2 c, float r, ImU32 col);

} // namespace cui
