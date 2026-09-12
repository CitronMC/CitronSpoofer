#include "citron/widgets.h"
#include "citron/model.h"   // FormatValue
#include "imgui_internal.h"
#include <unordered_map>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <initializer_list>

using namespace citron;

namespace cui {
namespace {
ImVec2      g_origin;
ImDrawList* g_dl = nullptr;
std::unordered_map<ImGuiID, float> g_anim;
std::unordered_map<ImGuiID, int>   g_rangeActive;   // which thumb a RangeRow is dragging (-1=undecided,0=lo,1=hi)
float g_rangePress = 0.f;                            // press ratio for a stacked grab (decide thumb by drag dir)
bool g_sldHoverCur = false, g_sldHoverLast = false; // mouse over a slider track (for wheel-nudge routing)

inline ImVec2 add(ImVec2 a, ImVec2 b) { return ImVec2(a.x + b.x, a.y + b.y); }
} // namespace

// True if the mouse was over a slider last frame — panels check this to hand the wheel to the
// slider (fine step-nudge) instead of scrolling the content.  Last-frame value dodges the
// chicken-and-egg (content scroll is read before the sliders render this frame).
bool WheelOverSlider() { return g_sldHoverLast; }
void WheelClaim() { g_sldHoverCur = true; }

void        Begin(ImVec2 origin) {
    g_origin = origin; g_dl = ImGui::GetWindowDrawList();
    g_sldHoverLast = g_sldHoverCur; g_sldHoverCur = false;   // roll the per-frame slider-hover flag
}
ImVec2      Origin()             { return g_origin; }
ImDrawList* DL()                 { return g_dl; }
ImVec2      S(ImVec2 p)          { return ImVec2(g_origin.x + p.x, g_origin.y + p.y); }
ImVec2      S(float x, float y)  { return ImVec2(g_origin.x + x, g_origin.y + y); }

void Rect(ImVec2 a, ImVec2 b, ImU32 col, float r, ImDrawFlags f) {
    g_dl->AddRectFilled(S(a), S(b), col, r, f);
}
void RectBorder(ImVec2 a, ImVec2 b, ImU32 col, float r, float th, ImDrawFlags f) {
    g_dl->AddRect(S(a), S(b), col, r, f, th);
}
void Line(ImVec2 a, ImVec2 b, ImU32 col, float th) { g_dl->AddLine(S(a), S(b), col, th); }
void Circle(ImVec2 c, float r, ImU32 col, float th, int seg) { g_dl->AddCircle(S(c), r, col, seg, th); }
void CircleF(ImVec2 c, float r, ImU32 col, int seg)          { g_dl->AddCircleFilled(S(c), r, col, seg); }

ImVec2 Measure(Font f, float size, const char* s) {
    return GetFont(f)->CalcTextSizeA(size, FLT_MAX, -1.0f, s);
}
void Text(Font f, float size, ImVec2 tl, ImU32 col, const char* s) {
    g_dl->AddText(GetFont(f), size, S(tl), col, s);
}
void TextBox(Font f, float size, ImVec2 a, ImVec2 b, ImU32 col, const char* s, float ax, float ay) {
    ImVec2 ts = Measure(f, size, s);
    ImVec2 pos(a.x + (b.x - a.x - ts.x) * ax, a.y + (b.y - a.y - ts.y) * ay);
    g_dl->AddText(GetFont(f), size, S(pos), col, s);
}

Hit Item(const char* id, ImVec2 a, ImVec2 b) {
    ImVec2 sa = S(a), sb = S(b);
    ImVec2 sz(std::max(1.f, sb.x - sa.x), std::max(1.f, sb.y - sa.y));
    ImGui::SetCursorScreenPos(sa);
    ImGui::InvisibleButton(id, sz);
    Hit h;
    h.hovered = ImGui::IsItemHovered();
    h.held    = ImGui::IsItemActive();
    h.clicked = ImGui::IsItemClicked();
    return h;
}
void AllowOverlap() { ImGui::SetNextItemAllowOverlap(); }

// ImGui::PushClipRect (not the draw-list one) also narrows window->ClipRect, so items
// scrolled outside the region are culled from hit-testing — otherwise content hidden
// under the header/sidebar stays clickable (click-through).
void PushClip(ImVec2 a, ImVec2 b, bool intersect) { ImGui::PushClipRect(S(a), S(b), intersect); }
void PopClip()                                     { ImGui::PopClipRect(); }

float Anim(const char* id, float target, float speed) {
    ImGuiID key = ImGui::GetID(id);
    float dt = ImGui::GetIO().DeltaTime;
    auto it = g_anim.find(key);
    float cur = (it == g_anim.end()) ? target : it->second;
    float t = 1.0f - std::exp(-speed * dt);
    cur += (target - cur) * t;
    g_anim[key] = cur;
    return cur;
}

// ── Toggle ───────────────────────────────────────────────────────────────────
bool Toggle(const char* id, ImVec2 tl, bool on) {
    const float W = 40, H = 22, KN = 16, PAD = 3;
    ImVec2 a = tl, b(tl.x + W, tl.y + H);
    Hit h = Item(id, a, b);
    float t = Anim(id, on ? 1.f : 0.f, 16.f);
    ImU32 track = ImGui::ColorConvertFloat4ToU32(ImLerp(
        ImGui::ColorConvertU32ToFloat4(col::ToggleOff),
        AccentVec(), t));
    Rect(a, b, track, H * 0.5f);
    float kx = tl.x + PAD + (W - PAD * 2 - KN) * t;
    ImU32 knob = ImGui::ColorConvertFloat4ToU32(ImLerp(
        ImGui::ColorConvertU32ToFloat4(col::KnobOff),
        ImGui::ColorConvertU32ToFloat4(col::KnobOn), t));
    CircleF(ImVec2(kx + KN * 0.5f, tl.y + H * 0.5f), KN * 0.5f, knob);
    return h.clicked;
}

// ── Checkbox row ─────────────────────────────────────────────────────────────
namespace { constexpr float kCheckBox = 17, kCheckGap = 9, kCheckFs = 12.5f; }

float CheckRowWidth(const char* label) {
    return kCheckBox + kCheckGap + Measure(Font::Body, kCheckFs, label).x;
}

bool CheckRow(const char* id, ImVec2 tl, bool on, const char* label, float* outW) {
    const float BOX = kCheckBox, GAP = kCheckGap, FS = kCheckFs;
    float w = CheckRowWidth(label);
    if (outW) *outW = w;
    ImVec2 a = tl, b(tl.x + w, tl.y + BOX);
    Hit h = Item(id, a, b);
    ImVec2 ba = tl, bb(tl.x + BOX, tl.y + BOX);
    if (on) {
        Rect(ba, bb, Accent(), 5.5f);
        IconCheck(ImVec2(tl.x + BOX * 0.5f, tl.y + BOX * 0.5f), 11.f, col::KnobOn, 1.8f);  // design: 11px check
    } else {
        RectBorder(ba, bb, col::CheckBorder, 5.5f, 1.f);
    }
    TextBox(Font::Body, FS, ImVec2(tl.x + BOX + GAP, tl.y), ImVec2(tl.x + w, tl.y + BOX),
            col::TextBody, label, 0.f, 0.5f);
    return h.clicked;
}

// ── Key chip ─────────────────────────────────────────────────────────────────
bool KeyChip(const char* id, ImVec2 tl, const char* text, bool listening, float* outW) {
    const float FS = 10.5f, PADX = 9, H = 24, MINW = 46;
    ImVec2 ts = Measure(Font::Mono, FS, text);
    float w = std::max(MINW, ts.x + PADX * 2);
    if (outW) *outW = w;
    ImVec2 a = tl, b(tl.x + w, tl.y + H);
    Hit h = Item(id, a, b);
    if (listening) {
        Rect(a, b, AccentA(0.10f), 7.f);
        RectBorder(a, b, Accent(), 7.f, 1.f);
    } else {
        Rect(a, b, col::ChipBg, 7.f);
        RectBorder(a, b, col::ChipBorder, 7.f, 1.f);
    }
    // manual centering with a small downward bias (mono caps sit slightly high)
    ImVec2 tsz = Measure(Font::Mono, FS, text);
    ImVec2 pos(a.x + (w - tsz.x) * 0.5f, a.y + (H - FS) * 0.5f + 1.0f);
    Text(Font::Mono, FS, pos, listening ? Accent() : col::TextMute, text);
    return h.clicked;
}

// ── Accent swatch ────────────────────────────────────────────────────────────
bool Swatch(const char* id, ImVec2 tl, ImU32 color, bool active) {
    const float SZ = 34;
    ImVec2 a = tl, b(tl.x + SZ, tl.y + SZ);
    Hit h = Item(id, a, b);
    if (active) {
        Rect(ImVec2(a.x - 4, a.y - 4), ImVec2(b.x + 4, b.y + 4), col::RingShadow, 13.f);
        RectBorder(ImVec2(a.x - 4, a.y - 4), ImVec2(b.x + 4, b.y + 4), color, 13.f, 2.f);
    }
    Rect(a, b, color, 10.f);
    return h.clicked;
}

void Chevron(ImVec2 c, float rot01, ImU32 col) {
    // chevron pointing down; rot01=1 flips to up
    float s = 5.f;
    float dir = 1.f - 2.f * rot01;     // +1 down, -1 up
    ImVec2 l(c.x - s, c.y - s * 0.5f * dir);
    ImVec2 m(c.x,     c.y + s * 0.5f * dir);
    ImVec2 r(c.x + s, c.y - s * 0.5f * dir);
    g_dl->AddLine(S(l), S(m), col, 2.0f);
    g_dl->AddLine(S(m), S(r), col, 2.0f);
}

// ── Typed value entry ────────────────────────────────────────────────────────
// The number on the right of a slider row is a text field: click it, type, press Enter.
//
// The in-game GUI has had this for as long as it has had sliders, and the panel never did, so the
// same setting could be typed exactly in one place and only aimed at with a mouse in the other.
// Nothing about a slider makes an exact value less useful, and the panel is where people set up a
// config in the first place.
//
// Written to `v` only on commit, so an open editor never disturbs a drag, and drawn from the buffer
// on the frame it opens, so the row never blinks empty between the click and the caret appearing.
std::string g_valueEditId;
char        g_valueEditBuf[24] = {};

bool ValueField(const char* id, float right, float top, const std::string& valText,
                float* v, float mn, float mx) {
    const std::string fieldId = std::string(id) + "_val";
    const bool editing = g_valueEditId == fieldId;
    const char* shown = editing ? g_valueEditBuf : valText.c_str();
    const float w = std::max(Measure(Font::Mono, 13.f, shown).x, 26.f);
    const ImVec2 p(right - w, top);
    const ImVec2 boxA(p.x - 4.f, top - 1.f), boxB(right + 4.f, top + 15.f);

    Hit h = Item(fieldId.c_str(), boxA, boxB);
    if (h.clicked && !editing) {
        g_valueEditId = fieldId;
        std::snprintf(g_valueEditBuf, sizeof g_valueEditBuf, "%g", (double)*v);
        Rect(boxA, boxB, col::TrackBg, 3.f);
        Text(Font::Mono, 13.f, p, Accent(), g_valueEditBuf);
        return false;
    }

    bool committed = false;
    if (editing) {
        Rect(boxA, boxB, col::TrackBg, 3.f);
        ImGuiIO& io = ImGui::GetIO();
        size_t len = std::strlen(g_valueEditBuf);
        for (int i = 0; i < io.InputQueueCharacters.Size; ++i) {
            const ImWchar c = io.InputQueueCharacters[i];
            const bool numeric = (c >= '0' && c <= '9') || c == '.' || c == '-';
            if (numeric && len + 1 < sizeof g_valueEditBuf) {
                g_valueEditBuf[len++] = (char)c;
                g_valueEditBuf[len] = '\0';
            }
        }
        // Consumed only while an editor is open, so the search box and every keybind capture keep
        // seeing everything else exactly as they did.
        io.InputQueueCharacters.resize(0);
        if (ImGui::IsKeyPressed(ImGuiKey_Backspace) && len) g_valueEditBuf[--len] = '\0';
        if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
            float parsed = 0.f;
            if (std::sscanf(g_valueEditBuf, "%f", &parsed) == 1 && std::isfinite(parsed)) {
                *v = std::clamp(parsed, mn, mx);
                committed = true;
            }
            g_valueEditId.clear();
        } else if (ImGui::IsKeyPressed(ImGuiKey_Escape) ||
                   (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !h.hovered)) {
            g_valueEditId.clear();          // abandoned: the old value stands, untouched
        } else {
            Text(Font::Mono, 13.f, p, Accent(), g_valueEditBuf);
            const float caret = p.x + Measure(Font::Mono, 13.f, g_valueEditBuf).x + 1.f;
            Rect(ImVec2(caret, top + 1.f), ImVec2(caret + 1.f, top + 13.f), Accent(), 0.f);
            return false;
        }
    }
    const ImVec2 ts = Measure(Font::Mono, 13.f, valText.c_str());
    if (h.hovered) Rect(boxA, boxB, col::TrackBg, 3.f);   // says it can be clicked at all
    Text(Font::Mono, 13.f, ImVec2(right - ts.x, top), Accent(), valText.c_str());
    return committed;
}

bool ValueFieldOpen(const char* id) { return g_valueEditId == std::string(id) + "_val"; }

// ── Slider row ───────────────────────────────────────────────────────────────
float SliderRow(const char* id, float x, float* y, float width,
                const char* label, float value, float mn, float mx, float step, const char* unit) {
    const float labelY = *y;
    const float trackTop = *y + 18.f;
    const float TH = 22.f;

    // value text
    std::string vtext = FormatValue(value, step);
    if (unit && *unit) vtext += unit;
    Text(Font::MonoSm, 10.f, ImVec2(x, labelY), col::TextMute, label);
    const bool typed = ValueField(id, x + width, labelY - 1.f, vtext, &value, mn, mx);

    ImVec2 ta(x, trackTop), tb(x + width, trackTop + TH);
    Hit h = Item(id, ta, tb);
    if (h.hovered) g_sldHoverCur = true;
    if (h.held) {                              // CONTINUOUS while dragging → the thumb glides with the cursor
        g_valueEditId.clear();                 // grabbing the track ends the editor
        float mxr = (ImGui::GetIO().MousePos.x - S(ta).x) / width;
        mxr = std::clamp(mxr, 0.f, 1.f);
        value = std::clamp(mn + mxr * (mx - mn), mn, mx);
    } else if (typed || ValueFieldOpen(id)) {
        // A typed value is exact. Snapping it to the slider's grid would quietly round it.
        value = std::clamp(value, mn, mx);
    } else {
        // Wheel = one FINE step, Shift+wheel = one declared step, and the grid the value settles on
        // is the fine one. The step alone used to do all three jobs, which meant a slider declared in
        // fives could be dragged to 101 and would then round itself back to 100 on release. Shift is
        // there because a 10-to-400 range is a long way to travel one unit at a time.
        const float fine = FineStep(step);
        if (h.hovered) {
            float wheel = ImGui::GetIO().MouseWheel;
            if (wheel != 0.f) value += wheel * (ImGui::GetIO().KeyShift ? step : fine);
        }
        if (fine > 0.f) value = std::clamp(mn + std::round((value - mn) / fine) * fine, mn, mx);
        else value = std::clamp(value, mn, mx);
    }

    float pct = (mx > mn) ? (value - mn) / (mx - mn) : 0.f;
    pct = std::clamp(pct, 0.f, 1.f);
    float cy = trackTop + TH * 0.5f;
    Rect(ImVec2(x, cy - 2), ImVec2(x + width, cy + 2), col::TrackBg, 3.f);
    Rect(ImVec2(x, cy - 2), ImVec2(x + width * pct, cy + 2), Accent(), 3.f);
    ImVec2 thumb(x + width * pct, cy);
    CircleF(thumb, 7.5f, col::KnobOn);
    Circle(thumb, 7.5f, Accent(), 2.0f);

    *y = trackTop + TH;
    return value;
}

void RangeRow(const char* id, float x, float* y, float width, const char* label,
              float* lo, float* hi, float mn, float mx, float step, const char* unit) {
    const float labelY = *y;
    const float trackTop = *y + 18.f;
    const float TH = 22.f;

    auto snap = [&](float v) {                 // the fine grid, for the same reason as SliderRow
        const float fine = FineStep(step);
        if (fine > 0.f) v = mn + std::round((v - mn) / fine) * fine;
        return std::clamp(v, mn, mx);
    };

    // "lo - hi unit" value text (ASCII hyphen — the mono font's glyph range has no en dash)
    std::string vt = FormatValue(*lo, step) + " - " + FormatValue(*hi, step);
    if (unit && *unit) vt += unit;
    Text(Font::MonoSm, 10.f, ImVec2(x, labelY), col::TextMute, label);
    {
        ImVec2 ts = Measure(Font::Mono, 13.f, vt.c_str());
        Text(Font::Mono, 13.f, ImVec2(x + width - ts.x, labelY - 1.f), Accent(), vt.c_str());
    }

    ImVec2 ta(x, trackTop), tb(x + width, trackTop + TH);
    Hit h = Item(id, ta, tb);
    if (h.hovered) g_sldHoverCur = true;
    ImGuiID key = ImGui::GetID(id);
    const float cy = trackTop + TH * 0.5f;

    float pl = (mx > mn) ? (*lo - mn) / (mx - mn) : 0.f;
    float ph = (mx > mn) ? (*hi - mn) / (mx - mn) : 0.f;

    auto mouseRatio = [&] {
        return std::clamp((ImGui::GetIO().MousePos.x - S(ta).x) / width, 0.f, 1.f);
    };
    if (ImGui::IsItemActivated()) {            // pick which thumb this drag controls, then lock it
        float mr = mouseRatio();
        if (std::fabs(pl - ph) * width < 12.f) {   // thumbs overlap (can't click one precisely): defer the
            g_rangeActive[key] = -1;               // pick and decide by DRAG DIRECTION from the press point,
            g_rangePress = mr;                     // so dragging out always pulls the thumb on that side
        } else {                                   // (nearest-by-position would grab the clamped one)
            g_rangeActive[key] = (std::fabs(mr - pl) <= std::fabs(mr - ph)) ? 0 : 1;
        }
    }
    if (h.held) {                              // CONTINUOUS while dragging (smooth glide, no per-step jumps)
        float mr = mouseRatio();
        float raw = std::clamp(mn + mr * (mx - mn), mn, mx);
        auto it = g_rangeActive.find(key);
        int which = (it != g_rangeActive.end()) ? it->second : 0;
        if (which == -1) {                     // undecided (overlapping grab): the first pixel of travel off
            if      (mr > g_rangePress) which = 1;   // the press point decides the thumb — right pulls hi,
            else if (mr < g_rangePress) which = 0;   // left pulls lo — with no dead spot before it responds
            if (which != -1) g_rangeActive[key] = which;
        }
        if (which == 0)      { *lo = raw; if (*lo > *hi) *lo = *hi; }
        else if (which == 1) { *hi = raw; if (*hi < *lo) *hi = *lo; }
    } else {                                   // wheel nudges the thumb nearest the cursor by ONE step
        if (h.hovered) {                        // (precise control a short track can't give by dragging),
            float wheel = ImGui::GetIO().MouseWheel;   // then snap both ends to the grid.
            if (wheel != 0.f) {
                float mr = mouseRatio();
                if (std::fabs(mr - pl) <= std::fabs(mr - ph)) *lo += wheel * step;
                else                                         *hi += wheel * step;
            }
        }
        *lo = snap(*lo); *hi = snap(*hi);
        if (*lo > *hi) std::swap(*lo, *hi);     // a nudge can cross the thumbs — keep lo <= hi
    }
    pl = std::clamp((*lo - mn) / (mx - mn), 0.f, 1.f);
    ph = std::clamp((*hi - mn) / (mx - mn), 0.f, 1.f);

    Rect(ImVec2(x, cy - 2), ImVec2(x + width, cy + 2), col::TrackBg, 3.f);          // full track
    Rect(ImVec2(x + width * pl, cy - 2), ImVec2(x + width * ph, cy + 2), Accent(), 3.f);  // selected span
    for (float p : { pl, ph }) {
        ImVec2 thumb(x + width * p, cy);
        CircleF(thumb, 7.5f, col::KnobOn);
        Circle(thumb, 7.5f, Accent(), 2.0f);
    }

    *y = trackTop + TH;
}

// ── icons ────────────────────────────────────────────────────────────────────
namespace {
// map a 24x24 viewBox point (centered on c, scaled to `px` total) to screen
struct Box { ImVec2 o; float k; };
Box vb(ImVec2 c, float px) { float k = px / 24.f; return { ImVec2(c.x - 12 * k, c.y - 12 * k), k }; }
ImVec2 P(const Box& b, float x, float y) { return S(ImVec2(b.o.x + x * b.k, b.o.y + y * b.k)); }
} // namespace

void IconCombat(ImVec2 c, ImU32 col, float px) {       // lucide "swords"
    Box b = vb(c, px);
    float t = 1.7f * (px / 18.f);
    // Lucide authors on a 24x24 grid and so does vb(), so these are the icon's own coordinates.
    auto line = [&](float x0, float y0, float x1, float y1) {
        g_dl->AddLine(P(b, x0, y0), P(b, x1, y1), col, t);
    };
    auto poly = [&](std::initializer_list<ImVec2> pts) {
        for (const auto& pt : pts) g_dl->PathLineTo(P(b, pt.x, pt.y));
        g_dl->PathStroke(col, 0, t);
    };
    poly({ {14.5f,17.5f}, {3,6}, {3,3}, {6,3}, {17.5f,14.5f} });   // blade running down-left
    line(13, 19, 19, 13);                                          // its guard
    line(16, 16, 20, 20);
    line(19, 21, 21, 19);
    poly({ {14.5f,6.5f}, {18,3}, {21,3}, {21,6}, {17.5f,9.5f} });  // crossed blade
    line(5, 14, 9, 18);
    line(7, 17, 4, 20);
    line(3, 19, 5, 21);
}
void IconMovement(ImVec2 c, ImU32 col, float px) {     // wind (Lucide-style gusts)
    Box b = vb(c, px);
    float th = 1.7f * (px / 18.f);
    auto line = [&](float x0, float x1, float y){ g_dl->AddLine(P(b, x0, y), P(b, x1, y), col, th); };
    // each gust: a horizontal line whose right end flows into a 3/4 swirl (tangent
    // horizontal at the join, so no seam).  centres/angles are the 24px Lucide arcs.
    auto swirl = [&](float cx, float cy, float r, float a0, float a1){
        g_dl->PathArcTo(P(b, cx, cy), r * b.k, a0, a1, 28); g_dl->PathStroke(col, 0, th);
    };
    line(2.f, 11.f,   8.f);      swirl(11.f,   6.0f,  2.0f,  IM_PI * 0.5f, -2.214f);   // top, curls up
    line(2.f, 19.29f, 12.25f);   swirl(19.29f, 9.75f, 2.5f,  IM_PI * 0.5f, -2.368f);   // middle (longest), up
    line(2.f, 14.f,   16.f);     swirl(14.f,   18.0f, 2.0f, -IM_PI * 0.5f,  2.214f);   // bottom, curls down
}
void IconWorld(ImVec2 c, ImU32 col) {        // lucide "globe"
    Box b = vb(c, 18);
    float th = 1.7f;
    g_dl->AddCircle(P(b, 12, 12), 10 * b.k, col, 48, th);
    g_dl->AddLine(P(b, 2, 12), P(b, 22, 12), col, th);
    // Lucide's meridian is one 14.5-radius arc each way. Over a chord of 20 that is a sagitta of
    // 14.5 - sqrt(14.5^2 - 10^2) = 4, so the curve reaches x = 8 and x = 16; the control points are
    // set to land on that rather than eyeballed.
    g_dl->AddBezierCubic(P(b, 12, 2), P(b, 6.7f, 7), P(b, 6.7f, 17), P(b, 12, 22), col, th, 0);
    g_dl->AddBezierCubic(P(b, 12, 2), P(b, 17.3f, 7), P(b, 17.3f, 17), P(b, 12, 22), col, th, 0);
}
void IconVisuals(ImVec2 c, ImU32 col) {      // lucide "eye"
    Box b = vb(c, 18);
    float th = 1.7f;
    // Both lids are arcs of the SAME radius, mirrored about the midline, so they meet exactly at
    // (2,12) and (22,12) and the shape closes.
    //
    // The pair this replaces used centres at y=19 and y=5 with a radius that did not reach the
    // corners: the top lid crossed the midline at y=11.67 and the bottom at y=12.33, leaving a gap
    // at each end. At eighteen pixels that gap is most of the corner, which is why it read as two
    // loose curves rather than an eye.
    //
    // Geometry rather than magic numbers: half-width 10, apex 6.5 above the midline, so the radius
    // is (10^2 + 6.5^2) / (2 * 6.5) = 10.94 and the centre sits 10.94 - 6.5 = 4.44 the other side.
    // The angles are where that circle passes through the two corners.
    const float R = 10.94f;
    g_dl->PathArcTo(P(b, 12, 16.44f), R * b.k, -2.724f, -0.418f, 24); g_dl->PathStroke(col, 0, th);
    g_dl->PathArcTo(P(b, 12,  7.56f), R * b.k,  0.418f,  2.724f, 24); g_dl->PathStroke(col, 0, th);
    g_dl->AddCircle(P(b, 12, 12), 3.0f * b.k, col, 0, th);
}
void IconLegit(ImVec2 c, ImU32 col) {        // lucide "shield-check"
    Box b = vb(c, 18);
    float th = 1.7f;
    // Lucide's path, with its 1-unit corner arcs drawn as joins: at this size they are sub-pixel.
    g_dl->PathLineTo(P(b, 20, 13));
    g_dl->PathBezierCubicCurveTo(P(b, 20, 18), P(b, 16.5f, 20.5f), P(b, 12, 21.95f));
    g_dl->PathBezierCubicCurveTo(P(b, 7.5f, 20.5f), P(b, 4, 18), P(b, 4, 13));
    g_dl->PathLineTo(P(b, 4, 6));
    g_dl->PathLineTo(P(b, 5, 5));
    g_dl->PathBezierCubicCurveTo(P(b, 7, 5), P(b, 9.5f, 3.8f), P(b, 12, 2.28f));
    g_dl->PathBezierCubicCurveTo(P(b, 14.51f, 3.81f), P(b, 17, 5), P(b, 19, 5));
    g_dl->PathLineTo(P(b, 20, 6));
    g_dl->PathLineTo(P(b, 20, 13));
    g_dl->PathStroke(col, 0, th);
    g_dl->AddLine(P(b, 9, 12),  P(b, 11, 14), col, th);
    g_dl->AddLine(P(b, 11, 14), P(b, 15, 10), col, th);
}
void IconSettings(ImVec2 c, ImU32 col) {     // sliders / equalizer
    Box b = vb(c, 18);
    float th = 1.7f;
    g_dl->AddLine(P(b, 4, 21),  P(b, 4, 3),  col, th);
    g_dl->AddLine(P(b, 12, 21), P(b, 12, 3), col, th);
    g_dl->AddLine(P(b, 20, 21), P(b, 20, 3), col, th);
    g_dl->AddLine(P(b, 1.5f, 13), P(b, 6.5f, 13), col, th);   // handle on 1st
    g_dl->AddLine(P(b, 9.5f, 8),  P(b, 14.5f, 8), col, th);   // handle on 2nd
    g_dl->AddLine(P(b, 17.5f, 15),P(b, 22.5f, 15),col, th);   // handle on 3rd
}
void IconSearch(ImVec2 c, float s, ImU32 col) {
    Box b = vb(c, s);
    g_dl->AddCircle(P(b, 11, 11), 7 * b.k, col, 0, 2.0f);
    g_dl->AddLine(P(b, 16.5f, 16.5f), P(b, 21, 21), col, 2.0f);
}
void IconPlus(ImVec2 c, float s, ImU32 col, float th) {
    g_dl->AddLine(S(ImVec2(c.x, c.y - s * 0.5f)), S(ImVec2(c.x, c.y + s * 0.5f)), col, th);
    g_dl->AddLine(S(ImVec2(c.x - s * 0.5f, c.y)), S(ImVec2(c.x + s * 0.5f, c.y)), col, th);
}
void IconCheck(ImVec2 c, float s, ImU32 col, float th) {
    // design path: M5 12 l5 5 l9 -12  (24-unit viewBox), centered on its bbox (12,11)
    float k = s / 24.f;
    ImVec2 pts[3] = {
        S(ImVec2(c.x - 7.f*k, c.y + 1.f*k)),
        S(ImVec2(c.x - 2.f*k, c.y + 6.f*k)),
        S(ImVec2(c.x + 7.f*k, c.y - 6.f*k)) };
    g_dl->AddPolyline(pts, 3, col, 0, th);
    for (const ImVec2& p : pts) g_dl->AddCircleFilled(p, th * 0.5f, col);  // round joins/caps
}
void IconClose(ImVec2 c, float s, ImU32 col, float th) {
    float h = s * 0.5f;
    g_dl->AddLine(S(ImVec2(c.x - h, c.y - h)), S(ImVec2(c.x + h, c.y + h)), col, th);
    g_dl->AddLine(S(ImVec2(c.x + h, c.y - h)), S(ImVec2(c.x - h, c.y + h)), col, th);
}
void IconPencil(ImVec2 c, float s, ImU32 col, float th) {
    // SOLID 45° pencil — filled body + filled nib.  Filled shapes anti-alias cleanly at ~13px;
    // the earlier thin-outline + floating ferrule line read as noise/glitches that small.
    (void)th;
    c = ImVec2((float)(int)(c.x + 0.5f), (float)(int)(c.y + 0.5f));   // pixel-snap the center for crisp edges
    const float ax = 0.70711f, ay = -0.70711f;   // axis: tip(lower-left) -> eraser(upper-right)
    const float px = 0.70711f, py =  0.70711f;   // across the shaft
    float HL = 0.40f*s, HW = 0.15f*s, NIB = 0.26f*s;
    ImVec2 E = ImVec2(c.x + ax*HL, c.y + ay*HL);           // eraser end (flat)
    ImVec2 T = ImVec2(c.x - ax*HL, c.y - ay*HL);           // shaft end nearest the tip
    ImVec2 e1 = ImVec2(E.x + px*HW, E.y + py*HW), e2 = ImVec2(E.x - px*HW, E.y - py*HW);
    ImVec2 t1 = ImVec2(T.x + px*HW, T.y + py*HW), t2 = ImVec2(T.x - px*HW, T.y - py*HW);
    ImVec2 N  = ImVec2(T.x - ax*NIB, T.y - ay*NIB);        // graphite point
    g_dl->AddQuadFilled(S(e1), S(e2), S(t2), S(t1), col);  // solid body
    g_dl->AddTriangleFilled(S(t1), S(t2), S(N), col);      // solid pointed nib
}
void IconSaveInto(ImVec2 c, float s, ImU32 col, float th) {
    // filled pointy down-arrow into an open tray = "save current settings into this config".
    // tray is ONE connected polyline (U) so the corners can't gap/overlap like 3 separate lines did.
    c = ImVec2((float)(int)(c.x + 0.5f), (float)(int)(c.y + 0.5f));   // pixel-snap the center for crisp edges
    g_dl->AddLine(S(ImVec2(c.x, c.y - 0.42f*s)), S(ImVec2(c.x, c.y + 0.00f*s)), col, th);        // shaft
    g_dl->AddTriangleFilled(S(ImVec2(c.x - 0.18f*s, c.y - 0.05f*s)),
                            S(ImVec2(c.x + 0.18f*s, c.y - 0.05f*s)),
                            S(ImVec2(c.x,           c.y + 0.30f*s)), col);                        // pointy head
    ImVec2 tray[4] = { S(ImVec2(c.x - 0.30f*s, c.y + 0.16f*s)),
                       S(ImVec2(c.x - 0.30f*s, c.y + 0.42f*s)),
                       S(ImVec2(c.x + 0.30f*s, c.y + 0.42f*s)),
                       S(ImVec2(c.x + 0.30f*s, c.y + 0.16f*s)) };
    g_dl->AddPolyline(tray, 4, col, 0, th);
}
void IconMinimize(ImVec2 c, float s, ImU32 col, float th) {
    g_dl->AddLine(S(ImVec2(c.x - s * 0.5f, c.y)), S(ImVec2(c.x + s * 0.5f, c.y)), col, th);
}
void IconGraph(ImVec2 c, float s, ImU32 col) {
    Box b = vb(c, s);
    ImVec2 pts[5] = { P(b, 3, 17), P(b, 8, 11), P(b, 12, 14), P(b, 17, 7), P(b, 21, 12) };
    g_dl->AddPolyline(pts, 5, col, 0, 2.0f);
}
void LogoMark(ImVec2 c, float r, ImU32 col) {
    // citrus wheel: outer ring + radial spokes + center pip
    g_dl->AddCircle(S(c), r, col, 0, 1.6f);
    g_dl->AddCircle(S(c), r * 0.62f, col, 0, 1.3f);
    for (int i = 0; i < 8; i++) {
        float a = (float)i / 8 * 2 * IM_PI;
        ImVec2 p0(c.x + std::cos(a) * r * 0.18f, c.y + std::sin(a) * r * 0.18f);
        ImVec2 p1(c.x + std::cos(a) * r * 0.6f,  c.y + std::sin(a) * r * 0.6f);
        g_dl->AddLine(S(p0), S(p1), col, 1.1f);
    }
    g_dl->AddCircleFilled(S(c), r * 0.14f, col);
}

} // namespace cui
