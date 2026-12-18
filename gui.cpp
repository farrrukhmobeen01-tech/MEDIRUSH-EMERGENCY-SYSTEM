// =============================================================================
// MediRush - emergency triage and ambulance dispatch workspace.
// Raylib front end for the MASM simulation engine. Every number shown on screen
// is read from the assembly modules (patients, fleet, hospBeds, mapData, ...).
// No data in this file is invented: when the engine has no value, "-" is shown.
// =============================================================================
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "raylib.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#pragma pack(push, 1)
struct Patient {
    int id;
    unsigned char sev, prio, status, hosp, bed;
    int loc, arrive, resp, treatEnd;
    char name[8];
    int vit;
};
struct Ambulance {
    int pos;
    unsigned char state, pat, hosp, ready;
    int target, len, at, trips, busy, path[300];
};
#pragma pack(pop)

extern "C" {
    extern char mapData[], alertTxt[], logBuf[];
    extern unsigned char alertCol[];
    extern int hospIdx[], blockList[], blockCnt, patCount, doneCount, totalResp, respCount;
    extern int hpSize, gTick, paused, delayMs, sortIdx[], recordsSaved;
    extern unsigned int hospBeds[];
    extern Patient patients[];
    extern Ambulance fleet[];

    int  __stdcall CheckLogin(char*);
    void __stdcall ResetAll();
    void __stdcall GuiTick();
    void __stdcall ForceSpawn();
    int  __stdcall BlockRandom();
    void __stdcall UnblockAll();
    void __stdcall MarkReplan();
    void __stdcall AlertRoad(int);
    void __stdcall SaveLog();
    int  __stdcall CreatePatient(int, int);
    void __stdcall SortPatientIndexes();
    int  __stdcall FindPatientByID(int);
    int  __stdcall DeletePatientByID(int);
    void __stdcall CompareAlgorithmsData();
    extern unsigned int resFcfs[], resUrgent[];
}

static const int MAX_PATIENTS = 40;
static const int NUM_AMB = 3;
static const int NUM_HOSP = 3;
static const char* APP_VERSION = "2.0";

// -----------------------------------------------------------------------------
// Design tokens
// -----------------------------------------------------------------------------
static const Color C_BG       = {247, 248, 250, 255};
static const Color C_SURFACE  = {255, 255, 255, 255};
static const Color C_SIDEBAR  = {17, 24, 39, 255};
static const Color C_SIDE_HOV = {31, 41, 55, 255};
static const Color C_SIDE_ACT = {38, 50, 71, 255};
static const Color C_SIDE_TXT = {156, 163, 175, 255};
static const Color C_ACCENT   = {37, 99, 235, 255};
static const Color C_ACCENT_D = {29, 78, 216, 255};
static const Color C_ACCENT_L = {239, 246, 255, 255};
static const Color C_TEXT     = {17, 24, 39, 255};
static const Color C_MUTED    = {107, 114, 128, 255};
static const Color C_FAINT    = {156, 163, 175, 255};
static const Color C_BORDER   = {229, 231, 235, 255};
static const Color C_BORDER_D = {209, 213, 219, 255};
static const Color C_ROW      = {249, 250, 251, 255};
static const Color C_CRIT     = {220, 38, 38, 255};
static const Color C_CRIT_BG  = {254, 242, 242, 255};
static const Color C_HIGH     = {234, 88, 12, 255};
static const Color C_HIGH_BG  = {255, 247, 237, 255};
static const Color C_OK       = {22, 128, 61, 255};
static const Color C_OK_BG    = {240, 253, 244, 255};
static const Color C_AMBER    = {180, 112, 9, 255};
static const Color C_AMBER_BG = {255, 251, 235, 255};
static const Color C_VIOLET   = {109, 40, 217, 255};
static const Color C_VIOLET_BG= {245, 243, 255, 255};
static const Color C_SLATE    = {71, 85, 105, 255};
static const Color C_SLATE_BG = {241, 245, 249, 255};
static const Color C_BLOCKS   = {240, 242, 246, 255};
static const Color C_ROAD     = {255, 255, 255, 255};

static Color SevColor(int s) {
    switch (s) { case 1: return C_CRIT; case 2: return C_HIGH; case 3: return C_ACCENT;
                 case 4: return C_SLATE; case 5: return {148, 163, 184, 255}; }
    return C_MUTED;
}
static Color SevBg(int s) { return Fade(SevColor(s), 0.11f); }
static const char* SevName(int s) {
    static const char* n[] = {"Unknown", "Critical", "High", "Moderate", "Low", "Minor"};
    return (s >= 1 && s <= 5) ? n[s] : n[0];
}
static const char* StatusName(int s) {
    static const char* n[] = {"Free", "Waiting", "Assigned", "On board", "Treating", "Treated"};
    return (s >= 0 && s <= 5) ? n[s] : "Unknown";
}
static Color StatusColor(int s) {
    switch (s) { case 1: return C_AMBER; case 2: case 3: return C_ACCENT; case 4: return C_VIOLET; case 5: return C_OK; }
    return C_MUTED;
}
static Color StatusBg(int s) { return Fade(StatusColor(s), 0.11f); }
static Color Mix(Color a, Color b, float t) {
    t = std::max(0.0f, std::min(1.0f, t));
    return {(unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t),
            (unsigned char)(a.b + (b.b - a.b) * t), (unsigned char)(a.a + (b.a - a.a) * t)};
}

// -----------------------------------------------------------------------------
// Global UI state
// -----------------------------------------------------------------------------
static Font gFont, gBold;
static bool gBlocked = false;        // true while a modal/menu owns the mouse
static bool gHand = false;           // pointing-hand cursor requested this frame
static std::vector<int> gChars;      // characters typed this frame
static std::vector<std::string> gTip;// tooltip lines requested this frame
static Vector2 gTipAt{0, 0};
static float gSideW = 232;
static int gSW = 1440, gSH = 900;
static float gScale = 1.0f, gUserScale = 1.5f;   // whole-UI zoom (Ctrl + / Ctrl -)
static Vector2 Mouse() { Vector2 m = GetMousePosition(); return {m.x / gScale, m.y / gScale}; }
static void ScissorS(int x, int y, int w, int h) { BeginScissorMode((int)(x * gScale), (int)(y * gScale), (int)std::ceil(w * gScale), (int)std::ceil(h * gScale)); }

static std::unordered_map<unsigned, float> gAnim;
static unsigned HashId(const char* s, float x, float y) {
    unsigned h = 2166136261u;
    for (; s && *s; ++s) h = (h ^ (unsigned char)*s) * 16777619u;
    h = (h ^ (unsigned)(int)x) * 16777619u;
    return (h ^ (unsigned)(int)y) * 16777619u;
}
static float Anim(unsigned id, bool on, float speed = 16.0f) {
    float& v = gAnim[id];
    v += ((on ? 1.0f : 0.0f) - v) * std::min(1.0f, speed * GetFrameTime());
    return v;
}
static bool Hover(Rectangle r) { return !gBlocked && CheckCollisionPointRec(Mouse(), r); }

// -----------------------------------------------------------------------------
// Text
// -----------------------------------------------------------------------------
static void Txt(const char* s, float x, float y, float size, Color c, bool bold = false) {
    DrawTextEx(bold ? gBold : gFont, s, {std::floor(x), std::floor(y)}, size, size * 0.005f, c);
}
static float TW(const char* s, float size, bool bold = false) {
    return MeasureTextEx(bold ? gBold : gFont, s, size, size * 0.005f).x;
}
static void TxtR(const char* s, float xr, float y, float size, Color c, bool bold = false) { Txt(s, xr - TW(s, size, bold), y, size, c, bold); }
static void TxtC(const char* s, float cx, float y, float size, Color c, bool bold = false) { Txt(s, cx - TW(s, size, bold) / 2, y, size, c, bold); }
static std::string Fit(const char* s, float size, float maxW, bool bold = false) {
    std::string t = s;
    if (TW(t.c_str(), size, bold) <= maxW) return t;
    while (!t.empty() && TW((t + "...").c_str(), size, bold) > maxW) t.pop_back();
    return t + "...";
}
static void TxtFit(const char* s, float x, float y, float size, Color c, float maxW, bool bold = false) {
    std::string t = Fit(s, size, maxW, bold);
    Txt(t.c_str(), x, y, size, c, bold);
}
static const char* Ticks(int n) { static char b[8][24]; static int k = 0; k = (k + 1) & 7; std::snprintf(b[k], 24, "%d tick%s", n, n == 1 ? "" : "s"); return b[k]; }
static const char* F(const char* fmt, ...) {
    static char buf[8][256]; static int k = 0;
    k = (k + 1) & 7;
    va_list a; va_start(a, fmt); vsnprintf(buf[k], 256, fmt, a); va_end(a);
    return buf[k];
}

// -----------------------------------------------------------------------------
// Shapes
// -----------------------------------------------------------------------------
static float Roundness(Rectangle r, float radius) { return std::min(1.0f, radius * 2.0f / std::max(1.0f, std::min(r.width, r.height))); }
static void RR(Rectangle r, float radius, Color c) { DrawRectangleRounded(r, Roundness(r, radius), 8, c); }
static void RRL(Rectangle r, float radius, float th, Color c) { DrawRectangleRoundedLinesEx(r, Roundness(r, radius), 8, th, c); }
static void Card(Rectangle r, Color fill = C_SURFACE) {
    RR({r.x, r.y + 1, r.width, r.height}, 10, Fade(BLACK, 0.035f));
    RR(r, 10, fill);
    RRL(r, 10, 1.0f, C_BORDER);
}
static void Rule(float x1, float y, float x2) { DrawRectangle((int)x1, (int)y, (int)(x2 - x1), 1, C_BORDER); }
static void Ring(Vector2 c, float r, float th, Color col) { DrawRing(c, r - th / 2, r + th / 2, 0, 360, 28, col); }
static void Seg(float x1, float y1, float x2, float y2, float th, Color c) { DrawLineEx({x1, y1}, {x2, y2}, th, c); }

// -----------------------------------------------------------------------------
// Lucide-style line icons drawn with strokes (one consistent family)
// -----------------------------------------------------------------------------
enum IconId { I_GRID, I_USERS, I_AMBULANCE, I_HOSPITAL, I_CHART, I_COMPARE, I_FILE, I_SEARCH, I_PLAY, I_PAUSE,
              I_STOP, I_PLUS, I_MINUS, I_ZAP, I_BLOCK, I_CHECK, I_X, I_TRASH, I_REFRESH, I_SAVE, I_BELL, I_USER,
              I_CLOCK, I_CHEVRON, I_MENU, I_LOGOUT, I_INFO, I_ALERT, I_EYE, I_ROUTE, I_BED, I_POWER, I_NONE = -1 };
static void Icon(int id, float cx, float cy, float s, Color c) {
    const float k = s / 24.0f;                // all geometry authored on a 24 px grid
    const float w = std::max(1.5f, 1.7f * k);
    auto P = [&](float x, float y) { return Vector2{cx + (x - 12) * k, cy + (y - 12) * k}; };
    auto L = [&](float x1, float y1, float x2, float y2) { Vector2 a = P(x1, y1), b = P(x2, y2); DrawLineEx(a, b, w, c); DrawCircleV(a, w / 2, c); DrawCircleV(b, w / 2, c); };
    auto B = [&](float x, float y, float ww, float hh, float rad) { RRL({cx + (x - 12) * k, cy + (y - 12) * k, ww * k, hh * k}, rad * k, w, c); };
    auto O = [&](float x, float y, float r) { Ring(P(x, y), r * k, w, c); };
    switch (id) {
    case I_GRID: B(3, 3, 7.5f, 7.5f, 1.5f); B(13.5f, 3, 7.5f, 7.5f, 1.5f); B(3, 13.5f, 7.5f, 7.5f, 1.5f); B(13.5f, 13.5f, 7.5f, 7.5f, 1.5f); break;
    case I_USERS: O(9, 8, 3.6f); DrawRing(P(9, 21), 6.5f * k - w / 2, 6.5f * k + w / 2, 180, 360, 20, c); L(2.5f, 21, 15.5f, 21);
                  O(17.5f, 8.5f, 2.8f); DrawRing(P(17.5f, 21), 4.5f * k - w / 2, 4.5f * k + w / 2, 270, 360, 12, c); break;
    case I_AMBULANCE: B(2, 7, 12, 10, 1.5f); L(14, 10, 18, 10); L(18, 10, 21.5f, 13); L(21.5f, 13, 21.5f, 17); L(14, 17, 21.5f, 17);
                      L(8, 9.5f, 8, 14.5f); L(5.5f, 12, 10.5f, 12); O(7, 19, 1.8f); O(17.5f, 19, 1.8f); break;
    case I_HOSPITAL: B(4, 3, 16, 18, 2); L(12, 8, 12, 14); L(9, 11, 15, 11); L(9.5f, 21, 9.5f, 17); L(14.5f, 21, 14.5f, 17); break;
    case I_CHART: L(4, 20, 20, 20); L(6.5f, 20, 6.5f, 12); L(12, 20, 12, 5); L(17.5f, 20, 17.5f, 9); break;
    case I_COMPARE: L(4, 8, 19, 8); L(15.5f, 4.5f, 19, 8); L(15.5f, 11.5f, 19, 8); L(20, 16, 5, 16); L(8.5f, 12.5f, 5, 16); L(8.5f, 19.5f, 5, 16); break;
    case I_FILE: L(6, 3, 14, 3); L(14, 3, 19, 8); L(19, 8, 19, 21); L(19, 21, 5, 21); L(5, 21, 5, 4); L(14, 3, 14, 8); L(14, 8, 19, 8); L(8.5f, 13, 15.5f, 13); L(8.5f, 17, 15.5f, 17); break;
    case I_SEARCH: O(10.5f, 10.5f, 6.5f); L(15.5f, 15.5f, 20.5f, 20.5f); break;
    case I_PLAY: DrawTriangle(P(7, 4.5f), P(7, 19.5f), P(19, 12), c); break;
    case I_PAUSE: DrawRectangleV(P(6.5f, 4.5f), {4 * k, 15 * k}, c); DrawRectangleV(P(13.5f, 4.5f), {4 * k, 15 * k}, c); break;
    case I_STOP: RR({cx - 6 * k, cy - 6 * k, 12 * k, 12 * k}, 2 * k, c); break;
    case I_PLUS: L(12, 5, 12, 19); L(5, 12, 19, 12); break;
    case I_MINUS: L(5, 12, 19, 12); break;
    case I_ZAP: L(13, 2.5f, 4.5f, 13.5f); L(4.5f, 13.5f, 12, 13.5f); L(12, 13.5f, 11, 21.5f); L(11, 21.5f, 19.5f, 10.5f); L(19.5f, 10.5f, 12, 10.5f); L(12, 10.5f, 13, 2.5f); break;
    case I_BLOCK: O(12, 12, 9); L(5.7f, 5.7f, 18.3f, 18.3f); break;
    case I_CHECK: L(4.5f, 12.5f, 9.5f, 17.5f); L(9.5f, 17.5f, 19.5f, 6.5f); break;
    case I_X: L(6, 6, 18, 18); L(18, 6, 6, 18); break;
    case I_TRASH: L(4, 7, 20, 7); L(9, 7, 9, 4); L(9, 4, 15, 4); L(15, 4, 15, 7); L(6, 7, 7, 20); L(7, 20, 17, 20); L(17, 20, 18, 7); L(10, 11, 10, 16); L(14, 11, 14, 16); break;
    case I_REFRESH: DrawRing(P(12, 12), 8 * k - w / 2, 8 * k + w / 2, 20, 300, 24, c); L(20, 3.5f, 20, 9); L(20, 9, 14.5f, 9); break;
    case I_SAVE: B(4, 4, 16, 16, 2); L(8, 4, 8, 9); L(8, 9, 15, 9); L(15, 4, 15, 9); B(7.5f, 13.5f, 9, 6.5f, 1); break;
    case I_BELL: DrawRing(P(12, 10), 6 * k - w / 2, 6 * k + w / 2, 180, 360, 20, c); L(6, 10, 6, 15); L(18, 10, 18, 15); L(4, 17, 20, 17); L(4, 17, 6, 15); L(20, 17, 18, 15); L(10, 20.5f, 14, 20.5f); break;
    case I_USER: O(12, 8, 4); DrawRing(P(12, 22), 8 * k - w / 2, 8 * k + w / 2, 180, 360, 20, c); break;
    case I_CLOCK: O(12, 12, 9); L(12, 7, 12, 12); L(12, 12, 15.5f, 14); break;
    case I_CHEVRON: L(7, 10, 12, 15); L(12, 15, 17, 10); break;
    case I_MENU: L(4, 6.5f, 20, 6.5f); L(4, 12, 20, 12); L(4, 17.5f, 20, 17.5f); break;
    case I_LOGOUT: L(9, 4, 5, 4); L(5, 4, 5, 20); L(5, 20, 9, 20); L(10, 12, 20, 12); L(16, 8, 20, 12); L(16, 16, 20, 12); break;
    case I_INFO: O(12, 12, 9); L(12, 11, 12, 16.5f); L(12, 7.6f, 12, 7.7f); break;
    case I_ALERT: L(12, 3.5f, 2.5f, 20); L(2.5f, 20, 21.5f, 20); L(21.5f, 20, 12, 3.5f); L(12, 9.5f, 12, 14); L(12, 17, 12, 17.1f); break;
    case I_EYE: L(2.5f, 12, 7, 7.5f); L(7, 7.5f, 17, 7.5f); L(17, 7.5f, 21.5f, 12); L(21.5f, 12, 17, 16.5f); L(17, 16.5f, 7, 16.5f); L(7, 16.5f, 2.5f, 12); O(12, 12, 2.6f); break;
    case I_ROUTE: O(6, 18, 2.5f); O(18, 6, 2.5f); L(8.5f, 18, 14, 18); L(14, 18, 14, 12); L(14, 12, 10, 12); L(10, 12, 10, 6); L(10, 6, 15.5f, 6); break;
    case I_BED: L(3, 18, 3, 7); L(3, 14, 21, 14); L(21, 14, 21, 18); L(3, 18, 21, 18); B(5, 9.5f, 5, 4, 1); L(12, 11, 21, 11); L(21, 11, 21, 14); break;
    case I_POWER: DrawRing(P(12, 13), 7.5f * k - w / 2, 7.5f * k + w / 2, -50, 230, 24, c); L(12, 3, 12, 12); break;
    }
}

// -----------------------------------------------------------------------------
// Controls
// -----------------------------------------------------------------------------
enum BtnKind { B_PRIMARY, B_SECONDARY, B_OUTLINE, B_DANGER, B_GHOST };
static float BtnWidth(const char* label, int icon, float size = 13) {
    float w = 24 + (label && label[0] ? TW(label, size, true) : 0);
    if (icon != I_NONE) w += (label && label[0]) ? 22 : -2;
    return w;
}
static bool Button(Rectangle r, const char* label, BtnKind kind, int icon = I_NONE, bool disabled = false, const char* tip = nullptr) {
    bool hov = !disabled && Hover(r);
    unsigned id = HashId(label ? label : "", r.x, r.y);
    float h = Anim(id, hov);
    bool down = hov && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    Color fill, fg, border = BLANK;
    switch (kind) {
    case B_PRIMARY:   fill = Mix(C_ACCENT, C_ACCENT_D, h); fg = WHITE; break;
    case B_DANGER:    fill = Mix(C_CRIT, {185, 28, 28, 255}, h); fg = WHITE; break;
    case B_SECONDARY: fill = Mix({243, 244, 246, 255}, {229, 231, 235, 255}, h); fg = C_TEXT; break;
    case B_OUTLINE:   fill = Mix(C_SURFACE, C_ROW, h); fg = C_TEXT; border = Mix(C_BORDER_D, C_FAINT, h); break;
    default:          fill = Fade(C_SLATE_BG, h); fg = C_SLATE; break;
    }
    if (disabled) { fill = {243, 244, 246, 255}; fg = C_FAINT; border = kind == B_OUTLINE ? C_BORDER : BLANK; }
    if (down) fill = Mix(fill, BLACK, 0.08f);
    RR(r, 8, fill);
    if (border.a) RRL(r, 8, 1.0f, border);
    float size = 13;
    float tw = (label && label[0]) ? TW(label, size, true) : 0;
    float iw = icon != I_NONE ? 15 : 0, gap = (tw > 0 && iw > 0) ? 7 : 0;
    float x = r.x + (r.width - tw - iw - gap) / 2;
    if (icon != I_NONE) { Icon(icon, x + iw / 2, r.y + r.height / 2, 15, fg); x += iw + gap; }
    if (tw > 0) Txt(label, x, r.y + (r.height - size) / 2 - 1, size, fg, true);
    if (hov) { gHand = true; if (tip) { gTip = {tip}; gTipAt = {r.x + r.width / 2, r.y + r.height + 8}; } }
    return hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}
static float Badge(float x, float y, const char* label, Color fg, Color bg, bool dot = true) {
    float w = TW(label, 11, true) + 16 + (dot ? 11 : 0);
    RR({x, y, w, 22}, 11, bg);
    float tx = x + 8;
    if (dot) { DrawCircleV({x + 12, y + 11}, 3, fg); tx += 11; }
    Txt(label, tx, y + 5, 11, fg, true);
    return w;
}
static float BadgeW(const char* label, bool dot = true) { return TW(label, 11, true) + 16 + (dot ? 11 : 0); }
static bool Chip(Rectangle r, const char* label, bool active) {
    bool hov = Hover(r);
    float h = Anim(HashId(label, r.x, r.y), hov);
    RR(r, r.height / 2, active ? C_ACCENT_L : Mix(C_SURFACE, C_ROW, h));
    RRL(r, r.height / 2, 1.0f, active ? Fade(C_ACCENT, 0.55f) : C_BORDER_D);
    TxtC(label, r.x + r.width / 2, r.y + (r.height - 12) / 2 - 1, 12, active ? C_ACCENT : C_SLATE, true);
    if (hov) gHand = true;
    return hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}
static void Bar(Rectangle r, float frac, Color c, Color bg = {237, 240, 244, 255}) {
    RR(r, r.height / 2, bg);
    frac = std::max(0.0f, std::min(1.0f, frac));
    if (frac > 0.001f) RR({r.x, r.y, std::max(r.height, r.width * frac), r.height}, r.height / 2, c);
}
static void Skeleton(Rectangle r) {
    float t = (float)GetTime();
    float k = 0.5f + 0.5f * std::sin(t * 3.5f - r.x * 0.01f);
    RR(r, 5, Mix({236, 239, 243, 255}, {246, 247, 249, 255}, k));
}
static void ScrollTrack(Rectangle track, int total, int visible, int offset) {
    if (total <= visible) return;
    RR(track, 3, {240, 242, 245, 255});
    float th = std::max(24.0f, track.height * visible / (float)total);
    float ty = track.y + (track.height - th) * (offset / (float)(total - visible));
    RR({track.x, ty, track.width, th}, 3, {203, 209, 218, 255});
}
static void Wheel(Rectangle area, int& offset, int total, int visible) {
    if (Hover(area)) offset -= (int)GetMouseWheelMove();
    offset = std::max(0, std::min(offset, std::max(0, total - visible)));
}

// ---- text fields: one focus owner, typed characters supplied by the main loop
enum FieldMode { FM_DIGITS, FM_NAME, FM_TEXT, FM_PASSWORD };
struct Field { char buf[40]; int len = 0; Field() { buf[0] = 0; } void Clear() { len = 0; buf[0] = 0; } };
static const void* gFocus = nullptr;
static bool FieldBox(Rectangle r, Field& f, const char* placeholder, FieldMode mode, int maxLen, bool showPw = false, bool invalid = false) {
    bool hov = Hover(r);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !gBlocked) gFocus = hov ? &f : (gFocus == &f ? nullptr : gFocus);
    bool focused = gFocus == &f;
    bool entered = false;
    if (focused && !gBlocked) {
        for (int ch : gChars) {
            bool ok = false;
            if (mode == FM_DIGITS) ok = ch >= '0' && ch <= '9';
            else if (mode == FM_NAME) ok = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == ' ' || ch == '-' || ch == '.';
            else ok = ch >= 32 && ch < 127;
            if (ok && f.len < maxLen && f.len < 38) { f.buf[f.len++] = (char)ch; f.buf[f.len] = 0; }
        }
        if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && f.len > 0) f.buf[--f.len] = 0;
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) entered = true;
        if (IsKeyPressed(KEY_ESCAPE)) { if (f.len) f.Clear(); else gFocus = nullptr; }
    }
    float h = Anim(HashId(placeholder, r.x, r.y), focused);
    RR(r, 8, C_SURFACE);
    RRL(r, 8, focused ? 2.0f : 1.0f, invalid ? C_CRIT : Mix(C_BORDER_D, C_ACCENT, h));
    if (focused) RRL({r.x - 2, r.y - 2, r.width + 4, r.height + 4}, 10, 2.0f, Fade(invalid ? C_CRIT : C_ACCENT, 0.15f));
    float ty = r.y + (r.height - 14) / 2 - 1;
    if (f.len == 0) Txt(placeholder, r.x + 12, ty, 14, C_FAINT);
    else {
        std::string shown = f.buf;
        if (mode == FM_PASSWORD && !showPw) shown.assign(f.len, '*');
        Txt(shown.c_str(), r.x + 12, ty, 14, C_TEXT);
        if (focused && std::fmod(GetTime(), 1.0) < 0.55) DrawRectangle((int)(r.x + 13 + TW(shown.c_str(), 14)), (int)(r.y + 10), 1, (int)(r.height - 20), C_TEXT);
    }
    if (focused && f.len == 0 && std::fmod(GetTime(), 1.0) < 0.55) DrawRectangle((int)(r.x + 12), (int)(r.y + 10), 1, (int)(r.height - 20), C_TEXT);
    if (hov) gHand = true;
    return entered;
}

// ---- toasts
struct Toast { std::string msg; int kind; double born; };
static std::vector<Toast> gToasts;
enum { T_OK, T_WARN, T_ERR, T_INFO };
static void Notify(int kind, const std::string& msg) {
    gToasts.push_back({msg, kind, GetTime()});
    if (gToasts.size() > 4) gToasts.erase(gToasts.begin());
}
static void DrawToasts() {
    float y = gSH - 96 - 54.0f * gToasts.size();
    for (size_t i = 0; i < gToasts.size();) {
        float age = (float)(GetTime() - gToasts[i].born);
        if (age > 4.2f) { gToasts.erase(gToasts.begin() + i); continue; }
        float in = std::min(1.0f, age / 0.18f), out = age > 3.8f ? (4.2f - age) / 0.4f : 1.0f;
        float a = in * out;
        const Toast& t = gToasts[i];
        Color c = t.kind == T_OK ? C_OK : t.kind == T_WARN ? C_HIGH : t.kind == T_ERR ? C_CRIT : C_ACCENT;
        int ic = t.kind == T_OK ? I_CHECK : t.kind == T_INFO ? I_INFO : I_ALERT;
        float w = std::min(420.0f, TW(t.msg.c_str(), 13) + 74);
        Rectangle r{gSW - w - 24 + (1 - in) * 30, y, w, 46};
        RR({r.x, r.y + 3, r.width, r.height}, 10, Fade(BLACK, 0.06f * a));
        RR(r, 10, Fade(C_SURFACE, a));
        RRL(r, 10, 1, Fade(C_BORDER_D, a));
        DrawRectangleRounded({r.x, r.y + 8, 3, r.height - 16}, 1, 4, Fade(c, a));
        Icon(ic, r.x + 26, r.y + 23, 17, Fade(c, a));
        TxtFit(t.msg.c_str(), r.x + 46, r.y + 15, 13, Fade(C_TEXT, a), w - 62);
        y += 54;
        ++i;
    }
}
static void DrawTooltip() {
    if (gTip.empty()) return;
    float w = 0;
    for (auto& l : gTip) w = std::max(w, TW(l.c_str(), 12));
    float h = gTip.size() * 17 + 14;
    Rectangle r{gTipAt.x, gTipAt.y, w + 22, h};
    r.x = std::min(r.x, gSW - r.width - 10.0f); r.y = std::min(r.y, gSH - r.height - 10.0f);
    r.x = std::max(10.0f, r.x);
    RR(r, 7, C_SIDEBAR);
    for (size_t i = 0; i < gTip.size(); ++i) Txt(gTip[i].c_str(), r.x + 11, r.y + 7 + i * 17, 12, i == 0 && gTip.size() > 1 ? WHITE : Color{229, 231, 235, 255}, i == 0 && gTip.size() > 1);
}

// ---- table column layout: low-priority columns are dropped when the window is narrow
struct Col { const char* title; float w; int prio; bool right; };
static int LayoutCols(const std::vector<Col>& cols, float avail, std::vector<float>& ox, std::vector<float>& ow, std::vector<bool>& vis) {
    size_t n = cols.size();
    vis.assign(n, true); ox.assign(n, 0); ow.assign(n, 0);
    auto total = [&]() { float t = 0; for (size_t i = 0; i < n; ++i) if (vis[i]) t += cols[i].w; return t; };
    while (total() > avail) {
        int worst = -1;
        for (size_t i = 0; i < n; ++i) if (vis[i] && cols[i].prio > 0 && (worst < 0 || cols[i].prio > cols[worst].prio)) worst = (int)i;
        if (worst < 0) break;
        vis[worst] = false;
    }
    float scale = avail / total(), x = 0;
    for (size_t i = 0; i < n; ++i) if (vis[i]) { ox[i] = x; ow[i] = cols[i].w * scale; x += ow[i]; }
    return (int)n;
}
static void TableHeader(const std::vector<Col>& cols, const std::vector<float>& ox, const std::vector<float>& ow, const std::vector<bool>& vis, float x, float y, float w) {
    RR({x, y, w, 34}, 6, C_ROW);
    for (size_t i = 0; i < cols.size(); ++i) if (vis[i]) {
        if (cols[i].right) TxtR(cols[i].title, x + ox[i] + ow[i] - 12, y + 11, 10.5f, C_MUTED, true);
        else Txt(cols[i].title, x + ox[i] + 12, y + 11, 10.5f, C_MUTED, true);
    }
}

// =============================================================================
// Engine data helpers (read-only views of the MASM state)
// =============================================================================
enum Page { PG_LIVE, PG_PATIENTS, PG_AMBULANCES, PG_HOSPITALS, PG_ANALYTICS, PG_COMPARE, PG_LOGS, PG_SEARCH, PG_COUNT };
enum Modal { M_NONE, M_ADD, M_DELETE, M_COMPARE, M_DETAIL, M_ENDSIM, M_NEWSHIFT, M_EXIT };
enum SimState { SIM_READY, SIM_RUNNING, SIM_PAUSED, SIM_COMPLETE, SIM_ENDED };

static Page gPage = PG_LIVE;
static Modal gModal = Modal::M_NONE;
static float gModalT = 0;
static int gMenu = 0;                // 0 none, 1 notifications, 2 profile
static bool gUserCollapse = false;
static int gUser = 0;                // 0 signed out, 1 Farrukh, 2 Abdullah
static bool gQuit = false;
static int gDetailId = 0, gDeleteId = 0;
static int gSelAmb = 0;
static bool gStarted = false, gEnded = false;
static int gPrev[3] = {0, 0, 0};
static float gAccum = 0;
static bool gLogDirty = true;
static bool gHasComparison = false;
static double gPageSince = 0;

static void OpenModal(Modal m) { gModal = m; gModalT = 0; gFocus = nullptr; }
static void CloseModal() { gModal = Modal::M_NONE; }

static int FreeBedsAll(int h) { int n = 0; for (int b = 0; b < 8; ++b) if ((hospBeds[h] >> b) & 1) ++n; return n; }
static int FreeBedsIcu(int h) { return (int)(hospBeds[h] & 1) + (int)((hospBeds[h] >> 1) & 1); }
static int AmbFor(int slot) { for (int a = 0; a < NUM_AMB; ++a) if (fleet[a].state && fleet[a].pat == slot) return a; return -1; }
static int WaitTicks(const Patient& p) { return (p.status >= 3) ? p.resp : std::max(0, gTick - p.arrive); }
static int SlotById(int id) { return FindPatientByID(id); }
static SimState GetSim() {
    if (gEnded) return SIM_ENDED;
    if (doneCount >= MAX_PATIENTS) return SIM_COMPLETE;
    if (!gStarted) return SIM_READY;
    return paused ? SIM_PAUSED : SIM_RUNNING;
}
static int CountStatus(int lo, int hi) { int n = 0; for (int i = 0; i < patCount; ++i) if (patients[i].status >= lo && patients[i].status <= hi) ++n; return n; }
static int IdleAmbulances() { int n = 0; for (int a = 0; a < NUM_AMB; ++a) if (fleet[a].state == 0) ++n; return n; }
static int BedsInUse() { int n = 0; for (int h = 0; h < NUM_HOSP; ++h) n += 8 - FreeBedsAll(h); return n; }
static float AvgResponse() { return respCount ? (float)totalResp / respCount : 0.0f; }
static std::string TrimRight(const char* s, int n) { std::string t(s, strnlen(s, n)); while (!t.empty() && t.back() == ' ') t.pop_back(); return t; }
static std::string PatName(const Patient& p) { return TrimRight(p.name, 8); }

// ---- simulation actions (all of them call the real engine procedures)
static void ActNewShift() {
    ResetAll();
    gStarted = false; gEnded = false; gAccum = 0; gSelAmb = 0;
    for (int a = 0; a < NUM_AMB; ++a) gPrev[a] = fleet[a].pos;
    gLogDirty = true;
}
static void ActSave() {
    SaveLog();
    std::error_code ec;
    bool ok = std::filesystem::exists("medirush_log.txt", ec) && !ec;
    gLogDirty = true;
    if (ok) Notify(T_OK, F("Saved %d patient record%s to medirush_log.txt", doneCount, doneCount == 1 ? "" : "s"));
    else Notify(T_ERR, "Could not write medirush_log.txt (check folder permissions)");
}
static void ActToggleRun() {
    SimState s = GetSim();
    if (s == SIM_READY) { gStarted = true; paused = 0; Notify(T_INFO, "Simulation started"); }
    else if (s == SIM_RUNNING) { paused = 1; Notify(T_INFO, "Simulation paused"); }
    else if (s == SIM_PAUSED) { paused = 0; Notify(T_INFO, "Simulation resumed"); }
}
static void ActBlock() {
    int ok = BlockRandom();
    AlertRoad(ok);
    MarkReplan();
    if (ok) Notify(T_WARN, F("Road closed. %d closed in total, active routes will re-plan", blockCnt));
    else Notify(T_WARN, "No further road can be closed right now (limit reached or all cells in use)");
}
static void ActUnblock() {
    if (blockCnt == 0) { Notify(T_INFO, "No roads are currently closed"); return; }
    int n = blockCnt;
    UnblockAll(); AlertRoad(2); MarkReplan();
    Notify(T_OK, F("%d road%s reopened, active routes will re-plan", n, n == 1 ? "" : "s"));
}
static void ActEmergency() {
    if (patCount >= MAX_PATIENTS) { Notify(T_WARN, F("Shift quota reached (%d emergencies)", MAX_PATIENTS)); return; }
    int before = patCount;
    ForceSpawn();
    if (patCount > before) Notify(T_INFO, F("New emergency MR-%04d reported (%s)", patients[patCount - 1].id, SevName(patients[patCount - 1].sev)));
    else Notify(T_WARN, "Could not place a new emergency on an open road cell");
}
static void ActSpeed(int dir) {   // dir>0 faster
    if (dir > 0 && delayMs > 60) delayMs -= 50;
    if (dir < 0 && delayMs < 950) delayMs += 50;
}
static void SimUpdate() {
    SimState s = GetSim();
    if (s != SIM_RUNNING) return;
    gAccum += GetFrameTime() * 1000.0f;
    if (gAccum >= delayMs) {
        for (int a = 0; a < NUM_AMB; ++a) gPrev[a] = fleet[a].pos;
        int doneBefore = doneCount;
        GuiTick();
        gAccum = 0;
        if (doneCount > doneBefore) gLogDirty = true;
        if (doneCount >= MAX_PATIENTS) {
            SaveLog(); gLogDirty = true;
            Notify(T_OK, "Shift complete. Patient log saved to medirush_log.txt");
        }
    }
}
static float Blend() { return GetSim() == SIM_RUNNING && delayMs > 0 ? std::min(gAccum / delayMs, 1.0f) : 1.0f; }

// =============================================================================
// City map
// =============================================================================
struct MapGeo { float x0, y0, cs; };
static MapGeo MakeGeo(Rectangle a) {
    float cs = std::min(a.width / 40.0f, a.height / 20.0f);
    return {a.x + (a.width - cs * 40) / 2, a.y + (a.height - cs * 20) / 2, cs};
}
static Vector2 CellC(const MapGeo& g, int idx) { return {g.x0 + (idx % 64) * g.cs + g.cs / 2, g.y0 + (idx / 64) * g.cs + g.cs / 2}; }
static int CellAt(const MapGeo& g, Vector2 p) {
    int c = (int)std::floor((p.x - g.x0) / g.cs), r = (int)std::floor((p.y - g.y0) / g.cs);
    return (c < 0 || c >= 40 || r < 0 || r >= 20) ? -1 : r * 64 + c;
}
static bool IsPatientAt(int cell) {
    for (int i = 0; i < patCount; ++i) if (patients[i].loc == cell && patients[i].status != 5) return true;
    return false;
}
static const char* CellText(int idx) { return F("Row %d, Col %d", idx / 64, idx % 64); }

static void DrawMapBase(const MapGeo& g, bool showBlocked = true) {
    Rectangle full{g.x0, g.y0, g.cs * 40, g.cs * 20};
    RR(full, 8, C_BLOCKS);
    ScissorS((int)full.x, (int)full.y, (int)full.width + 1, (int)full.height + 1);
    for (int r = 0; r < 20; ++r) for (int c = 0; c < 40; ++c) {
        char ch = mapData[r * 64 + c];
        float x = g.x0 + c * g.cs, y = g.y0 + r * g.cs;
        if (ch == '#') DrawRectangle((int)x + 1, (int)y + 1, (int)g.cs - 1, (int)g.cs - 1, {232, 235, 241, 255});
        else DrawRectangle((int)std::floor(x), (int)std::floor(y), (int)std::ceil(g.cs) + 1, (int)std::ceil(g.cs) + 1, (ch == 'X' && showBlocked) ? C_CRIT_BG : C_ROAD);
    }
    EndScissorMode();
    RRL(full, 8, 1.0f, C_BORDER);
}
static void DrawRoutes(const MapGeo& g, int focus) {
    for (int a = 0; a < NUM_AMB; ++a) {
        const Ambulance& m = fleet[a];
        if (!m.state || !m.ready) continue;
        bool isFocus = focus < 0 || focus == a;
        Color col = Fade(m.state == 1 ? C_HIGH : C_ACCENT, isFocus ? 0.85f : 0.18f);
        float th = (focus == a ? 4.0f : 2.6f) * std::max(0.7f, g.cs / 14.0f);
        for (int k = m.at; k < m.len && k < 299; ++k) Seg(CellC(g, m.path[k]).x, CellC(g, m.path[k]).y, CellC(g, m.path[k + 1]).x, CellC(g, m.path[k + 1]).y, th, col);
    }
}
static void DrawAmbulanceMarker(Vector2 p, int state, int num, float scale) {
    Color col = state == 0 ? C_OK : state == 1 ? C_HIGH : C_ACCENT;
    float w = 26 * scale, h = 17 * scale;
    RR({p.x - w / 2, p.y - h / 2 + 1, w, h}, 4 * scale, Fade(BLACK, 0.12f));
    RR({p.x - w / 2, p.y - h / 2, w, h}, 4 * scale, C_SURFACE);
    RRL({p.x - w / 2, p.y - h / 2, w, h}, 4 * scale, 1.8f, col);
    DrawRectangle((int)(p.x - 1.5f * scale - 3 * scale), (int)(p.y - 4.5f * scale), (int)(3 * scale), (int)(9 * scale), C_CRIT);
    DrawRectangle((int)(p.x - 4.5f * scale - 3 * scale), (int)(p.y - 1.5f * scale), (int)(9 * scale), (int)(3 * scale), C_CRIT);
    Txt(F("A%d", num), p.x + 2 * scale, p.y - 5.5f * scale, 9.5f * scale, col, true);
}
static void DrawHospitalMarker(Vector2 p, int n, float cs) {
    float s = std::max(16.0f, cs * 1.45f);
    RR({p.x - s / 2, p.y - s / 2 + 1, s, s}, 4, Fade(BLACK, 0.14f));
    RR({p.x - s / 2, p.y - s / 2, s, s}, 4, C_SIDEBAR);
    DrawRectangle((int)(p.x - 1.5f), (int)(p.y - s * 0.28f), 3, (int)(s * 0.56f), WHITE);
    DrawRectangle((int)(p.x - s * 0.28f), (int)(p.y - 1.5f), (int)(s * 0.56f), 3, WHITE);
    Txt(F("H%d", n), p.x - s / 2, p.y - s / 2 - 13, 10.5f, C_TEXT, true);
}
// Draws the whole live map. Returns the slot of a patient marker clicked this frame, or -1.
static int DrawCity(Rectangle area, int focusAmb, bool interactive, const int* prev, float blend) {
    MapGeo g = MakeGeo(area);
    DrawMapBase(g);
    DrawRoutes(g, focusAmb);
    for (int b = 0; b < blockCnt; ++b) {
        Vector2 p = CellC(g, blockList[b]); float d = g.cs * 0.28f;
        Seg(p.x - d, p.y - d, p.x + d, p.y + d, 2.4f, C_CRIT); Seg(p.x + d, p.y - d, p.x - d, p.y + d, 2.4f, C_CRIT);
    }
    for (int h = 0; h < NUM_HOSP; ++h) DrawHospitalMarker(CellC(g, hospIdx[h]), h + 1, g.cs);
    float pr = std::max(4.5f, g.cs * 0.36f);
    for (int i = 0; i < patCount; ++i) {
        const Patient& p = patients[i];
        if (p.status != 1 && p.status != 2) continue;
        Vector2 c = CellC(g, p.loc);
        if (p.sev == 1 && p.status == 1) { float t = (float)std::fmod(GetTime(), 1.4) / 1.4f; Ring(c, pr + 2 + t * 8, 1.6f, Fade(C_CRIT, 0.5f * (1 - t))); }
        DrawCircleV(c, pr + 1.8f, WHITE);
        DrawCircleV(c, pr, SevColor(p.sev));
        if (p.status == 2) Ring(c, pr + 3.2f, 1.5f, Fade(C_ACCENT, 0.8f));
    }
    for (int a = 0; a < NUM_AMB; ++a) {
        Vector2 f = CellC(g, prev[a]), t = CellC(g, fleet[a].pos);
        Vector2 p{f.x + (t.x - f.x) * blend, f.y + (t.y - f.y) * blend};
        if (fleet[a].state == 0 && fleet[a].pos == hospIdx[a]) { p.x += g.cs * 1.5f; p.y += g.cs * 0.9f; }
        DrawAmbulanceMarker(p, fleet[a].state, a + 1, std::max(0.85f, std::min(1.3f, g.cs / 16.0f)));
    }
    // hover tooltips and marker clicks
    int clicked = -1;
    Vector2 m = Mouse();
    if (interactive && Hover({g.x0, g.y0, g.cs * 40, g.cs * 20})) {
        std::vector<std::string> lines;
        for (int a = 0; a < NUM_AMB && lines.empty(); ++a) {
            Vector2 f = CellC(g, gPrev[a]), t = CellC(g, fleet[a].pos);
            Vector2 p{f.x + (t.x - f.x) * blend, f.y + (t.y - f.y) * blend};
            if (std::fabs(m.x - p.x) < 15 && std::fabs(m.y - p.y) < 11) {
                lines.push_back(F("Ambulance %d", a + 1));
                lines.push_back(fleet[a].state == 0 ? "Available" : fleet[a].state == 1 ? "Heading to patient" : "Transporting to hospital");
                if (fleet[a].state) lines.push_back(F("Patient MR-%04d, %d ticks to go", patients[fleet[a].pat].id, std::max(0, fleet[a].len - fleet[a].at)));
            }
        }
        for (int h = 0; h < NUM_HOSP && lines.empty(); ++h) {
            Vector2 p = CellC(g, hospIdx[h]);
            if (std::fabs(m.x - p.x) < 12 && std::fabs(m.y - p.y) < 12) {
                lines.push_back(F("Hospital %d", h + 1));
                lines.push_back(F("%d of 8 beds free (%d ICU)", FreeBedsAll(h), FreeBedsIcu(h)));
            }
        }
        for (int i = 0; i < patCount && lines.empty(); ++i) {
            const Patient& p = patients[i];
            if (p.status != 1 && p.status != 2) continue;
            Vector2 c = CellC(g, p.loc);
            if (std::hypot(m.x - c.x, m.y - c.y) < pr + 4) {
                lines.push_back(F("MR-%04d  %s", p.id, PatName(p).c_str()));
                lines.push_back(F("%s - %s", SevName(p.sev), StatusName(p.status)));
                lines.push_back("Click for details");
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) clicked = i;
                gHand = true;
            }
        }
        if (!lines.empty()) { gTip = lines; gTipAt = {m.x + 14, m.y + 14}; }
    }
    return clicked;
}

// =============================================================================
// Application chrome: sidebar, top bar, menus
// =============================================================================
struct NavDef { const char* label; const char* title; const char* sub; int icon; };
static const NavDef NAV[PG_COUNT] = {
    {"Live operations",  "Live operations",    "Monitor emergencies, ambulance dispatch and hospital capacity in real time.", I_GRID},
    {"Patients",         "Patient management", "Register, search, sort and review every emergency case in this shift.", I_USERS},
    {"Ambulances",       "Ambulance fleet",    "Dispatch status, routes and arrival estimates for each unit.", I_AMBULANCE},
    {"Hospitals",        "Hospital capacity",  "Bed availability and patient allocation across the three hospitals.", I_HOSPITAL},
    {"Analytics",        "Analytics and shift statistics", "Operational performance measured from the current shift.", I_CHART},
    {"Algorithm study",  "Algorithm comparison", "First-come-first-served against urgency-first scheduling on identical emergencies.", I_COMPARE},
    {"Saved logs",       "Saved patient logs", "Records exported by the assembly file module to medirush_log.txt.", I_FILE},
    {"Patient search",   "Patient search",     "Look up a case by patient ID and see its assigned resources.", I_SEARCH},
};
static float gContentX = 260, gContentW = 1000;

static void SidebarItem(Page p, float y, bool collapsed) {
    Rectangle r{collapsed ? 12.0f : 12.0f, y, gSideW - 24, 40};
    bool act = gPage == p, hov = Hover(r);
    float h = Anim(HashId(NAV[p].label, r.x, r.y), hov);
    if (act) RR(r, 8, C_SIDE_ACT); else if (h > 0.01f) RR(r, 8, Fade(C_SIDE_HOV, h));
    if (act) RR({r.x, r.y + 9, 3, r.height - 18}, 1.5f, {96, 165, 250, 255});
    Color c = act ? WHITE : Mix(C_SIDE_TXT, WHITE, h * 0.8f);
    Icon(NAV[p].icon, collapsed ? r.x + r.width / 2 : r.x + 26, r.y + r.height / 2, 18, c);
    if (!collapsed) Txt(NAV[p].label, r.x + 48, r.y + 12, 14, c, act);
    if (hov) {
        gHand = true;
        if (collapsed) { gTip = {NAV[p].label}; gTipAt = {r.x + r.width + 10, r.y + 8}; }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { if (gPage != p) gPageSince = GetTime(); gPage = p; gMenu = 0; if (p == PG_LOGS) gLogDirty = true; }
    }
}
static void DrawSidebar() {
    bool collapsed = gSideW < 100;
    DrawRectangle(0, 0, (int)gSideW, gSH, C_SIDEBAR);
    // brand
    RR({collapsed ? 18.0f : 20.0f, 14, 36, 36}, 9, C_ACCENT);
    DrawRectangle((int)((collapsed ? 18 : 20) + 15), 21, 6, 22, WHITE);
    DrawRectangle((int)((collapsed ? 18 : 20) + 7), 29, 22, 6, WHITE);
    if (!collapsed) { Txt("MediRush", 68, 15, 19, WHITE, true); Txt("Emergency response", 68, 38, 11, C_SIDE_TXT); }
    DrawRectangle(0, 64, (int)gSideW, 1, {31, 41, 55, 255});
    float y = 80;
    const struct { const char* name; Page first; Page last; } groups[] = {
        {"OPERATIONS", PG_LIVE, PG_HOSPITALS}, {"INSIGHTS", PG_ANALYTICS, PG_COMPARE}, {"RECORDS", PG_LOGS, PG_SEARCH}};
    for (auto& grp : groups) {
        if (!collapsed) Txt(grp.name, 24, y, 10, {107, 114, 128, 255}, true); else DrawRectangle(24, (int)y + 5, (int)gSideW - 48, 1, {31, 41, 55, 255});
        y += 22;
        for (int p = grp.first; p <= grp.last; ++p) { SidebarItem((Page)p, y, collapsed); y += 44; }
        y += 10;
    }
    // footer: connection status and version
    float fy = gSH - 74;
    DrawRectangle(0, (int)fy - 8, (int)gSideW, 1, {31, 41, 55, 255});
    float pulse = 0.5f + 0.5f * std::sin((float)GetTime() * 2.5f);
    DrawCircleV({collapsed ? gSideW / 2 : 30.0f, fy + 14}, 7, Fade(C_OK, 0.25f * pulse));
    DrawCircleV({collapsed ? gSideW / 2 : 30.0f, fy + 14}, 3.5f, {74, 222, 128, 255});
    if (!collapsed) {
        Txt("MASM engine linked", 46, fy + 6, 12, {229, 231, 235, 255}, true);
        Txt(F("Version %s  |  Win32", APP_VERSION), 46, fy + 24, 11, C_SIDE_TXT);
    }
}
static std::vector<std::pair<std::string, Color>> AlertList() {
    std::vector<std::pair<std::string, Color>> out;
    for (int i = 2; i >= 0; --i) {
        std::string t = TrimRight(alertTxt + i * 36, 36);
        size_t k = t.find_first_not_of(' ');
        if (k == std::string::npos) continue;
        int c = alertCol[i] & 15;
        Color col = c == 12 ? C_CRIT : c == 14 ? C_HIGH : c == 10 ? C_OK : C_ACCENT;
        out.push_back({t.substr(k), col});
    }
    return out;
}
static void DrawTopbar() {
    float x0 = gSideW;
    DrawRectangle((int)x0, 0, gSW - (int)x0, 64, C_SURFACE);
    DrawRectangle((int)x0, 63, gSW - (int)x0, 1, C_BORDER);
    if (Button({x0 + 16, 14, 36, 36}, "", B_GHOST, I_MENU, false, gSideW > 100 ? "Collapse sidebar" : "Expand sidebar")) gUserCollapse = !gUserCollapse;
    Txt("MediRush", x0 + 68, 23, 13, C_MUTED);
    Icon(I_CHEVRON, x0 + 68 + TW("MediRush", 13) + 14, 32, 12, C_FAINT);
    Txt(NAV[gPage].label, x0 + 68 + TW("MediRush", 13) + 26, 22, 14, C_TEXT, true);

    float x = gSW - 20;
    // profile
    const char* uname = gUser == 1 ? "Farrukh" : "Abdullah";
    float pw = 150;
    Rectangle prof{x - pw, 10, pw, 44};
    bool ph = Hover(prof);
    if (ph || gMenu == 2) RR(prof, 8, C_ROW);
    DrawCircleV({prof.x + 24, 32}, 15, C_ACCENT_L);
    TxtC(gUser == 1 ? "F" : "A", prof.x + 24, 24, 14, C_ACCENT, true);
    Txt(uname, prof.x + 47, 15, 13, C_TEXT, true);
    Txt("Administrator", prof.x + 47, 31, 11, C_MUTED);
    Icon(I_CHEVRON, prof.x + pw - 14, 32, 12, C_FAINT);
    if (ph) { gHand = true; if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) gMenu = gMenu == 2 ? 0 : 2; }
    x = prof.x - 10;
    // notifications
    auto alerts = AlertList();
    Rectangle bell{x - 40, 12, 40, 40};
    bool bh = Hover(bell);
    if (bh || gMenu == 1) RR(bell, 8, C_ROW);
    Icon(I_BELL, bell.x + 20, 32, 19, C_SLATE);
    if (!alerts.empty()) { DrawCircleV({bell.x + 28, 19}, 8, C_CRIT); TxtC(F("%d", (int)alerts.size()), bell.x + 28, 13.5f, 10.5f, WHITE, true); }
    if (bh) { gHand = true; if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) gMenu = gMenu == 1 ? 0 : 1; }
    x = bell.x - 8;
    DrawRectangle((int)x - 1, 18, 1, 28, C_BORDER);
    x -= 16;
    // clock and shift tick
    time_t now = time(nullptr); tm lt{};
#ifdef _WIN32
    localtime_s(&lt, &now);
#else
    localtime_r(&now, &lt);
#endif
    char clk[16]; std::snprintf(clk, sizeof(clk), "%02d:%02d", lt.tm_hour, lt.tm_min);
    float cw = 112;
    Icon(I_CLOCK, x - cw + 8, 32, 15, C_MUTED);
    Txt(clk, x - cw + 22, 16, 13, C_TEXT, true);
    Txt(F("Shift tick %05d", gTick), x - cw + 22, 33, 11, C_MUTED);
    x -= cw + 14;
    DrawRectangle((int)x, 18, 1, 28, C_BORDER);
    x -= 14;
    // simulation status
    SimState s = GetSim();
    const char* sl[] = {"Ready", "Running", "Paused", "Shift complete", "Ended"};
    Color sc[] = {C_SLATE, C_OK, C_AMBER, C_ACCENT, C_SLATE};
    Color sb[] = {C_SLATE_BG, C_OK_BG, C_AMBER_BG, C_ACCENT_L, C_SLATE_BG};
    float bw = BadgeW(sl[s]);
    Badge(x - bw, 21, sl[s], sc[s], sb[s]);
    if (s == SIM_RUNNING) { float t = (float)std::fmod(GetTime(), 1.6) / 1.6f; Ring({x - bw + 12, 32}, 3 + t * 6, 1.4f, Fade(C_OK, 0.5f * (1 - t))); }
    Txt("Simulation", x - bw - TW("Simulation", 11) - 8, 26, 11, C_MUTED);
}
static void DrawMenus() {
    if (!gMenu) return;
    Rectangle r;
    if (gMenu == 1) {
        auto alerts = AlertList();
        float h = 54 + std::max(1, (int)alerts.size()) * 44 + 8;
        r = {gSW - 360.0f, 62, 340, h};
        RR({r.x, r.y + 3, r.width, r.height}, 10, Fade(BLACK, 0.07f)); RR(r, 10, C_SURFACE); RRL(r, 10, 1, C_BORDER);
        Txt("Notifications", r.x + 16, r.y + 15, 14, C_TEXT, true);
        Txt("Latest engine alerts", r.x + 16, r.y + 33, 11, C_MUTED);
        Rule(r.x, r.y + 52, r.x + r.width);
        if (alerts.empty()) Txt("No alerts yet. Start the simulation to see activity.", r.x + 16, r.y + 70, 12, C_MUTED);
        for (size_t i = 0; i < alerts.size(); ++i) {
            float y = r.y + 58 + i * 44;
            DrawCircleV({r.x + 22, y + 21}, 4, alerts[i].second);
            TxtFit(alerts[i].first.c_str(), r.x + 38, y + 14, 12.5f, C_TEXT, r.width - 54);
        }
    } else {
        r = {gSW - 20 - 190.0f, 58, 190, 150};
        RR({r.x, r.y + 3, r.width, r.height}, 10, Fade(BLACK, 0.07f)); RR(r, 10, C_SURFACE); RRL(r, 10, 1, C_BORDER);
        Txt(gUser == 1 ? "Farrukh" : "Abdullah", r.x + 16, r.y + 14, 13, C_TEXT, true);
        Txt("Administrator", r.x + 16, r.y + 32, 11, C_MUTED);
        Rule(r.x, r.y + 54, r.x + r.width);
        Rectangle o1{r.x + 8, r.y + 60, r.width - 16, 38}, o2{r.x + 8, r.y + 100, r.width - 16, 38};
        for (int i = 0; i < 2; ++i) {
            Rectangle o = i ? o2 : o1; bool hv = Hover(o);
            if (hv) { RR(o, 7, C_ROW); gHand = true; }
            Icon(i ? I_POWER : I_LOGOUT, o.x + 18, o.y + 19, 16, i ? C_CRIT : C_SLATE);
            Txt(i ? "Exit application" : "Sign out", o.x + 38, o.y + 12, 13, i ? C_CRIT : C_TEXT, false);
            if (hv && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { gMenu = 0; if (i) OpenModal(M_EXIT); else { gUser = 0; gFocus = nullptr; } }
        }
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !CheckCollisionPointRec(Mouse(), r)) {
        Rectangle bellR{gSW - 20 - 150 - 10 - 40.0f, 12, 40, 40}, profR{gSW - 170.0f, 10, 150, 44};
        if (!CheckCollisionPointRec(Mouse(), bellR) && !CheckCollisionPointRec(Mouse(), profR)) gMenu = 0;
    }
    if (IsKeyPressed(KEY_ESCAPE)) gMenu = 0;
}

// ---- page heading and KPI cards
static float PageTop() { return 64 + 22; }
static void Heading(Page p) {
    Txt(NAV[p].title, gContentX, PageTop(), 25, C_TEXT, true);
    Txt(NAV[p].sub, gContentX, PageTop() + 33, 13, C_MUTED);
}
static const float CONTENT_Y = 64 + 22 + 62;   // first row below the heading
static void Kpi(Rectangle r, const char* label, const char* value, const char* foot, int icon, Color accent) {
    Card(r);
    RR({r.x + 14, r.y + 14, 34, 34}, 8, Fade(accent, 0.11f));
    Icon(icon, r.x + 31, r.y + 31, 18, accent);
    TxtFit(label, r.x + 58, r.y + 13, 11, C_MUTED, r.width - 68, true);
    Txt(value, r.x + 58, r.y + 28, 22, C_TEXT, true);
    TxtFit(foot, r.x + 14, r.y + r.height - 24, 11, C_MUTED, r.width - 24);
}

// =============================================================================
// Live operations
// =============================================================================
static void SideSection(Rectangle r, const char* title, const char* right = nullptr) {
    Card(r);
    Txt(title, r.x + 16, r.y + 13, 14, C_TEXT, true);
    if (right) TxtR(right, r.x + r.width - 16, r.y + 15, 11, C_MUTED);
}
static void DrawLive() {
    Heading(PG_LIVE);
    float x = gContentX, w = gContentW;
    // speed control sits on the heading line
    float sx = x + w - 218;
    Txt("Speed", sx - 44, PageTop() + 10, 12, C_MUTED, true);
    if (Button({sx, PageTop() + 2, 34, 32}, "", B_OUTLINE, I_MINUS, delayMs >= 950, "Slower (-)")) ActSpeed(-1);
    Rectangle disp{sx + 40, PageTop() + 2, 100, 32};
    RR(disp, 8, C_SURFACE); RRL(disp, 8, 1, C_BORDER_D);
    TxtC(F("%.1f ticks/s", 1000.0f / std::max(1, delayMs)), disp.x + 50, disp.y + 9, 12.5f, C_TEXT, true);
    if (Button({sx + 146, PageTop() + 2, 34, 32}, "", B_OUTLINE, I_PLUS, delayMs <= 60, "Faster (+)")) ActSpeed(1);

    // KPI row
    float gap = 12, kw = (w - gap * 5) / 6, ky = CONTENT_Y, kh = 82;
    int active = CountStatus(1, 4), crit = 0;
    for (int i = 0; i < patCount; ++i) if (patients[i].sev == 1 && patients[i].status != 5) ++crit;
    Kpi({x, ky, kw, kh}, "SHIFT TICK", F("%d", gTick), F("%d ms per tick", delayMs), I_CLOCK, C_ACCENT);
    Kpi({x + (kw + gap), ky, kw, kh}, "ACTIVE PATIENTS", F("%d", active), F("%d registered this shift", patCount), I_USERS, C_ACCENT);
    Kpi({x + (kw + gap) * 2, ky, kw, kh}, "TREATED", F("%d / %d", doneCount, MAX_PATIENTS), "Completed this shift", I_CHECK, C_OK);
    Kpi({x + (kw + gap) * 3, ky, kw, kh}, "CRITICAL CASES", F("%d", crit), "Level 1, not yet treated", I_ALERT, C_CRIT);
    Kpi({x + (kw + gap) * 4, ky, kw, kh}, "FREE UNITS", F("%d / %d", IdleAmbulances(), NUM_AMB), "Available for dispatch", I_AMBULANCE, C_HIGH);
    int used = BedsInUse();
    Kpi({x + (kw + gap) * 5, ky, kw, kh}, "BED OCCUPANCY", F("%d%%", used * 100 / (NUM_HOSP * 8)), F("%d of %d beds in use", used, NUM_HOSP * 8), I_BED, C_VIOLET);

    // controls bar (bottom)
    float barH = 56, barY = gSH - 20 - barH;
    float mapY = ky + kh + 12, mapH = barY - 12 - mapY;
    float sideW = std::max(300.0f, std::min(350.0f, w * 0.33f)), mapW = w - sideW - 12;
    Rectangle mapCard{x, mapY, mapW, mapH};
    Card(mapCard);
    Txt("City dispatch map", mapCard.x + 18, mapCard.y + 13, 15, C_TEXT, true);
    Txt("Live routes, emergencies and closed roads", mapCard.x + 18, mapCard.y + 33, 11.5f, C_MUTED);
    Badge(mapCard.x + mapCard.width - 18 - BadgeW("LIVE"), mapCard.y + 14, "LIVE", C_ACCENT, C_ACCENT_L);
    Rectangle mapArea{mapCard.x + 14, mapCard.y + 58, mapCard.width - 28, mapCard.height - 58 - 40};
    int clicked = DrawCity(mapArea, -1, true, gPrev, Blend());
    if (clicked >= 0 && gModal == Modal::M_NONE) { gDetailId = patients[clicked].id; OpenModal(M_DETAIL); }
    // legend + latest alert
    float ly = mapCard.y + mapCard.height - 28, lx = mapCard.x + 18;
    struct { const char* t; Color c; } leg[] = {{"Critical", C_CRIT}, {"High", C_HIGH}, {"Moderate / low", C_ACCENT}, {"En route to patient", C_HIGH}, {"To hospital", C_ACCENT}};
    for (int i = 0; i < 3; ++i) { DrawCircleV({lx + 4, ly + 7}, 4, leg[i].c); Txt(leg[i].t, lx + 14, ly, 11, C_MUTED); lx += 22 + TW(leg[i].t, 11); }
    Seg(lx + 6, ly + 8, lx + 20, ly + 8, 2.6f, C_HIGH); Txt("Route", lx + 26, ly, 11, C_MUTED); lx += 26 + TW("Route", 11) + 14;
    Seg(lx, ly + 3, lx + 9, ly + 12, 2.2f, C_CRIT); Seg(lx + 9, ly + 3, lx, ly + 12, 2.2f, C_CRIT); Txt("Closed road", lx + 15, ly, 11, C_MUTED);
    auto alerts = AlertList();
    if (!alerts.empty()) {
        float maxW = mapCard.x + mapCard.width - 18 - (lx + 15 + TW("Closed road", 11) + 24);
        if (maxW > 120) { DrawCircleV({mapCard.x + mapCard.width - 18 - std::min(maxW, TW(alerts[0].first.c_str(), 11)) - 10, ly + 7}, 3.5f, alerts[0].second); TxtR(Fit(alerts[0].first.c_str(), 11, maxW).c_str(), mapCard.x + mapCard.width - 18, ly, 11, C_SLATE); }
    }

    // side column
    float sx0 = x + mapW + 12, sy = mapY;
    Rectangle r1{sx0, sy, sideW, 122};
    SideSection(r1, "Ambulances", F("%d available", IdleAmbulances()));
    for (int a = 0; a < NUM_AMB; ++a) {
        const Ambulance& m = fleet[a];
        float y = r1.y + 42 + a * 26;
        Color c = m.state == 0 ? C_OK : m.state == 1 ? C_HIGH : C_ACCENT;
        DrawCircleV({r1.x + 22, y + 8}, 4, c);
        Txt(F("AMB-%d", a + 1), r1.x + 34, y, 12, C_TEXT, true);
        const char* st = m.state == 0 ? "Available at base" : m.state == 1 ? F("To patient MR-%04d", patients[m.pat].id) : F("To H%d with MR-%04d", m.hosp + 1, patients[m.pat].id);
        TxtFit(st, r1.x + 90, y + 1, 11.5f, C_MUTED, sideW - 90 - 70);
        if (m.state) TxtR(Ticks(std::max(0, m.len - m.at)), r1.x + sideW - 16, y + 1, 11.5f, C_TEXT, true);
        else TxtR("Idle", r1.x + sideW - 16, y + 1, 11.5f, C_FAINT);
    }
    Rectangle r2{sx0, r1.y + r1.height + 12, sideW, 122};
    SideSection(r2, "Hospital beds", "ICU | general");
    for (int h = 0; h < NUM_HOSP; ++h) {
        float y = r2.y + 42 + h * 26;
        Txt(F("H%d", h + 1), r2.x + 16, y, 12, C_TEXT, true);
        for (int b = 0; b < 8; ++b) {
            bool freeBed = (hospBeds[h] >> b) & 1;
            Color on = b < 2 ? Color{139, 92, 246, 255} : Color{74, 163, 110, 255};
            RR({r2.x + 44 + b * 22.0f + (b >= 2 ? 6 : 0), y + 1, 18, 12}, 3, freeBed ? on : Color{229, 231, 235, 255});
        }
        TxtR(F("%d / 8 free", FreeBedsAll(h)), r2.x + sideW - 16, y + 1, 11.5f, C_MUTED);
    }
    Rectangle r3{sx0, r2.y + r2.height + 12, sideW, mapY + mapH - (r2.y + r2.height + 12)};
    SideSection(r3, "Triage queue", F("%d waiting", CountStatus(1, 1)));
    std::vector<int> q;
    for (int i = 0; i < patCount; ++i) if (patients[i].status == 1) q.push_back(i);
    std::stable_sort(q.begin(), q.end(), [](int a, int b) { return patients[a].prio < patients[b].prio; });
    int rows = std::max(1, (int)((r3.height - 50) / 27));
    if (q.empty()) Txt(gStarted ? "No patients waiting" : "Start the simulation to receive emergencies", r3.x + 16, r3.y + 48, 12, C_MUTED);
    for (int i = 0; i < (int)q.size() && i < rows; ++i) {
        const Patient& p = patients[q[i]];
        float y = r3.y + 44 + i * 27;
        if (i == rows - 1 && rows > 1 && (int)q.size() > rows) { Txt(F("+%d more waiting", (int)q.size() - i), r3.x + 16, y + 3, 11.5f, C_MUTED); break; }
        DrawCircleV({r3.x + 22, y + 9}, 4, SevColor(p.sev));
        Txt(F("MR-%04d", p.id), r3.x + 34, y + 2, 12, C_TEXT, true);
        TxtFit(PatName(p).c_str(), r3.x + 100, y + 2, 12, C_MUTED, 90);
        TxtR(Ticks(gTick - p.arrive), r3.x + sideW - 16, y + 2, 11.5f, p.prio < p.sev ? C_HIGH : C_MUTED, p.prio < p.sev);
    }

    // controls bar
    Card({x, barY, w, barH});
    SimState st = GetSim();
    float bx = x + 12, by = barY + 10, bh = 36, bgp = 8;
    const char* runLabel = st == SIM_READY ? "Start simulation" : st == SIM_RUNNING ? "Pause" : st == SIM_PAUSED ? "Resume" : "Start simulation";
    int runIcon = st == SIM_RUNNING ? I_PAUSE : I_PLAY;
    bool runOff = st == SIM_COMPLETE || st == SIM_ENDED;
    float bw = BtnWidth(runLabel, runIcon) + 14;
    if (Button({bx, by, bw, bh}, runLabel, B_PRIMARY, runIcon, runOff, "Space or P")) ActToggleRun();
    bx += bw + bgp;
    DrawRectangle((int)bx, (int)by + 4, 1, (int)bh - 8, C_BORDER); bx += 9 + bgp - 1;
    bw = BtnWidth("New emergency", I_ZAP);
    if (Button({bx, by, bw, bh}, "New emergency", B_OUTLINE, I_ZAP, patCount >= MAX_PATIENTS || GetSim() == SIM_ENDED, "Generate an emergency  (E)")) ActEmergency();
    bx += bw + bgp;
    bw = BtnWidth("Block road", I_BLOCK);
    if (Button({bx, by, bw, bh}, "Block road", B_OUTLINE, I_BLOCK, false, "Close a random road  (B)")) ActBlock();
    bx += bw + bgp;
    bw = BtnWidth("Unblock roads", I_CHECK);
    if (Button({bx, by, bw, bh}, "Unblock roads", B_OUTLINE, I_CHECK, blockCnt == 0, "Reopen all closed roads  (U)")) ActUnblock();
    bx += bw + bgp;
    bw = BtnWidth("Save log", I_SAVE);
    if (Button({bx, by, bw, bh}, "Save log", B_OUTLINE, I_SAVE, false, "Write medirush_log.txt")) ActSave();
    // right-aligned destructive actions
    float rx = x + w - 12;
    bw = BtnWidth("New shift", I_REFRESH);
    rx -= bw; if (Button({rx, by, bw, bh}, "New shift", B_SECONDARY, I_REFRESH, false, "Reset everything and start a new shift")) OpenModal(M_NEWSHIFT);
    bw = BtnWidth("End simulation", I_STOP); rx -= bw + bgp;
    if (Button({rx, by, bw, bh}, "End simulation", B_DANGER, I_STOP, st == SIM_ENDED || st == SIM_COMPLETE, "Stop the simulation for this shift")) OpenModal(M_ENDSIM);
}

// =============================================================================
// Shared patient widgets
// =============================================================================
static void Fact(float x, float y, float w, const char* label, const char* value, Color vc = C_TEXT) {
    Txt(label, x, y, 11, C_MUTED);
    TxtFit(value, x, y + 16, 14, vc, w, true);
}
static float SevBadge(float x, float y, int sev) { return Badge(x, y, F("%d  %s", sev, SevName(sev)), SevColor(sev), SevBg(sev)); }
static float StatusBadge(float x, float y, int st) { return Badge(x, y, StatusName(st), StatusColor(st), StatusBg(st)); }
static bool Deletable(const Patient& p) { return p.status == 1 || p.status == 5; }
static std::string AmbText(int slot) { int a = AmbFor(slot); return a >= 0 ? F("AMB-%d", a + 1) : "-"; }
static std::string HospText(const Patient& p) { return p.status >= 2 ? F("H%d  %s %d", p.hosp + 1, p.bed < 2 ? "ICU" : "Bed", p.bed < 2 ? p.bed + 1 : p.bed - 1) : "-"; }

static void DrawPatientDetail(Rectangle r, int slot) {
    const Patient& p = patients[slot];
    Txt(PatName(p).c_str(), r.x, r.y, 22, C_TEXT, true);
    float bx = r.x + TW(PatName(p).c_str(), 22, true) + 14;
    bx += Badge(bx, r.y + 3, F("MR-%04d", p.id), C_SLATE, C_SLATE_BG, false) + 8;
    bx += SevBadge(bx, r.y + 3, p.sev) + 8;
    StatusBadge(bx, r.y + 3, p.status);
    // progress stepper
    float sy = r.y + 56, sw = r.width;
    const char* steps[] = {"Waiting", "Assigned", "On board", "Treating", "Treated"};
    for (int i = 0; i < 5; ++i) {
        float cx = r.x + 14 + i * ((sw - 28) / 4.0f);
        bool done = p.status > i + 1 || (p.status == 5), cur = p.status == i + 1;
        if (i < 4) Seg(cx, sy + 12, cx + (sw - 28) / 4.0f, sy + 12, 2.0f, p.status > i + 1 ? C_ACCENT : C_BORDER);
        DrawCircleV({cx, sy + 12}, 12, done ? (p.status == 5 ? C_OK : C_ACCENT) : (cur ? C_ACCENT_L : C_SURFACE));
        Ring({cx, sy + 12}, 11.5f, 2, done ? (p.status == 5 ? C_OK : C_ACCENT) : (cur ? C_ACCENT : C_BORDER_D));
        if (done) Icon(I_CHECK, cx, sy + 12, 13, WHITE); else if (cur) DrawCircleV({cx, sy + 12}, 4, C_ACCENT);
        TxtC(steps[i], cx, sy + 30, 11, cur || done ? C_TEXT : C_FAINT, cur);
    }
    Rule(r.x, sy + 58, r.x + r.width);
    float cw = (r.width - 24) / 3.0f, y = sy + 74, rowH = 54;
    int a = AmbFor(slot);
    Fact(r.x, y, cw - 10, "Severity at triage", F("Level %d, %s", p.sev, SevName(p.sev)));
    Fact(r.x + cw + 12, y, cw - 10, "Current priority", F("Level %d%s", p.prio, p.prio < p.sev ? " (raised by waiting)" : ""));
    Fact(r.x + (cw + 12) * 2, y, cw - 10, "Location", CellText(p.loc));
    y += rowH;
    Fact(r.x, y, cw - 10, "Arrival", F("Tick %d", p.arrive));
    Fact(r.x + cw + 12, y, cw - 10, "Response time", p.status >= 3 ? Ticks(p.resp) : "Pending");
    Fact(r.x + (cw + 12) * 2, y, cw - 10, p.status >= 3 ? "Waited for ambulance" : "Waiting so far", Ticks(WaitTicks(p)));
    y += rowH;
    Fact(r.x, y, cw - 10, "Assigned ambulance", a >= 0 ? F("AMB-%d", a + 1) : (p.status >= 4 ? "Delivered" : "Not assigned"));
    Fact(r.x + cw + 12, y, cw - 10, "Assigned hospital", p.status >= 2 ? F("Hospital %d", p.hosp + 1) : "Not assigned");
    Fact(r.x + (cw + 12) * 2, y, cw - 10, "Bed", p.status >= 2 ? (p.bed < 2 ? F("ICU bed %d", p.bed + 1) : F("General bed %d", p.bed - 1)) : "Not reserved");
    y += rowH;
    const char* tr = p.status == 4 ? F("Ends tick %d (%d left)", p.treatEnd, std::max(0, p.treatEnd - gTick)) : p.status == 5 ? F("Completed at tick %d", p.treatEnd) : "Not started";
    Fact(r.x, y, cw * 2, "Treatment", tr, p.status == 5 ? C_OK : C_TEXT);
}

// =============================================================================
// Patients page
// =============================================================================
static Field gSearchP, gAddName, gSearchPage;
static int gSevFilter = 0, gStatFilter = 0, gSortMode = 0, gScrollP = 0;
static int gAddSev = 3, gAddCell = -1;
static bool gAddTried = false;

static std::vector<int> BuildRows(const Field& idSearch) {
    std::vector<int> rows;
    if (idSearch.len > 0) { int s = FindPatientByID(atoi(idSearch.buf)); if (s >= 0 && s < patCount) rows.push_back(s); return rows; }
    std::vector<int> order;
    if (patCount > 0 && gSortMode == 0) {
        for (int i = 0; i < patCount; ++i) sortIdx[i] = i;
        SortPatientIndexes();                       // MASM bubble sort on severity
        for (int i = 0; i < patCount; ++i) order.push_back(sortIdx[i]);
    } else for (int i = 0; i < patCount; ++i) order.push_back(i);
    for (int s : order) {
        const Patient& p = patients[s];
        if (gSevFilter && p.sev != gSevFilter) continue;
        if (gStatFilter == 1 && !(p.status >= 1 && p.status <= 4)) continue;
        if (gStatFilter == 2 && p.status != 1) continue;
        if (gStatFilter == 3 && p.status != 5) continue;
        rows.push_back(s);
    }
    return rows;
}
static void DrawPatients() {
    Heading(PG_PATIENTS);
    float x = gContentX, w = gContentW, y = CONTENT_Y;
    Rectangle card{x, y, w, gSH - 20 - y};
    Card(card);
    // toolbar row 1
    FieldBox({x + 18, y + 16, 250, 38}, gSearchP, "Search by patient ID", FM_DIGITS, 6);
    Icon(I_SEARCH, x + 18 + 250 - 22, y + 35, 16, C_FAINT);
    if (gSearchP.len) { if (Button({x + 276, y + 16, 38, 38}, "", B_GHOST, I_X, false, "Clear search")) { gSearchP.Clear(); } }
    bool full = patCount >= MAX_PATIENTS;
    float aw = BtnWidth("Register patient", I_PLUS) + 6;
    if (Button({x + w - 18 - aw, y + 16, aw, 38}, "Register patient", B_PRIMARY, I_PLUS, full || GetSim() == SIM_ENDED, full ? "Shift quota of 40 emergencies reached" : "Add a manual emergency")) {
        gAddName.Clear(); gAddSev = 3; gAddCell = -1; gAddTried = false; OpenModal(M_ADD); gFocus = &gAddName;
    }
    // toolbar row 2: chips
    float cy = y + 64, cx = x + 18;
    const char* sevL[] = {"All severities", "Critical", "High", "Moderate", "Low", "Minor"};
    for (int i = 0; i < 6; ++i) { float cw = TW(sevL[i], 12, true) + 26; if (Chip({cx, cy, cw, 28}, sevL[i], gSevFilter == i)) gSevFilter = i; cx += cw + 6; }
    cx += 14; DrawRectangle((int)cx - 8, (int)cy + 4, 1, 20, C_BORDER);
    const char* stL[] = {"All status", "Active", "Waiting", "Treated"};
    for (int i = 0; i < 4; ++i) { float cw = TW(stL[i], 12, true) + 26; if (Chip({cx, cy, cw, 28}, stL[i], gStatFilter == i)) gStatFilter = i; cx += cw + 6; }
    // sort control right aligned
    float sx = x + w - 18;
    const char* sortL[] = {"Severity first", "Arrival order"};
    for (int i = 1; i >= 0; --i) { float cw = TW(sortL[i], 12, true) + 26; sx -= cw; if (Chip({sx, cy, cw, 28}, sortL[i], gSortMode == i)) gSortMode = i; sx -= 6; }
    Txt("Sort", sx - 26, cy + 7, 12, C_MUTED, true);

    std::vector<int> rows = BuildRows(gSearchP);
    float tableY = y + 106, tw = w - 36;
    std::vector<Col> cols = {{"PATIENT ID", 100, 0, false}, {"NAME", 118, 0, false}, {"SEVERITY", 128, 0, false}, {"STATUS", 112, 0, false},
                             {"LOCATION", 104, 3, false}, {"ARRIVAL", 80, 4, false}, {"WAIT", 80, 2, false}, {"AMBULANCE", 100, 2, false},
                             {"HOSPITAL", 116, 1, false}, {"ACTIONS", 168, 0, true}};
    std::vector<float> ox, ow; std::vector<bool> vis;
    LayoutCols(cols, tw, ox, ow, vis);
    TableHeader(cols, ox, ow, vis, x + 18, tableY, tw);
    float rowH = 46, listY = tableY + 40, listH = card.y + card.height - listY - 34;
    int visible = std::max(1, (int)(listH / rowH));
    Wheel({x, listY, w, listH}, gScrollP, (int)rows.size(), visible);
    bool loading = GetTime() - gPageSince < 0.22;
    if (loading) for (int i = 0; i < std::min(visible, 6); ++i) { Skeleton({x + 30, listY + i * rowH + 14, tw * 0.9f, 16}); }
    else for (int i = gScrollP; i < (int)rows.size() && i < gScrollP + visible; ++i) {
        int slot = rows[i];
        const Patient& p = patients[slot];
        float ry = listY + (i - gScrollP) * rowH;
        Rectangle rr{x + 18, ry, tw, rowH};
        bool hov = Hover(rr);
        if (hov) RR(rr, 6, C_ROW);
        float ty = ry + (rowH - 14) / 2 - 1, bx = x + 18;
        auto C = [&](int c) { return bx + ox[c]; };
        Txt(F("MR-%04d", p.id), C(0) + 12, ty, 13, C_TEXT, true);
        TxtFit(PatName(p).c_str(), C(1) + 12, ty, 13, C_TEXT, ow[1] - 16);
        SevBadge(C(2) + 12, ry + 12, p.sev);
        StatusBadge(C(3) + 12, ry + 12, p.status);
        if (vis[4]) Txt(F("R%d, C%d", p.loc / 64, p.loc % 64), C(4) + 12, ty, 12.5f, C_MUTED);
        if (vis[5]) Txt(F("Tick %d", p.arrive), C(5) + 12, ty, 12.5f, C_MUTED);
        if (vis[6]) Txt(Ticks(WaitTicks(p)), C(6) + 12, ty, 12.5f, C_MUTED);
        if (vis[7]) Txt(AmbText(slot).c_str(), C(7) + 12, ty, 12.5f, C_MUTED);
        if (vis[8]) Txt(HospText(p).c_str(), C(8) + 12, ty, 12.5f, C_MUTED);
        float abx = C(9) + ow[9] - 10;
        Rectangle del{abx - 40, ry + 7, 40, 32}, view{abx - 40 - 8 - 78, ry + 7, 78, 32};
        bool dOff = !Deletable(p);
        bool dClick = Button(del, "", B_OUTLINE, I_TRASH, dOff, dOff ? "Active cases cannot be deleted" : "Delete record");
        bool vClick = Button(view, "Details", B_OUTLINE, I_EYE);
        if (vClick || (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !CheckCollisionPointRec(Mouse(), {view.x - 4, ry, 200, rowH}))) { gDetailId = p.id; OpenModal(M_DETAIL); }
        if (dClick) { gDeleteId = p.id; OpenModal(M_DELETE); }
        if (i < gScrollP + visible - 1) Rule(x + 30, ry + rowH - 1, x + 18 + tw - 12);
    }
    if (!loading && rows.empty()) {
        float ey = listY + 40;
        TxtC(gSearchP.len ? "No patient matches that ID" : (patCount ? "No patients match the selected filters" : "No patient records yet"), x + w / 2, ey, 16, C_TEXT, true);
        TxtC(gSearchP.len ? "Check the number and try again. IDs are shown in the first column." : (patCount ? "Choose All severities and All status to see every record." : "Start the simulation, generate an emergency or register a patient."), x + w / 2, ey + 26, 12.5f, C_MUTED);
    }
    ScrollTrack({x + w - 12, listY, 4, listH}, (int)rows.size(), visible, gScrollP);
    Rule(x + 18, card.y + card.height - 34, x + w - 18);
    Txt(F("%d of %d records%s", (int)rows.size(), patCount, gSortMode == 0 && !gSearchP.len ? "  |  sorted by severity (most critical first)" : ""), x + 20, card.y + card.height - 24, 11.5f, C_MUTED);
    if ((int)rows.size() > visible) TxtR(F("Showing %d-%d", gScrollP + 1, std::min((int)rows.size(), gScrollP + visible)), x + w - 20, card.y + card.height - 24, 11.5f, C_MUTED);
}

// =============================================================================
// Patient search page
// =============================================================================
static void DrawSearch() {
    Heading(PG_SEARCH);
    float x = gContentX, w = gContentW, y = CONTENT_Y;
    Card({x, y, w, 90});
    Txt("Patient ID", x + 20, y + 14, 12, C_MUTED, true);
    FieldBox({x + 20, y + 36, 300, 40}, gSearchPage, "Enter a patient ID, for example 12", FM_DIGITS, 6);
    Icon(I_SEARCH, x + 20 + 300 - 22, y + 56, 16, C_FAINT);
    if (gSearchPage.len && Button({x + 330, y + 36, 40, 40}, "", B_GHOST, I_X, false, "Clear")) gSearchPage.Clear();
    int lo = 0, hi = 0;
    if (patCount) { lo = patients[0].id; hi = patients[patCount - 1].id; }
    TxtR(patCount ? F("%d records in this shift  |  IDs %d to %d", patCount, lo, hi) : "No records in this shift yet", x + w - 20, y + 48, 12.5f, C_MUTED);
    float ry = y + 102, rh = gSH - 20 - ry;
    Card({x, ry, w, rh});
    if (!gSearchPage.len) {
        Icon(I_SEARCH, x + w / 2, ry + rh / 2 - 36, 40, C_BORDER_D);
        TxtC("Search results appear here", x + w / 2, ry + rh / 2, 16, C_TEXT, true);
        TxtC("Results come from the live patient records held by the simulation engine.", x + w / 2, ry + rh / 2 + 26, 12.5f, C_MUTED);
        return;
    }
    int slot = FindPatientByID(atoi(gSearchPage.buf));
    if (slot < 0 || slot >= patCount) {
        Icon(I_ALERT, x + w / 2, ry + rh / 2 - 36, 36, C_HIGH);
        TxtC(F("No patient with ID %d", atoi(gSearchPage.buf)), x + w / 2, ry + rh / 2, 16, C_TEXT, true);
        TxtC(patCount ? F("Available IDs run from %d to %d.", lo, hi) : "There are no patient records yet.", x + w / 2, ry + rh / 2 + 26, 12.5f, C_MUTED);
        return;
    }
    DrawPatientDetail({x + 28, ry + 26, w - 56, rh - 52}, slot);
    const Patient& p = patients[slot];
    float by = ry + rh - 58;
    if (Button({x + w - 28 - 150, by, 150, 38}, "Delete record", B_OUTLINE, I_TRASH, !Deletable(p), Deletable(p) ? nullptr : "Active cases cannot be deleted")) { gDeleteId = p.id; OpenModal(M_DELETE); }
}

// =============================================================================
// Modals
// =============================================================================
static bool ModalFrame(Rectangle& m, float mw, float mh, const char* title, const char* sub) {
    gModalT = std::min(1.0f, gModalT + GetFrameTime() * 6.0f);
    DrawRectangle(0, 0, gSW, gSH, Fade({17, 24, 39, 255}, 0.50f * gModalT));
    m = {(gSW - mw) / 2, (gSH - mh) / 2 + (1 - gModalT) * 14, mw, mh};
    RR({m.x, m.y + 6, m.width, m.height}, 12, Fade(BLACK, 0.10f));
    RR(m, 12, C_SURFACE); RRL(m, 12, 1, C_BORDER);
    Txt(title, m.x + 24, m.y + 22, 19, C_TEXT, true);
    if (sub) Txt(sub, m.x + 24, m.y + 48, 12.5f, C_MUTED);
    bool close = Button({m.x + m.width - 52, m.y + 14, 36, 36}, "", B_GHOST, I_X, false, nullptr);
    return close || (IsKeyPressed(KEY_ESCAPE) && !gFocus);
}
static void DrawModals() {
    if (gModal == Modal::M_NONE) return;
    gBlocked = false;
    Rectangle m;
    bool enter = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
    switch (gModal) {
    case M_ADD: {
        if (ModalFrame(m, 680, 612, "Register a patient", "Add a manual emergency to the active shift.")) { CloseModal(); break; }
        Txt("PATIENT NAME", m.x + 24, m.y + 88, 10.5f, C_MUTED, true);
        bool nameBad = gAddTried && gAddName.len == 0;
        if (FieldBox({m.x + 24, m.y + 108, 280, 40}, gAddName, "Up to 7 letters", FM_NAME, 7, false, nameBad)) gAddTried = true;
        if (nameBad) Txt("Enter a patient name", m.x + 24, m.y + 152, 11.5f, C_CRIT);
        Txt("SEVERITY LEVEL", m.x + 340, m.y + 88, 10.5f, C_MUTED, true);
        for (int s = 1; s <= 5; ++s) {
            Rectangle c{m.x + 340 + (s - 1) * 60.0f, m.y + 108, 54, 40};
            bool act = gAddSev == s, hv = Hover(c);
            RR(c, 8, act ? SevBg(s) : C_SURFACE); RRL(c, 8, act ? 2.0f : 1.0f, act ? SevColor(s) : (hv ? C_FAINT : C_BORDER_D));
            TxtC(F("%d", s), c.x + 27, c.y + 11, 16, act ? SevColor(s) : C_SLATE, true);
            if (hv) { gHand = true; gTip = {SevName(s)}; gTipAt = {c.x, c.y + 48}; if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) gAddSev = s; }
        }
        Txt(F("%s: %s", SevName(gAddSev), gAddSev == 1 ? "life-threatening" : gAddSev == 2 ? "urgent care needed" : gAddSev == 3 ? "needs prompt care" : gAddSev == 4 ? "stable" : "minor"), m.x + 340, m.y + 152, 11.5f, C_MUTED);
        Txt("LOCATION", m.x + 24, m.y + 184, 10.5f, C_MUTED, true);
        Txt("Select an open road cell on the map", m.x + 98, m.y + 184, 11.5f, C_MUTED);
        Rectangle mapR{m.x + 24, m.y + 206, 632, 316};
        MapGeo g = MakeGeo(mapR);
        DrawMapBase(g);
        for (int h = 0; h < NUM_HOSP; ++h) DrawHospitalMarker(CellC(g, hospIdx[h]), h + 1, g.cs);
        for (int i = 0; i < patCount; ++i) if (patients[i].status != 5) { DrawCircleV(CellC(g, patients[i].loc), 4.2f, SevColor(patients[i].sev)); }
        int hoverCell = CellAt(g, Mouse());
        bool okCell = hoverCell >= 0 && mapData[hoverCell] == '.' && !IsPatientAt(hoverCell);
        if (hoverCell >= 0 && Hover(mapR)) {
            Vector2 c = CellC(g, hoverCell);
            if (okCell) { Ring(c, g.cs * 0.5f, 2, Fade(C_ACCENT, 0.7f)); gHand = true; }
            gTip = {CellText(hoverCell), okCell ? "Open road: click to select" : (mapData[hoverCell] == 'X' ? "Road closed" : (mapData[hoverCell] == '#' ? "Not a road" : "Occupied"))};
            gTipAt = {Mouse().x + 14.0f, Mouse().y + 14.0f};
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && okCell) gAddCell = hoverCell;
        }
        if (gAddCell >= 0) { Vector2 c = CellC(g, gAddCell); DrawCircleV(c, 7.5f, WHITE); DrawCircleV(c, 5.5f, SevColor(gAddSev)); Ring(c, 10, 2, C_ACCENT); }
        bool cellBad = gAddTried && gAddCell < 0;
        Txt(gAddCell >= 0 ? F("Selected: %s", CellText(gAddCell)) : (cellBad ? "Select an open road cell on the map" : "No location selected"), m.x + 24, m.y + m.height - 62, 12.5f, gAddCell >= 0 ? C_OK : (cellBad ? C_CRIT : C_MUTED), gAddCell >= 0 || cellBad);
        if (Button({m.x + m.width - 24 - 150 - 8 - 100, m.y + m.height - 68, 100, 40}, "Cancel", B_OUTLINE)) CloseModal();
        if (Button({m.x + m.width - 24 - 150, m.y + m.height - 68, 150, 40}, "Register", B_PRIMARY, I_PLUS) || (enter && !gFocus)) {
            gAddTried = true;
            if (gAddName.len > 0 && gAddCell >= 0) {
                int slot = CreatePatient(gAddCell, gAddSev);
                if (slot >= 0) {
                    std::memset(patients[slot].name, 0, sizeof(patients[slot].name));
                    std::memcpy(patients[slot].name, gAddName.buf, std::min(gAddName.len, 7));
                    Notify(T_OK, F("Patient MR-%04d registered (%s)", patients[slot].id, SevName(gAddSev)));
                    CloseModal();
                } else Notify(T_ERR, "The shift quota of 40 emergencies has been reached");
            }
        }
    } break;
    case M_DELETE: {
        if (ModalFrame(m, 440, 220, "Delete patient record?", nullptr)) { CloseModal(); break; }
        Txt(F("Patient MR-%04d will be removed from this shift.", gDeleteId), m.x + 24, m.y + 56, 13, C_TEXT);
        Txt("Statistics and the saved log are updated. This cannot be undone.", m.x + 24, m.y + 78, 12, C_MUTED);
        if (Button({m.x + 24, m.y + m.height - 62, 150, 40}, "Keep record", B_OUTLINE)) CloseModal();
        if (Button({m.x + m.width - 24 - 180, m.y + m.height - 62, 180, 40}, "Delete record", B_DANGER, I_TRASH) || enter) {
            int rc = DeletePatientByID(gDeleteId);
            if (rc == 1) { Notify(T_OK, F("Patient MR-%04d deleted", gDeleteId)); gLogDirty = true; }
            else if (rc == 2) Notify(T_WARN, "Active cases cannot be deleted");
            else Notify(T_ERR, "Patient not found");
            CloseModal();
        }
    } break;
    case M_DETAIL: {
        int slot = SlotById(gDetailId);
        if (slot < 0 || slot >= patCount) { CloseModal(); break; }
        if (ModalFrame(m, 700, 470, "Patient details", "Live view of this case. Values update with the simulation.")) { CloseModal(); break; }
        DrawPatientDetail({m.x + 28, m.y + 84, m.width - 56, 300}, slot);
        if (Button({m.x + m.width - 24 - 110, m.y + m.height - 60, 110, 38}, "Close", B_PRIMARY)) CloseModal();
        bool d = Deletable(patients[slot]);
        if (Button({m.x + 24, m.y + m.height - 60, 140, 38}, "Delete record", B_OUTLINE, I_TRASH, !d, d ? nullptr : "Active cases cannot be deleted")) { gDeleteId = gDetailId; OpenModal(M_DELETE); }
    } break;
    case M_COMPARE: {
        if (ModalFrame(m, 500, 270, "Run algorithm comparison?", nullptr)) { CloseModal(); break; }
        Txt("Two complete test shifts run on the same random emergencies:", m.x + 24, m.y + 56, 13, C_TEXT);
        Txt("first-come-first-served, then urgency-first.", m.x + 24, m.y + 76, 13, C_TEXT);
        RR({m.x + 24, m.y + 108, m.width - 48, 62}, 8, C_AMBER_BG);
        Icon(I_ALERT, m.x + 46, m.y + 139, 18, C_AMBER);
        Txt("The engine is shared, so your current shift is replaced by a", m.x + 68, m.y + 118, 12, C_AMBER, true);
        Txt(F("fresh one afterwards (%d patients now). Save the log first.", patCount), m.x + 68, m.y + 138, 12, C_AMBER);
        if (Button({m.x + 24, m.y + m.height - 62, 120, 40}, "Cancel", B_OUTLINE)) CloseModal();
        if (Button({m.x + m.width - 24 - 220, m.y + m.height - 62, 220, 40}, "Run both simulations", B_PRIMARY, I_PLAY) || enter) {
            CompareAlgorithmsData();
            gHasComparison = true;
            ActNewShift();
            Notify(T_OK, "Comparison complete. A fresh shift is ready");
            CloseModal();
        }
    } break;
    case M_ENDSIM: {
        if (ModalFrame(m, 480, 236, "End the simulation?", nullptr)) { CloseModal(); break; }
        Txt("The shift stops here. Records stay visible on every screen", m.x + 24, m.y + 56, 13, C_TEXT);
        Txt(F("until you start a new shift. %d patient%s treated so far.", doneCount, doneCount == 1 ? "" : "s"), m.x + 24, m.y + 76, 13, C_TEXT);
        if (Button({m.x + 24, m.y + m.height - 62, 100, 40}, "Cancel", B_OUTLINE)) CloseModal();
        float w2 = BtnWidth("End without saving", I_NONE) + 6, w3 = BtnWidth("Save log and end", I_SAVE) + 6;
        if (Button({m.x + m.width - 24 - w3 - 8 - w2, m.y + m.height - 62, w2, 40}, "End without saving", B_OUTLINE)) { gEnded = true; Notify(T_INFO, "Simulation ended"); CloseModal(); }
        if (Button({m.x + m.width - 24 - w3, m.y + m.height - 62, w3, 40}, "Save log and end", B_DANGER, I_SAVE)) { ActSave(); gEnded = true; CloseModal(); }
    } break;
    case M_NEWSHIFT: {
        if (ModalFrame(m, 460, 220, "Start a new shift?", nullptr)) { CloseModal(); break; }
        Txt("All patients, ambulances and hospital beds are reset.", m.x + 24, m.y + 56, 13, C_TEXT);
        Txt("Save the log first if you need to keep this shift's records.", m.x + 24, m.y + 76, 12, C_MUTED);
        if (Button({m.x + 24, m.y + m.height - 62, 100, 40}, "Cancel", B_OUTLINE)) CloseModal();
        if (Button({m.x + m.width - 24 - 160, m.y + m.height - 62, 160, 40}, "New shift", B_PRIMARY, I_REFRESH) || enter) { ActNewShift(); Notify(T_OK, "New shift ready. Press Start simulation"); CloseModal(); }
    } break;
    case M_EXIT: {
        if (ModalFrame(m, 440, 210, "Exit MediRush?", nullptr)) { CloseModal(); break; }
        Txt("The current shift is not saved automatically.", m.x + 24, m.y + 56, 13, C_TEXT);
        Txt("Use Save log before exiting to keep patient records.", m.x + 24, m.y + 76, 12, C_MUTED);
        if (Button({m.x + 24, m.y + m.height - 62, 100, 40}, "Cancel", B_OUTLINE)) CloseModal();
        if (Button({m.x + m.width - 24 - 140, m.y + m.height - 62, 140, 40}, "Exit", B_DANGER, I_POWER) || enter) gQuit = true;
    } break;
    default: break;
    }
}

// =============================================================================
// Ambulance management
// =============================================================================
static void DrawAmbulances() {
    Heading(PG_AMBULANCES);
    float x = gContentX, w = gContentW, y = CONTENT_Y, availH = gSH - 20 - y;
    float leftW = (w - 12) * 0.52f, cardH = (availH - 24) / 3.0f;
    for (int a = 0; a < NUM_AMB; ++a) {
        const Ambulance& m = fleet[a];
        Rectangle r{x, y + a * (cardH + 12), leftW, cardH};
        bool sel = gSelAmb == a, hov = Hover(r);
        Card(r);
        if (sel) RRL(r, 10, 2.0f, C_ACCENT);
        if (hov) { gHand = true; if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) gSelAmb = a; }
        RR({r.x + 16, r.y + 14, 34, 34}, 8, Fade(m.state == 0 ? C_OK : m.state == 1 ? C_HIGH : C_ACCENT, 0.11f));
        Icon(I_AMBULANCE, r.x + 33, r.y + 31, 20, m.state == 0 ? C_OK : m.state == 1 ? C_HIGH : C_ACCENT);
        Txt(F("AMB-%d", a + 1), r.x + 60, r.y + 14, 16, C_TEXT, true);
        Txt(F("Home base: Hospital %d", a + 1), r.x + 60, r.y + 34, 11.5f, C_MUTED);
        const char* sn = m.state == 0 ? "Available" : m.state == 1 ? "Heading to patient" : "Transporting to hospital";
        Color sc = m.state == 0 ? C_OK : m.state == 1 ? C_HIGH : C_ACCENT;
        float bw = BadgeW(sn);
        Badge(r.x + r.width - 16 - bw, r.y + 20, sn, sc, Fade(sc, 0.11f));
        float cw = (r.width - 48) / 3.0f, fy = r.y + 64;
        Fact(r.x + 16, fy, cw - 8, "Current position", F("Row %d, Col %d", m.pos / 64, m.pos % 64));
        std::string pt = "-";
        if (m.state) { const Patient& p = patients[m.pat]; pt = F("MR-%04d, %s", p.id, SevName(p.sev)); }
        Fact(r.x + 16 + cw, fy, cw - 8, "Assigned patient", pt.c_str());
        const char* dest = "-";
        if (m.state == 1) dest = F("Patient at R%d, C%d", patients[m.pat].loc / 64, patients[m.pat].loc % 64);
        else if (m.state == 2) dest = F("Hospital %d", m.hosp + 1);
        Fact(r.x + 16 + cw * 2, fy, cw - 8, "Destination", dest);
        float fy2 = fy + 52;
        Fact(r.x + 16, fy2, cw - 8, "Estimated arrival", m.state && m.ready ? Ticks(std::max(0, m.len - m.at)) : (m.state ? "Re-planning" : "-"));
        Fact(r.x + 16 + cw, fy2, cw - 8, "Trips completed", F("%d", m.trips));
        Fact(r.x + 16 + cw * 2, fy2, cw - 8, "Utilisation", F("%d%%", gTick ? m.busy * 100 / gTick : 0));
        float by = r.y + r.height - 38;
        if (m.state) {
            if (m.ready) {
                Txt("Route progress", r.x + 16, by - 4, 11, C_MUTED);
                TxtR(F("%d of %d cells", std::min(m.at, m.len), m.len), r.x + r.width - 16, by - 4, 11.5f, C_TEXT, true);
                Bar({r.x + 16, by + 14, r.width - 32, 8}, m.len ? (float)m.at / m.len : 1, sc);
            } else Txt("Route blocked: waiting for a new path", r.x + 16, by + 2, 12.5f, C_AMBER, true);
        } else Txt("Parked and ready for dispatch", r.x + 16, by + 2, 12.5f, C_MUTED);
    }
    float mx = x + leftW + 12, mwid = w - leftW - 12;
    float cs = (mwid - 24) / 40.0f, mh = std::min(availH - 150, cs * 20 + 62 + 14);
    Rectangle mc{mx, y, mwid, mh};
    Card(mc);
    Txt(F("Route map: AMB-%d", gSelAmb + 1), mc.x + 18, mc.y + 14, 15, C_TEXT, true);
    Txt("Select a unit on the left to highlight its route", mc.x + 18, mc.y + 34, 11.5f, C_MUTED);
    int c = DrawCity({mc.x + 12, mc.y + 62, mc.width - 24, mc.height - 62 - 14}, gSelAmb, true, gPrev, Blend());
    if (c >= 0 && gModal == Modal::M_NONE) { gDetailId = patients[c].id; OpenModal(M_DETAIL); }
    Rectangle sc2{mx, y + mh + 12, mwid, availH - mh - 12};
    Card(sc2);
    Txt("Fleet summary", sc2.x + 18, sc2.y + 14, 15, C_TEXT, true);
    int toScene = 0, toHosp = 0, trips = 0, busy = 0;
    for (int a = 0; a < NUM_AMB; ++a) { toScene += fleet[a].state == 1; toHosp += fleet[a].state == 2; trips += fleet[a].trips; busy += fleet[a].busy; }
    float qw = (sc2.width - 36) / 4.0f, qy = sc2.y + 52;
    Fact(sc2.x + 18, qy, qw - 6, "Available", F("%d of %d", IdleAmbulances(), NUM_AMB));
    Fact(sc2.x + 18 + qw, qy, qw - 6, "To patient", F("%d", toScene));
    Fact(sc2.x + 18 + qw * 2, qy, qw - 6, "To hospital", F("%d", toHosp));
    Fact(sc2.x + 18 + qw * 3, qy, qw - 6, "Trips this shift", F("%d", trips));
    if (sc2.height > 120) Txt(F("Closed roads: %d. Active routes re-plan automatically when a road changes.", blockCnt), sc2.x + 18, sc2.y + sc2.height - 30, 11.5f, C_MUTED);
}

// =============================================================================
// Hospital management
// =============================================================================
static void DrawHospitals() {
    Heading(PG_HOSPITALS);
    float x = gContentX, w = gContentW, y = CONTENT_Y, gap = 12, cw = (w - gap * 2) / 3.0f, ch = 266;
    for (int h = 0; h < NUM_HOSP; ++h) {
        Rectangle r{x + h * (cw + gap), y, cw, ch};
        Card(r);
        int freeN = FreeBedsAll(h), used = 8 - freeN;
        Txt(F("Hospital %d", h + 1), r.x + 18, r.y + 16, 16, C_TEXT, true);
        Txt(F("Row %d, Col %d", hospIdx[h] / 64, hospIdx[h] % 64), r.x + 18, r.y + 38, 11.5f, C_MUTED);
        Color oc = used >= 7 ? C_CRIT : used >= 5 ? C_HIGH : C_OK;
        float bw = BadgeW(F("%d%% occupied", used * 100 / 8));
        Badge(r.x + r.width - 18 - bw, r.y + 18, F("%d%% occupied", used * 100 / 8), oc, Fade(oc, 0.11f));
        float tileW = (cw - 36 - 3 * 8) / 4.0f, tileH = 56, gy = r.y + 66;
        for (int b = 0; b < 8; ++b) {
            Rectangle t{r.x + 18 + (b % 4) * (tileW + 8), gy + (b / 4) * (tileH + 8), tileW, tileH};
            bool freeBed = (hospBeds[h] >> b) & 1;
            int occ = -1;
            for (int i = 0; i < patCount; ++i) if (patients[i].status >= 2 && patients[i].status <= 4 && patients[i].hosp == h && patients[i].bed == b) occ = i;
            bool icu = b < 2;
            Color base = freeBed ? (icu ? C_VIOLET : C_OK) : (occ >= 0 ? SevColor(patients[occ].sev) : C_SLATE);
            RR(t, 8, freeBed ? Fade(base, 0.07f) : Fade(base, 0.12f));
            RRL(t, 8, 1.0f, Fade(base, freeBed ? 0.35f : 0.6f));
            Txt(icu ? F("ICU %d", b + 1) : F("Bed %d", b - 1), t.x + 8, t.y + 8, 10.5f, C_MUTED, true);
            if (freeBed) Txt("Free", t.x + 8, t.y + 28, 12.5f, base, true);
            else if (occ >= 0) {
                Txt(F("MR-%04d", patients[occ].id), t.x + 8, t.y + 26, 11.5f, C_TEXT, true);
                if (Hover(t)) { gTip = {F("MR-%04d  %s", patients[occ].id, PatName(patients[occ]).c_str()), F("%s - %s", SevName(patients[occ].sev), StatusName(patients[occ].status))}; gTipAt = {t.x, t.y + tileH + 6}; }
            }
        }
        float sy = gy + 2 * tileH + 8 + 18, sw = (cw - 36) / 4.0f;
        int admitted = 0, incoming = 0, treated = 0;
        for (int i = 0; i < patCount; ++i) if (patients[i].hosp == h) {
            if (patients[i].status == 4) ++admitted;
            else if (patients[i].status == 2 || patients[i].status == 3) ++incoming;
            else if (patients[i].status == 5) ++treated;
        }
        Rule(r.x + 18, sy - 8, r.x + r.width - 18);
        Fact(r.x + 18, sy, sw, "Beds free", F("%d of 8", freeN));
        Fact(r.x + 18 + sw, sy, sw, "ICU free", F("%d of 2", FreeBedsIcu(h)));
        Fact(r.x + 18 + sw * 2, sy, sw, "Admitted", F("%d", admitted));
        Fact(r.x + 18 + sw * 3, sy, sw, "Incoming", F("%d", incoming));
        (void)treated;
    }
    // allocation table
    float ty = y + ch + 12;
    Rectangle card{x, ty, w, gSH - 20 - ty};
    Card(card);
    Txt("Patient allocation", card.x + 18, card.y + 14, 15, C_TEXT, true);
    TxtR("Nearest reachable hospital with a suitable free bed. Levels 1-2 may use ICU; levels 3-5 use general beds.", card.x + card.width - 18, card.y + 17, 11.5f, C_MUTED);
    std::vector<int> rows;
    for (int i = patCount - 1; i >= 0; --i) if (patients[i].status >= 2 && patients[i].status <= 4) rows.push_back(i);
    for (int i = patCount - 1; i >= 0; --i) if (patients[i].status == 5) rows.push_back(i);
    std::vector<Col> cols = {{"PATIENT", 110, 0, false}, {"NAME", 110, 1, false}, {"SEVERITY", 130, 0, false}, {"HOSPITAL", 100, 0, false}, {"BED", 120, 0, false}, {"STATUS", 110, 0, false}, {"TREATMENT", 160, 0, false}};
    std::vector<float> ox, ow; std::vector<bool> vis;
    float tw = w - 36;
    LayoutCols(cols, tw, ox, ow, vis);
    TableHeader(cols, ox, ow, vis, x + 18, card.y + 44, tw);
    float rowH = 36, listY = card.y + 84, listH = card.y + card.height - listY - 8;
    int visible = std::max(1, (int)(listH / rowH));
    static int scroll = 0;
    Wheel({x, listY, w, listH}, scroll, (int)rows.size(), visible);
    for (int i = scroll; i < (int)rows.size() && i < scroll + visible; ++i) {
        const Patient& p = patients[rows[i]];
        float ry = listY + (i - scroll) * rowH, ty2 = ry + (rowH - 13) / 2 - 1, bx = x + 18;
        Rectangle rr{bx, ry, tw, rowH};
        if (Hover(rr)) { RR(rr, 6, C_ROW); gHand = true; if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { gDetailId = p.id; OpenModal(M_DETAIL); } }
        Txt(F("MR-%04d", p.id), bx + ox[0] + 12, ty2, 12.5f, C_TEXT, true);
        if (vis[1]) TxtFit(PatName(p).c_str(), bx + ox[1] + 12, ty2, 12.5f, C_TEXT, ow[1] - 16);
        SevBadge(bx + ox[2] + 12, ry + 7, p.sev);
        Txt(F("Hospital %d", p.hosp + 1), bx + ox[3] + 12, ty2, 12.5f, C_TEXT);
        Txt(p.bed < 2 ? F("ICU bed %d", p.bed + 1) : F("General bed %d", p.bed - 1), bx + ox[4] + 12, ty2, 12.5f, C_MUTED);
        StatusBadge(bx + ox[5] + 12, ry + 7, p.status);
        Txt(p.status == 4 ? F("%d ticks left", std::max(0, p.treatEnd - gTick)) : p.status == 5 ? "Completed" : "Not started", bx + ox[6] + 12, ty2, 12.5f, C_MUTED);
    }
    if (rows.empty()) TxtC("No patients are allocated to a hospital yet.", x + w / 2, listY + 20, 13, C_MUTED);
    ScrollTrack({x + w - 12, listY, 4, listH}, (int)rows.size(), visible, scroll);
}

// =============================================================================
// Analytics
// =============================================================================
static void DrawAnalytics() {
    Heading(PG_ANALYTICS);
    float x = gContentX, w = gContentW, y = CONTENT_Y, gap = 12;
    int waiting = CountStatus(1, 1), inProg = CountStatus(2, 4);
    float kw = (w - gap * 4) / 5.0f;
    Kpi({x, y, kw, 82}, "EMERGENCIES", F("%d", patCount), F("%d of %d shift quota", patCount, MAX_PATIENTS), I_ALERT, C_ACCENT);
    Kpi({x + (kw + gap), y, kw, 82}, "TREATED", F("%d", doneCount), patCount ? F("%d%% of registered", doneCount * 100 / patCount) : "No patients yet", I_CHECK, C_OK);
    Kpi({x + (kw + gap) * 2, y, kw, 82}, "WAITING", F("%d", waiting), F("%d in assignment or care", inProg), I_CLOCK, C_AMBER);
    Kpi({x + (kw + gap) * 3, y, kw, 82}, "REMAINING", F("%d", patCount - doneCount), F("%d more expected this shift", MAX_PATIENTS - patCount), I_USERS, C_SLATE);
    Kpi({x + (kw + gap) * 4, y, kw, 82}, "AVG RESPONSE", F("%.2f", AvgResponse()), respCount ? F("ticks, %d responses", respCount) : "No responses yet", I_ROUTE, C_VIOLET);

    float row2 = y + 82 + gap, h2 = 252, cw = (w - gap * 2) / 3.0f;
    // severity donut
    Rectangle a{x, row2, cw, h2}; Card(a);
    Txt("Severity distribution", a.x + 18, a.y + 14, 15, C_TEXT, true);
    int cnt[6] = {0};
    for (int i = 0; i < patCount; ++i) if (patients[i].sev >= 1 && patients[i].sev <= 5) ++cnt[patients[i].sev];
    Vector2 dc{a.x + 96, a.y + 142};
    if (patCount == 0) { Ring(dc, 56, 18, {237, 240, 244, 255}); TxtC("No data", dc.x, dc.y - 8, 12, C_MUTED); }
    else {
        float ang = -90;
        for (int s = 1; s <= 5; ++s) if (cnt[s]) { float sweep = 360.0f * cnt[s] / patCount; DrawRing(dc, 46, 66, ang, ang + sweep - (sweep > 4 ? 1.5f : 0), 40, SevColor(s)); ang += sweep; }
        TxtC(F("%d", patCount), dc.x, dc.y - 14, 24, C_TEXT, true); TxtC("patients", dc.x, dc.y + 10, 11, C_MUTED);
    }
    for (int s = 1; s <= 5; ++s) {
        float ly = a.y + 66 + (s - 1) * 32;
        DrawCircleV({a.x + 196, ly + 8}, 4.5f, SevColor(s));
        Txt(SevName(s), a.x + 208, ly, 12.5f, C_TEXT);
        TxtR(F("%d", cnt[s]), a.x + a.width - 18, ly, 12.5f, C_TEXT, true);
        Txt(patCount ? F("%d%%", cnt[s] * 100 / patCount) : "-", a.x + 208, ly + 14, 10.5f, C_MUTED);
    }
    // ambulance utilisation
    Rectangle b{x + cw + gap, row2, cw, h2}; Card(b);
    Txt("Ambulance utilisation", b.x + 18, b.y + 14, 15, C_TEXT, true);
    Txt("Share of ticks spent on a mission", b.x + 18, b.y + 34, 11.5f, C_MUTED);
    for (int i = 0; i < NUM_AMB; ++i) {
        float ay = b.y + 66 + i * 58;
        float u = gTick ? (float)fleet[i].busy / gTick : 0;
        Txt(F("AMB-%d", i + 1), b.x + 18, ay, 13, C_TEXT, true);
        TxtR(F("%d%%  |  %d trip%s", (int)(u * 100), fleet[i].trips, fleet[i].trips == 1 ? "" : "s"), b.x + b.width - 18, ay + 1, 12, C_MUTED);
        Bar({b.x + 18, ay + 24, b.width - 36, 9}, u, C_ACCENT);
    }
    float tu = gTick ? (fleet[0].busy + fleet[1].busy + fleet[2].busy) * 100.0f / (gTick * 3.0f) : 0;
    Txt(F("Fleet average %.1f%%", tu), b.x + 18, b.y + h2 - 26, 12, C_TEXT, true);
    // hospital occupancy + completion
    Rectangle c{x + (cw + gap) * 2, row2, cw, h2}; Card(c);
    Txt("Hospitals and completion", c.x + 18, c.y + 14, 15, C_TEXT, true);
    for (int h = 0; h < NUM_HOSP; ++h) {
        float hy = c.y + 48 + h * 34;
        int used = 8 - FreeBedsAll(h);
        Txt(F("Hospital %d", h + 1), c.x + 18, hy, 12.5f, C_TEXT, true);
        TxtR(F("%d / 8 beds", used), c.x + c.width - 18, hy + 1, 12, C_MUTED);
        Bar({c.x + 18, hy + 19, c.width - 36, 7}, used / 8.0f, used >= 7 ? C_CRIT : used >= 5 ? C_HIGH : C_OK);
    }
    float sy = c.y + 160;
    Rule(c.x + 18, sy - 10, c.x + c.width - 18);
    Txt("Treatment completion", c.x + 18, sy, 12.5f, C_TEXT, true);
    TxtR(F("%d / %d", doneCount, MAX_PATIENTS), c.x + c.width - 18, sy + 1, 12, C_MUTED);
    Rectangle sb{c.x + 18, sy + 24, c.width - 36, 12};
    RR(sb, 6, {237, 240, 244, 255});
    int segs[4] = {CountStatus(5, 5), CountStatus(4, 4), CountStatus(2, 3), CountStatus(1, 1)};
    Color segc[4] = {C_OK, C_VIOLET, C_ACCENT, C_AMBER};
    const char* segl[4] = {"Treated", "Treating", "In transit", "Waiting"};
    float px = sb.x;
    for (int i = 0; i < 4; ++i) if (segs[i] && patCount) { float sw2 = sb.width * segs[i] / patCount; ScissorS((int)sb.x, (int)sb.y, (int)sb.width, 12); DrawRectangle((int)px, (int)sb.y, (int)std::ceil(sw2), 12, segc[i]); EndScissorMode(); px += sw2; }
    float lx = c.x + 18;
    for (int i = 0; i < 4; ++i) { DrawCircleV({lx + 4, sy + 52}, 3.5f, segc[i]); Txt(F("%s %d", segl[i], segs[i]), lx + 12, sy + 45, 10.5f, C_MUTED); lx += 22 + TW(F("%s %d", segl[i], segs[i]), 10.5f); }

    // response times
    float row3 = row2 + h2 + gap, h3 = gSH - 20 - row3;
    Rectangle d{x, row3, w, h3}; Card(d);
    Txt("Response time by patient", d.x + 18, d.y + 14, 15, C_TEXT, true);
    float qsum = 0; int qn = 0, worst = 0;
    for (int i = 0; i < patCount; ++i) { if (patients[i].status == 1) { qsum += gTick - patients[i].arrive; ++qn; } if (patients[i].status >= 3) worst = std::max(worst, patients[i].resp); }
    TxtR(F("Average response %.2f ticks   |   Worst %d ticks   |   Average queue wait now %s", AvgResponse(), worst, qn ? F("%.1f ticks", qsum / qn) : "-"), d.x + d.width - 18, d.y + 17, 11.5f, C_MUTED);
    std::vector<int> bars;
    for (int i = 0; i < patCount; ++i) if (patients[i].status >= 3) bars.push_back(i);
    Rectangle plot{d.x + 56, d.y + 52, d.width - 78, h3 - 52 - 34};
    if (bars.empty() || plot.height < 40) TxtC("Response times appear here once ambulances reach their first patients.", d.x + d.width / 2, d.y + h3 / 2 - 4, 13, C_MUTED);
    else {
        int mx = std::max(1, worst);
        for (int g = 0; g <= 2; ++g) {
            float gy = plot.y + plot.height - plot.height * g / 2.0f;
            DrawRectangle((int)plot.x, (int)gy, (int)plot.width, 1, C_BORDER);
            TxtR(F("%d", (int)std::round(mx * g / 2.0f)), plot.x - 10, gy - 7, 10.5f, C_MUTED);
        }
        float bw2 = std::min(30.0f, plot.width / bars.size() - 6), step = plot.width / bars.size();
        for (size_t i = 0; i < bars.size(); ++i) {
            const Patient& p = patients[bars[i]];
            float bh = plot.height * p.resp / mx;
            Rectangle br{plot.x + i * step + (step - bw2) / 2, plot.y + plot.height - std::max(2.0f, bh), bw2, std::max(2.0f, bh)};
            RR(br, 3, SevColor(p.sev));
            if (step >= 26 || i % 3 == 0) TxtC(F("%d", p.id), br.x + bw2 / 2, plot.y + plot.height + 8, 10, C_MUTED);
            if (Hover({br.x - 2, plot.y, bw2 + 4, plot.height})) { gTip = {F("MR-%04d  %s", p.id, PatName(p).c_str()), F("%s, responded in %d ticks", SevName(p.sev), p.resp)}; gTipAt = {Mouse().x + 14.0f, Mouse().y + 14.0f}; }
        }
        float ay = plot.y + plot.height - plot.height * AvgResponse() / mx;
        for (float lx2 = plot.x; lx2 < plot.x + plot.width; lx2 += 10) DrawRectangle((int)lx2, (int)ay, 5, 1, C_TEXT);
        TxtR("average", plot.x + plot.width, ay - 15, 10.5f, C_TEXT, true);
    }
}

// =============================================================================
// Algorithm comparison
// =============================================================================
static void DrawCompare() {
    Heading(PG_COMPARE);
    float x = gContentX, w = gContentW, y = CONTENT_Y;
    Card({x, y, w, 96});
    Txt("Scheduling policy comparison", x + 20, y + 16, 16, C_TEXT, true);
    Txt("Both policies handle the same random emergencies, so differences come only from the dispatch order.", x + 20, y + 40, 12.5f, C_MUTED);
    Icon(I_INFO, x + 28, y + 71, 14, C_AMBER);
    Txt("Running a comparison uses the shared engine, so the live shift is replaced by a fresh one afterwards.", x + 44, y + 64, 12, C_AMBER, true);
    float bw = BtnWidth("Run comparison", I_PLAY) + 14;
    if (Button({x + w - 20 - bw, y + 28, bw, 40}, "Run comparison", B_PRIMARY, I_PLAY)) OpenModal(M_COMPARE);

    float ty = y + 108, th = gSH - 20 - ty;
    Card({x, ty, w, th});
    Txt("Results", x + 20, ty + 16, 15, C_TEXT, true);
    float lx = x + w - 20;
    lx -= TW("Urgency-first", 12, true) + 14; DrawCircleV({lx + 3, ty + 25}, 5, C_ACCENT); Txt("Urgency-first", lx + 14, ty + 18, 12, C_TEXT, true);
    lx -= TW("First-come-first-served", 12, true) + 34; DrawCircleV({lx + 3, ty + 25}, 5, C_FAINT); Txt("First-come-first-served", lx + 14, ty + 18, 12, C_TEXT, true);
    Rule(x + 20, ty + 50, x + w - 20);
    if (!gHasComparison) {
        Icon(I_COMPARE, x + w / 2, ty + th / 2 - 34, 38, C_BORDER_D);
        TxtC("No comparison has been run yet", x + w / 2, ty + th / 2, 16, C_TEXT, true);
        TxtC("Run it to see average response, critical-patient response and total shift length for both policies.", x + w / 2, ty + th / 2 + 26, 12.5f, C_MUTED);
        return;
    }
    const char* names[4] = {"Average response, all patients", "Average response, critical patients", "Worst critical response", "Total shift duration"};
    const char* sub[4] = {"Ticks from emergency to ambulance arrival", "Severity levels 1 and 2", "Longest wait among critical patients", "Ticks until all 40 patients are treated"};
    float rowH = std::min(92.0f, (th - 150) / 4.0f);
    for (int i = 0; i < 4; ++i) {
        float ry = ty + 62 + i * rowH;
        float f = i < 2 ? resFcfs[i] / 100.0f : (float)resFcfs[i], u = i < 2 ? resUrgent[i] / 100.0f : (float)resUrgent[i];
        bool na = (i == 1 || i == 2) && resFcfs[1] == 0 && resUrgent[1] == 0 && resFcfs[2] == 0 && resUrgent[2] == 0;
        Txt(names[i], x + 20, ry + 8, 13.5f, C_TEXT, true);
        Txt(sub[i], x + 20, ry + 28, 11.5f, C_MUTED);
        float bx = x + 300, bwid = w - 300 - 270, mxv = std::max(1.0f, std::max(f, u));
        if (na) { Txt("No critical patients in this run", bx, ry + 18, 12.5f, C_MUTED); }
        else {
            Bar({bx, ry + 10, bwid * 0.82f, 12}, f / mxv, C_FAINT);
            Bar({bx, ry + 32, bwid * 0.82f, 12}, u / mxv, C_ACCENT);
            Txt(i < 2 ? F("%.2f", f) : F("%d", (int)f), bx + bwid * 0.82f + 12, ry + 8, 12.5f, C_SLATE, true);
            Txt(i < 2 ? F("%.2f", u) : F("%d", (int)u), bx + bwid * 0.82f + 12, ry + 30, 12.5f, C_ACCENT, true);
            float diff = f - u;
            const char* msg; Color fg;
            if (std::fabs(diff) < 0.005f) { msg = "Same result"; fg = C_SLATE; }
            else if (diff > 0) { msg = f > 0 ? F("Urgency-first %.0f%% faster", diff * 100 / f) : "Urgency-first faster"; fg = C_OK; }
            else { msg = F("FCFS %.0f%% faster", -diff * 100 / std::max(0.01f, u)); fg = C_HIGH; }
            float mw = BadgeW(msg, false);
            Badge(x + w - 20 - mw, ry + 18, msg, fg, Fade(fg, 0.11f), false);
        }
        if (i < 3) Rule(x + 20, ry + rowH - 4, x + w - 20);
    }
    // plain-language reading of the numbers
    float iy = ty + 62 + 4 * rowH + 8;
    RR({x + 20, iy, w - 40, 48}, 8, C_ACCENT_L);
    Icon(I_INFO, x + 42, iy + 24, 16, C_ACCENT);
    const char* ins;
    if (resFcfs[1] == 0 && resUrgent[1] == 0) ins = "No critical patients appeared in this run, so only the overall averages can be compared.";
    else if (resUrgent[1] < resFcfs[1]) ins = F("Urgency-first reached critical patients %.2f ticks sooner on average, at an overall cost of %+.2f ticks.", (resFcfs[1] - resUrgent[1]) / 100.0f, (resUrgent[0] - resFcfs[0]) / 100.0f);
    else if (resUrgent[1] > resFcfs[1]) ins = "FCFS was faster for critical patients in this particular run. Run the comparison again with a new random sequence.";
    else ins = "Both policies reached critical patients equally fast in this run.";
    TxtFit(ins, x + 64, iy + 16, 12.5f, C_ACCENT_D, w - 100, true);
}

// =============================================================================
// Saved logs
// =============================================================================
struct LogRow { int id = 0, sev = 0, resp = 0, hosp = 0, bed = 0; std::string name; bool ok = false; std::string raw; };
static std::vector<LogRow> gLogRows;
static bool gLogExists = false;
static std::uintmax_t gLogSize = 0;
static std::string gLogMod, gLogPath;
static Field gLogSearch;
static int gLogSev = 0, gLogScroll = 0, gLogBad = 0;
static void LoadLog() {
    gLogRows.clear(); gLogBad = 0; gLogDirty = false; gLogMod.clear();
    std::error_code ec;
    std::filesystem::path p("medirush_log.txt");
    gLogPath = std::filesystem::absolute(p, ec).string();
    std::ifstream f(p, std::ios::in | std::ios::binary);
    gLogExists = (bool)f;
    if (!f) return;
    gLogSize = std::filesystem::file_size(p, ec);
    auto ft = std::filesystem::last_write_time(p, ec);
    if (!ec) {
        auto sc = std::chrono::time_point_cast<std::chrono::system_clock::duration>(ft - decltype(ft)::clock::now() + std::chrono::system_clock::now());
        time_t t = std::chrono::system_clock::to_time_t(sc); tm lt{};
#ifdef _WIN32
        localtime_s(&lt, &t);
#else
        localtime_r(&t, &lt);
#endif
        char b[48]; std::strftime(b, sizeof(b), "%d %b %Y, %H:%M", &lt); gLogMod = b;
    }
    std::string line;
    while (std::getline(f, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        size_t k = line.find_first_not_of(' ');
        if (k == std::string::npos) continue;
        std::string t = line.substr(k);
        if (t[0] == '-' || t.rfind("ID", 0) == 0) continue;
        LogRow r; char nm[32] = {0};
        if (std::sscanf(t.c_str(), "%d %31s %d %d H%d %d", &r.id, nm, &r.sev, &r.resp, &r.hosp, &r.bed) == 6) { r.name = nm; r.ok = true; }
        else { r.raw = t; ++gLogBad; }
        gLogRows.push_back(r);
    }
    gLogScroll = 0;
}
static void DrawLogs() {
    Heading(PG_LOGS);
    float x = gContentX, w = gContentW, y = CONTENT_Y;
    if (gLogDirty) LoadLog();
    Rectangle card{x, y, w, gSH - 20 - y};
    Card(card);
    FieldBox({x + 18, y + 16, 260, 38}, gLogSearch, "Search by ID or name", FM_TEXT, 20);
    Icon(I_SEARCH, x + 18 + 260 - 22, y + 35, 16, C_FAINT);
    float rx = x + w - 18;
    float sw2 = BtnWidth("Save log now", I_SAVE) + 8, rw = BtnWidth("Refresh", I_REFRESH) + 8;
    rx -= sw2; if (Button({rx, y + 16, sw2, 38}, "Save log now", B_PRIMARY, I_SAVE, false, "Write the current shift's records to the file")) ActSave();
    rx -= rw + 8; if (Button({rx, y + 16, rw, 38}, "Refresh", B_OUTLINE, I_REFRESH, false, "Reload the file from disk")) { LoadLog(); Notify(T_INFO, "Log reloaded from disk"); }
    float cx = x + 18, cy = y + 64;
    const char* sevL[] = {"All severities", "Critical", "High", "Moderate", "Low", "Minor"};
    for (int i = 0; i < 6; ++i) { float cw = TW(sevL[i], 12, true) + 26; if (Chip({cx, cy, cw, 28}, sevL[i], gLogSev == i)) gLogSev = i; cx += cw + 6; }
    // file meta line
    if (gLogExists) TxtR(F("%s  |  %.1f KB%s%s", Fit(gLogPath.c_str(), 11.5f, w * 0.45f).c_str(), gLogSize / 1024.0, gLogMod.empty() ? "" : "  |  saved ", gLogMod.c_str()), x + w - 18, cy + 8, 11.5f, C_MUTED);

    float tableY = y + 106, tw = w - 36;
    if (!gLogExists || gLogRows.empty()) {
        float cyc = tableY + (card.y + card.height - tableY) / 2;
        Icon(I_FILE, x + w / 2, cyc - 50, 40, C_BORDER_D);
        TxtC(!gLogExists ? "No saved log found" : "The log file has no patient records yet", x + w / 2, cyc - 14, 16, C_TEXT, true);
        TxtC("Records are written as patients finish treatment. Use Save log now to export the current shift.", x + w / 2, cyc + 12, 12.5f, C_MUTED);
        TxtC(gLogExists ? "The file exists but contains only the header." : "medirush_log.txt is created next to the program the first time you save.", x + w / 2, cyc + 32, 12, C_FAINT);
        return;
    }
    std::vector<LogRow*> rows;
    for (auto& r : gLogRows) {
        if (gLogSev && r.ok && r.sev != gLogSev) continue;
        if (gLogSev && !r.ok) continue;
        if (gLogSearch.len) {
            std::string q = gLogSearch.buf, hay = r.ok ? (std::to_string(r.id) + " " + r.name) : r.raw;
            std::transform(q.begin(), q.end(), q.begin(), ::tolower); std::transform(hay.begin(), hay.end(), hay.begin(), ::tolower);
            if (hay.find(q) == std::string::npos) continue;
        }
        rows.push_back(&r);
    }
    std::vector<Col> cols = {{"PATIENT ID", 120, 0, false}, {"NAME", 150, 0, false}, {"SEVERITY", 140, 0, false}, {"RESPONSE", 120, 1, false}, {"HOSPITAL", 110, 0, false}, {"BED", 130, 2, false}, {"OUTCOME", 130, 0, false}};
    std::vector<float> ox, ow; std::vector<bool> vis;
    LayoutCols(cols, tw, ox, ow, vis);
    TableHeader(cols, ox, ow, vis, x + 18, tableY, tw);
    float rowH = 42, listY = tableY + 40, listH = card.y + card.height - listY - 34;
    int visible = std::max(1, (int)(listH / rowH));
    Wheel({x, listY, w, listH}, gLogScroll, (int)rows.size(), visible);
    for (int i = gLogScroll; i < (int)rows.size() && i < gLogScroll + visible; ++i) {
        const LogRow& r = *rows[i];
        float ry = listY + (i - gLogScroll) * rowH, ty = ry + (rowH - 13) / 2 - 1, bx = x + 18;
        if (Hover({bx, ry, tw, rowH})) RR({bx, ry, tw, rowH}, 6, C_ROW);
        if (!r.ok) { Badge(bx + 12, ry + 10, "Unreadable line", C_AMBER, C_AMBER_BG, false); TxtFit(r.raw.c_str(), bx + 150, ty, 12, C_MUTED, tw - 170); }
        else {
            Txt(F("MR-%04d", r.id), bx + ox[0] + 12, ty, 12.5f, C_TEXT, true);
            TxtFit(r.name.c_str(), bx + ox[1] + 12, ty, 12.5f, C_TEXT, ow[1] - 16);
            SevBadge(bx + ox[2] + 12, ry + 10, r.sev);
            if (vis[3]) Txt(F("%d ticks", r.resp), bx + ox[3] + 12, ty, 12.5f, C_MUTED);
            Txt(F("Hospital %d", r.hosp), bx + ox[4] + 12, ty, 12.5f, C_TEXT);
            if (vis[5]) Txt(r.bed <= 2 ? F("ICU bed %d", r.bed) : F("General bed %d", r.bed - 2), bx + ox[5] + 12, ty, 12.5f, C_MUTED);
            Badge(bx + ox[6] + 12, ry + 10, "Treated", C_OK, C_OK_BG);
        }
        if (i < gLogScroll + visible - 1) Rule(x + 30, ry + rowH - 1, x + 18 + tw - 12);
    }
    if (rows.empty()) TxtC("No log entries match the search or filter.", x + w / 2, listY + 40, 13, C_MUTED);
    ScrollTrack({x + w - 12, listY, 4, listH}, (int)rows.size(), visible, gLogScroll);
    Rule(x + 18, card.y + card.height - 34, x + w - 18);
    Txt(F("%d of %d entries%s", (int)rows.size(), (int)gLogRows.size(), gLogBad ? F("  |  %d unreadable", gLogBad) : ""), x + 20, card.y + card.height - 24, 11.5f, C_MUTED);
    TxtR("The file format stores response time but no per-record timestamps.", x + w - 20, card.y + card.height - 24, 11.5f, C_FAINT);
}

// =============================================================================
// Sign-in
// =============================================================================
static Field gPwd;
static bool gShowPw = false;
static int gTries = 0;
static double gLockAt = 0;
static void TrySignIn() {
    if (gPwd.len == 0) return;
    char copy[40] = {0};
    std::memcpy(copy, gPwd.buf, std::min(gPwd.len, 38));
    gUser = CheckLogin(copy);
    gPwd.Clear();
    if (!gUser) { ++gTries; gLockAt = GetTime(); }
    else { gTries = 0; gFocus = nullptr; gPageSince = GetTime(); gPage = PG_LIVE; Notify(T_OK, F("Signed in as %s", gUser == 1 ? "Farrukh" : "Abdullah")); }
}
static void DrawLogin() {
    ClearBackground(C_BG);
    float leftW = std::max(360.0f, gSW * 0.42f);
    DrawRectangle(0, 0, (int)leftW, gSH, C_SIDEBAR);
    RR({64, 64, 46, 46}, 11, C_ACCENT);
    DrawRectangle(64 + 20, 64 + 9, 7, 28, WHITE); DrawRectangle(64 + 9, 64 + 20, 28, 7, WHITE);
    Txt("MediRush", 126, 66, 26, WHITE, true);
    Txt("Emergency triage and dispatch", 127, 98, 12, C_SIDE_TXT);
    float ty = gSH * 0.38f;
    Txt("Every second", 64, ty, 36, WHITE, true);
    Txt("is accounted for.", 64, ty + 46, 36, {147, 197, 253, 255}, true);
    Txt("One view of triage queues, ambulance dispatch and", 64, ty + 112, 14.5f, {209, 213, 219, 255});
    Txt("hospital capacity, driven by the assembly simulation engine.", 64, ty + 134, 14.5f, {209, 213, 219, 255});
    const char* feats[] = {"Live city map with routes and road closures", "Priority triage with automatic aging", "Algorithm comparison and saved shift logs"};
    for (int i = 0; i < 3; ++i) { Icon(I_CHECK, 72, ty + 190 + i * 30, 15, {96, 165, 250, 255}); Txt(feats[i], 92, ty + 182 + i * 30, 13, {156, 163, 175, 255}); }
    Txt(F("Version %s  |  Authorised staff only", APP_VERSION), 64, gSH - 48, 11.5f, {107, 114, 128, 255});

    float cw = 420, chh = 392;
    Rectangle card{leftW + (gSW - leftW - cw) / 2, (gSH - chh) / 2, cw, chh};
    Card(card);
    Txt("Welcome back", card.x + 32, card.y + 32, 26, C_TEXT, true);
    Txt("Sign in to open the operations workspace.", card.x + 32, card.y + 68, 13, C_MUTED);
    Txt("STAFF PASSWORD", card.x + 32, card.y + 114, 10.5f, C_MUTED, true);
    if (!gFocus) gFocus = &gPwd;
    bool locked = gTries >= 3 && GetTime() - gLockAt < 5.0;
    Rectangle fld{card.x + 32, card.y + 136, cw - 64, 46};
    bool enter = FieldBox(fld, gPwd, "Enter your password", FM_PASSWORD, 30, gShowPw, gTries > 0 && !locked && false);
    if (Button({fld.x + fld.width - 62, fld.y + 7, 54, 32}, gShowPw ? "Hide" : "Show", B_GHOST)) gShowPw = !gShowPw;
    if (gTries > 0) {
        if (locked) { Icon(I_ALERT, card.x + 40, card.y + 205, 14, C_CRIT); Txt(F("Too many attempts. Try again in %d s.", (int)std::ceil(5.0 - (GetTime() - gLockAt))), card.x + 54, card.y + 198, 12, C_CRIT, true); }
        else { Icon(I_ALERT, card.x + 40, card.y + 205, 14, C_CRIT); Txt(F("Incorrect password. %d attempt%s left.", 3 - gTries, 3 - gTries == 1 ? "" : "s"), card.x + 54, card.y + 198, 12, C_CRIT, true); }
        if (gTries >= 3 && !locked) gTries = 0;
    } else Txt("Use the administrator password issued to you.", card.x + 32, card.y + 198, 12, C_MUTED);
    if (Button({card.x + 32, card.y + 238, cw - 64, 46}, locked ? "Locked, please wait" : "Sign in", B_PRIMARY, I_NONE, locked) || (enter && !locked)) TrySignIn();
    Rule(card.x + 32, card.y + 312, card.x + cw - 32);
    Txt("Protected access. Sessions are local to this computer.", card.x + 32, card.y + 330, 11.5f, C_FAINT);
}

// =============================================================================
// Fonts and main loop
// =============================================================================
static bool FindAsset(const char* rel, std::string& out) {
    std::string a = std::string("assets/fonts/") + rel, b = std::string(GetApplicationDirectory()) + "assets/fonts/" + rel, c = std::string("../assets/fonts/") + rel;
    for (const std::string& p : {a, b, c}) if (FileExists(p.c_str())) { out = p; return true; }
    return false;
}
static Font LoadUiFont(const char* local, const char* windows, int* cps, int n) {
    std::string path; Font f{};
    if (FindAsset(local, path)) f = LoadFontEx(path.c_str(), 40, cps, n);
    if (!f.texture.id && FileExists(windows)) f = LoadFontEx(windows, 40, cps, n);
    return f;
}

#ifdef MEDIRUSH_PREVIEW
static void PreviewHook();
#endif

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    InitWindow(1440, 900, "MediRush | Emergency Response System");
    int mon = GetCurrentMonitor(), mw = GetMonitorWidth(mon), mh = GetMonitorHeight(mon);
    if (mw > 0 && mh > 0 && (mw < 1500 || mh < 960)) SetWindowSize(std::max(1100, mw - 80), std::max(700, mh - 120));
    SetWindowMinSize(1100, 700);
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);

    std::vector<int> cps;
    for (int c = 32; c < 127; ++c) cps.push_back(c);
    for (int c : {0x00A0, 0x00B7, 0x2013, 0x2014, 0x2022, 0x2026, 0x2212}) cps.push_back(c);
    gFont = LoadUiFont("Inter-Regular.otf", "C:/Windows/Fonts/segoeui.ttf", cps.data(), (int)cps.size());
    gBold = LoadUiFont("Inter-SemiBold.otf", "C:/Windows/Fonts/segoeuib.ttf", cps.data(), (int)cps.size());
    if (!gFont.texture.id) gFont = GetFontDefault();
    if (!gBold.texture.id) gBold = gFont;
    SetTextureFilter(gFont.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(gBold.texture, TEXTURE_FILTER_BILINEAR);

    ResetAll();
    for (int a = 0; a < NUM_AMB; ++a) gPrev[a] = fleet[a].pos;
    gPageSince = GetTime();

    while (!gQuit && !WindowShouldClose()) {
        {   // zoom: bigger text on big screens, but never below the layout's 1100 x 700 design size
            if (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) {
                if (IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD)) gUserScale = std::min(2.0f, gUserScale + 0.1f);
                if (IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT)) gUserScale = std::max(1.0f, gUserScale - 0.1f);
                if (IsKeyPressed(KEY_ZERO)) gUserScale = 1.5f;
            }
            int rw = GetScreenWidth(), rh = GetScreenHeight();
            gScale = std::max(0.8f, std::min(gUserScale, std::min(rw / 1100.0f, rh / 700.0f)));
            gSW = (int)(rw / gScale); gSH = (int)(rh / gScale);
        }
        gChars.clear();
        for (int ch; (ch = GetCharPressed()) > 0;) gChars.push_back(ch);
        gHand = false; gTip.clear();
        float target = (gUserCollapse || gSW < 1240) ? 72.0f : 232.0f;
        gSideW += (target - gSideW) * std::min(1.0f, 14.0f * GetFrameTime());
        if (std::fabs(target - gSideW) < 0.5f) gSideW = target;
        gContentX = gSideW + 28; gContentW = gSW - gContentX - 28;

        BeginDrawing();
        ClearBackground(C_BG);
        BeginMode2D(Camera2D{{0, 0}, {0, 0}, 0.0f, gScale});
        if (!gUser) {
            gBlocked = false;
            DrawLogin();
        } else {
            SimUpdate();
            bool typing = gFocus != nullptr;
            if (gModal == Modal::M_NONE && !typing) {
                if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_P)) ActToggleRun();
                if (gPage == PG_LIVE && !IsKeyDown(KEY_LEFT_CONTROL) && !IsKeyDown(KEY_RIGHT_CONTROL)) {
                    if (IsKeyPressed(KEY_B)) ActBlock();
                    if (IsKeyPressed(KEY_U)) ActUnblock();
                    if (IsKeyPressed(KEY_E)) ActEmergency();
                    if (IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD)) ActSpeed(1);
                    if (IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT)) ActSpeed(-1);
                }
            }
            ClearBackground(C_BG);
            gBlocked = gModal != Modal::M_NONE;
            DrawSidebar();
            DrawTopbar();
            gBlocked = gModal != Modal::M_NONE || gMenu != 0;
            switch (gPage) {
            case PG_LIVE: DrawLive(); break;
            case PG_PATIENTS: DrawPatients(); break;
            case PG_AMBULANCES: DrawAmbulances(); break;
            case PG_HOSPITALS: DrawHospitals(); break;
            case PG_ANALYTICS: DrawAnalytics(); break;
            case PG_COMPARE: DrawCompare(); break;
            case PG_LOGS: DrawLogs(); break;
            case PG_SEARCH: DrawSearch(); break;
            default: break;
            }
            gBlocked = gModal != Modal::M_NONE;
            DrawMenus();
            DrawModals();
        }
        DrawToasts();
        DrawTooltip();
        EndMode2D();
        SetMouseCursor(gHand ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_DEFAULT);
#ifdef MEDIRUSH_PREVIEW
        PreviewHook();
#endif
        EndDrawing();
    }
    UnloadFont(gBold);
    if (gFont.texture.id != gBold.texture.id) UnloadFont(gFont);
    CloseWindow();
    return 0;
}
