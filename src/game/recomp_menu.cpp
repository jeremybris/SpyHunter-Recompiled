// The port's settings in the game's own menus: "RECOMP" as the fourth entry of System Options in the main menu, and as
// the seventh row of the pause menu's options. "CHEATS", the fifth entry of System Options, is a page of the same kind
// with the game's cheat codes as switches (cheats.cpp). And QUIT, the fifth entry of the main menu itself and
// of the pause menu's row.
//
// The main menu is a list of page objects (class_173758 +0xAC, by number); System Options is number 3. Its Recomp page
// and its Cheats page have no object of their own, since what the game calls must be one of its functions: they are System
// Options again, entered through the game's own fade from page 3 to page 3, with g_open set. They are drawn by the Settings page, whose rows are
// left out while g_hide_rows is set, and the pause menu's by the options there in the same way.
//
// A Recomp row's value is the F10 panel's, which is also what steps it, so both always agree.
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/panel.h"
#include "cheats.h"
#include "xdk/hle.h"

namespace {

using kernel::CallGuest;
using kernel::R32;
using kernel::W32;

struct Row {
    const char* text;
    const char* setting;  // the panel's label
};
constexpr Row kRows[] = {
    {"WIDESCREEN", "WIDESCREEN"},
    {"RESOLUTION", "RESOLUTION"},
    {"RENDER RESOLUTION", "RENDER RESOLUTION"},
    {"DISPLAY MODE", "DISPLAY MODE"},
    {"VERTICAL SYNC", "VERTICAL SYNC"},
    {"ANTI-ALIASING", "MSAA"},
    {"TEXTURE FILTERING", "ANISOTROPIC FILTERING"},
    {"BRIGHTNESS", "BRIGHTNESS"},
    {"SKIP INTRO VIDEOS", "SKIP INTRO VIDEOS"},
};
constexpr int kRowCount = int(std::size(kRows));

constexpr uint32_t kLanguage = 0x1F1336;  // a byte
constexpr uint32_t kPageNumber = 0x1D6940, kSystemOptions = 3;
constexpr uint32_t kSystemVtable = 0x172D78;
struct Color {
    float r, g, b, a;
};
constexpr Color kOn{0.4043f, 0.549f, 1, 0.9f}, kOff{0.2149f, 0.2649f, 0.402f, 1};  // of the pause menu's rows
constexpr float kRowScale = 0.85f;
constexpr int kMenuStep = 25, kPauseRowStep = 27;  // from row to row, what each frame has room for
constexpr int kValueX = 270, kSwitchX = 390, kRightEdge = 590;

float F32(uint32_t at) {
    float v;
    std::memcpy(&v, kernel::HostPtr(at), 4);
    return v;
}
void SetF32(uint32_t at, float v) { std::memcpy(kernel::HostPtr(at), &v, 4); }
uint32_t Bits(float v) {
    uint32_t b;
    std::memcpy(&b, &v, 4);
    return b;
}
int8_t Language() { return *static_cast<int8_t*>(kernel::HostPtr(kLanguage)); }

uint32_t Call(X86Context& ctx, uint32_t self, uint32_t fn, std::initializer_list<uint32_t> args = {}) {
    ctx.ecx = self;
    return CallGuest(ctx, fn, args);
}

// strings the game can read: one that stays, and one for the length of a call
uint32_t Lasting(const char* s) {
    uint32_t at = mem::AllocSystem(16);
    std::memcpy(kernel::HostPtr(at), s, std::strlen(s) + 1);
    return at;
}
enum Page { kNone, kRecomp, kCheats };
uint32_t Title(Page page) {
    static const uint32_t recomp = Lasting("RECOMP"), cheats = Lasting("CHEATS");
    return page == kCheats ? cheats : recomp;
}
uint32_t Text(const std::string& s) {
    constexpr size_t kSize = 64;
    static const uint32_t at = mem::AllocSystem(kSize);
    size_t n = std::min(s.size(), kSize - 1);
    char* to = static_cast<char*>(kernel::HostPtr(at));
    std::memcpy(to, s.data(), n);
    to[n] = 0;
    return at;
}

// ---- Rows

int g_row = 0;  // the selected one

int RowCount(Page page) { return page == kCheats ? cheats::kCount : kRowCount; }
const char* RowText(Page page, int row) { return page == kCheats ? cheats::Label(row) : kRows[row].text; }

// drawn every frame, and reading the rows asks Windows for its monitors: read again twice a second, or when stepped
std::string Value(const char* setting, bool fresh = false) {
    using Clock = std::chrono::steady_clock;
    static std::vector<app::panel::MenuRow> rows;
    static Clock::time_point read;
    if (fresh || rows.empty() || Clock::now() - read > std::chrono::milliseconds(500)) {
        rows = app::panel::SettingsRows();
        read = Clock::now();
    }
    for (const app::panel::MenuRow& row : rows)
        if (row.label == setting) {
            std::string out = row.value;
            for (char& c : out) c = char(std::toupper(uint8_t(c)));
            return out;
        }
    return "";
}
std::string RowValue(Page page, int row) {
    return page == kCheats ? cheats::IsOn(row) ? "ON" : "OFF" : Value(kRows[row].setting);
}
void StepValue(X86Context& ctx, Page page, int step) {
    if (page == kCheats) return cheats::Switch(ctx, g_row);
    const char* setting = kRows[g_row].setting;
    app::panel::StepSettingsRow(setting, step);
    LOGR("recomp menu: %s is now %s", setting, Value(setting, true).c_str());
}
void MoveRow(Page page, int step) { g_row = (g_row + step + RowCount(page)) % RowCount(page); }

// ---- Drawing. Screen positions are the game's: 640 by 480, texts from the bottom up

constexpr uint32_t kTextFont = 0x8, kTextScale = 0x1C;  // of a text object

float Width(X86Context& ctx, uint32_t font, const std::string& s) {
    float w = 0;
    for (char c : s)
        if (uint32_t advance = Call(ctx, font, 0xF1C40, {uint8_t(c)})) w += F32(advance);
    return w;
}

void DrawString(X86Context& ctx, uint32_t text, const std::string& s, int x, int y, const Color& color, float alpha, float scale, int right = 0) {
    Call(ctx, text, R32(R32(text) + 0x44));  // vtable 17: ready to draw
    Call(ctx, text, 0xB0BF0, {Bits(color.r), Bits(color.g), Bits(color.b), Bits(color.a * alpha)});
    const float was_x = F32(text + kTextScale), was_y = F32(text + kTextScale + 4);
    float across = scale;
    if (right)
        if (float w = Width(ctx, R32(text + kTextFont), s); w * across > float(right - x)) across = float(right - x) / w;
    SetF32(text + kTextScale, across);
    SetF32(text + kTextScale + 4, scale);
    Call(ctx, text, 0xB0620, {Text(s), uint32_t(x), uint32_t(y)});
    SetF32(text + kTextScale, was_x);
    SetF32(text + kTextScale + 4, was_y);
}

// first: the game's own first row, an object with its place and its text object
void DrawRows(X86Context& ctx, Page page, uint32_t first, int step, float alpha) {
    const uint32_t text = R32(first + 0x34);
    const int x = int(R32(first)), top = 0x1AE - int(R32(first + 4));
    for (int i = 0; i < RowCount(page); i++) {
        const Color& color = i == g_row ? kOn : kOff;
        DrawString(ctx, text, RowText(page, i), x, top - i * step, color, alpha, kRowScale);
        DrawString(ctx, text, RowValue(page, i), x + (page == kCheats ? kSwitchX : kValueX), top - i * step, color, alpha, kRowScale, kRightEdge);
    }
}

// the glow behind the selected row: the game has a size for each of its rows, about this much wider than their text
void PlaceGlow(X86Context& ctx, uint32_t glow, uint32_t first, const char* label, float scale, int left, int y) {
    const float w = Width(ctx, R32(R32(first + 0x34) + kTextFont), label) * scale;
    const float all = 107 + 1.3f * w;
    Call(ctx, glow, 0xEE340, {uint32_t(all), 30});
    Call(ctx, glow, 0xEE310, {uint32_t(int(float(R32(first)) - (all - w) / 2) + left), uint32_t(y)});
}

// the language table's title for the length of a call
struct TitleSwap {
    uint32_t at, was;
    TitleSwap(uint32_t table, Page page) : at(table + 4 * uint32_t(Language())), was(R32(at)) { W32(at, Title(page)); }
    ~TitleSwap() { W32(at, was); }
};

bool g_hide_rows = false;  // while the game draws one of its options pages for one of these

// ---- Main menu

uint32_t g_settings_page = 0;  // the Settings page's object, made with System Options
Page g_open = kNone;           // what page 3 is now, if not System Options
Page g_opening = kNone;        // and will be, once faded over

enum Sound : uint32_t { kMove = 0x71510, kAccept = 0x71540 };
void Play(X86Context& ctx, Sound sound) { Call(ctx, CallGuest(ctx, 0x72F90, {}), sound); }

bool IsOpen(uint32_t page) { return g_open && R32(page) == kSystemVtable; }

// up, down, left and right on the open page; false when it is another
bool MenuInput(X86Context& ctx, int move, int step) {
    if (!IsOpen(ctx.ecx)) return false;
    X86Context before = ctx;
    if (move) MoveRow(g_open, move);
    if (step) StepValue(ctx, g_open, step);
    Play(ctx, kMove);
    ctx = before;
    kernel::Return(ctx, 0, 0);
    return true;
}

}  // namespace

namespace {

// a page's next entry, its text centred on the menu's ring and the glow shown behind it while it is selected
constexpr uint32_t kMenuFont = 0x1F17A0, kMenuCentre = 318, kGlowTop = 428;  // a glow is this far down less its text's place
void AddEntry(X86Context& ctx, uint32_t page, uint32_t text, const char* label, uint32_t y, uint32_t glow_width) {
    constexpr uint32_t kGlowPicture = 0x16E5F8;
    const uint32_t font = R32(kMenuFont), at = R32(page + 8);
    Call(ctx, page, 0x54700, {kMenuCentre - uint32_t(Width(ctx, font, label) / 2), y, text, font});
    const uint32_t entry = R32(R32(page + 4) + at * 4);
    Call(ctx, entry, 0x24A10, {kGlowPicture});
    Call(ctx, R32(entry + 0x60), 0xEE340, {glow_width, 30});
    Call(ctx, R32(entry + 0x60), 0xEE310, {kMenuCentre - glow_width / 2, kGlowTop - y});
}

// the main menu and System Options: the game's entries are 40 to 45 apart, five have the ring's middle to themselves at 40
constexpr uint32_t kMainRow = 0x20, kQuitRow = 4, kSystemRow = 0x10, kRecompEntry = 3, kCheatsEntry = 4, kMainTop = 299, kMainStep = 40;
int g_placing = -1;     // the entry being placed while the game makes the page
void PlaceGlows(X86Context& ctx, uint32_t page, std::initializer_list<uint32_t> lefts) {
    uint32_t i = 0;
    for (uint32_t left : lefts) {
        Call(ctx, R32(R32(R32(page + 4) + i * 4) + 0x60), 0xEE310, {left, kGlowTop - kMainTop + kMainStep * i});
        i++;
    }
}
bool g_quitting = false;

// closes the window, as its own button does; the menus take no more input until then
void Quit(const char* from) {
    LOGR("%s: quit", from);
    g_quitting = true;
    app::Quit();
}

}  // namespace

// 0x54700 (x, y, text, font): adds an entry to a page
X86_EXTERN_FUNC(__imp__sub_00054700);
X86_FUNC(sub_00054700) {
    if (g_placing >= 0) W32(ctx.esp + 8, kMainTop - kMainStep * uint32_t(g_placing++));
    __imp__sub_00054700(ctx, base);
}

// 0x54BD0 makes the main menu: OPERATIONS, TWO - PLAYER, SYSTEM OPTIONS and DOSSIER
X86_EXTERN_FUNC(__imp__sub_00054BD0);
X86_FUNC(sub_00054BD0) {
    const uint32_t page = ctx.ecx;
    g_placing = 0;
    __imp__sub_00054BD0(ctx, base);
    g_placing = -1;
    const X86Context after = ctx;
    PlaceGlows(ctx, page, {180, 170, 162, 210});  // as the game has them
    static const uint32_t text = Lasting("QUIT");
    AddEntry(ctx, page, text, "QUIT", kMainTop - kMainStep * kQuitRow, 150);
    ctx = after;
}

// 0x54800: the page behind the main menu's selected entry, asked when A is pressed. QUIT stays on this page
X86_EXTERN_FUNC(__imp__sub_00054800);
X86_FUNC(sub_00054800) {
    if (R32(ctx.ecx + kMainRow) != kQuitRow) return __imp__sub_00054800(ctx, base);
    Quit("main menu");
    kernel::Return(ctx, 0, 0);
}

// 0x60FF0 makes System Options: its entries are SETTINGS, CONTROLLER and EXTRAS
X86_EXTERN_FUNC(__imp__sub_00060FF0);
X86_FUNC(sub_00060FF0) {
    const uint32_t page = ctx.ecx;
    g_placing = 0;
    __imp__sub_00060FF0(ctx, base);
    g_placing = -1;
    X86Context after = ctx;
    g_open = g_opening = kNone;
    PlaceGlows(ctx, page, {215, 190, 230});  // as the game has them
    AddEntry(ctx, page, Title(kRecomp), "RECOMP", kMainTop - kMainStep * kRecompEntry, 190);
    AddEntry(ctx, page, Title(kCheats), "CHEATS", kMainTop - kMainStep * kCheatsEntry, 190);
    ctx = after;
}

// 0x6BC50 makes Settings
X86_EXTERN_FUNC(__imp__sub_0006BC50);
X86_FUNC(sub_0006BC50) {
    __imp__sub_0006BC50(ctx, base);
    g_settings_page = ctx.eax;
}

// 0x60D30: the page behind the selected entry, asked when A is pressed. On the pages added here A steps the row
X86_EXTERN_FUNC(__imp__sub_00060D30);
X86_FUNC(sub_00060D30) {
    const uint32_t page = ctx.ecx, entry = R32(page + kSystemRow);
    if (R32(page) != kSystemVtable || (!g_open && entry < kRecompEntry)) return __imp__sub_00060D30(ctx, base);
    const X86Context before = ctx;
    if (g_open) StepValue(ctx, g_open, 1);
    else g_opening = entry == kCheatsEntry ? kCheats : kRecomp, g_row = 0;
    ctx = before;
    kernel::Return(ctx, kSystemOptions, 0);
}

// 0x71780 (page number): fades to a page
X86_EXTERN_FUNC(__imp__sub_00071780);
X86_FUNC(sub_00071780) {
    const uint32_t to = R32(ctx.esp + 4);
    if (g_quitting) return kernel::Return(ctx, 0, 1);
    if (R32(kPageNumber) == kSystemOptions) {
        if (to == kSystemOptions && !g_opening) return kernel::Return(ctx, 0, 1);  // A on a row
        if (to != kSystemOptions) {
            g_opening = kNone;
            if (g_open) W32(ctx.esp + 4, kSystemOptions);  // back to System Options, not to what is before it
        }
    }
    __imp__sub_00071780(ctx, base);
}

// 0x6BFB0: a page is entered, the screen black
X86_EXTERN_FUNC(__imp__sub_0006BFB0);
X86_FUNC(sub_0006BFB0) {
    if (R32(ctx.ecx) == kSystemVtable) {
        g_open = g_opening;
        g_opening = kNone;
    }
    __imp__sub_0006BFB0(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_0006C5E0);
X86_FUNC(sub_0006C5E0) {  // up
    if (!MenuInput(ctx, -1, 0)) __imp__sub_0006C5E0(ctx, base);
}
X86_EXTERN_FUNC(__imp__sub_0006C630);
X86_FUNC(sub_0006C630) {  // down
    if (!MenuInput(ctx, 1, 0)) __imp__sub_0006C630(ctx, base);
}
X86_EXTERN_FUNC(__imp__sub_00060D10);
X86_FUNC(sub_00060D10) {  // left
    if (!MenuInput(ctx, 0, -1)) __imp__sub_00060D10(ctx, base);
}
X86_EXTERN_FUNC(__imp__sub_00060D20);
X86_FUNC(sub_00060D20) {  // right
    if (!MenuInput(ctx, 0, 1)) __imp__sub_00060D20(ctx, base);
}

// 0x60D90 draws System Options, 0x6BA00 Settings
X86_EXTERN_FUNC(__imp__sub_00060D90);
X86_EXTERN_FUNC(__imp__sub_0006BA00);
X86_FUNC(sub_00060D90) {
    if (!IsOpen(ctx.ecx) || !g_settings_page) return __imp__sub_00060D90(ctx, base);
    constexpr uint32_t kRow = 0x10, kNoRow = 100, kFirstRow = 0x2C, kGlow = 0x44;
    const X86Context before = ctx;
    const uint32_t page = g_settings_page, first = R32(page + kFirstRow), row = R32(page + kRow);
    PlaceGlow(ctx, R32(page + kGlow), first, RowText(g_open, g_row), kRowScale, 0, int(R32(0x1F1860)) + 115 + g_row * kMenuStep);
    W32(page + kRow, kNoRow);  // the glow stays where it was put
    g_hide_rows = true;
    ctx = before;
    ctx.ecx = page;
    {
        TitleSwap title(0x1C26B0, g_open);
        __imp__sub_0006BA00(ctx, base);
    }
    const X86Context after = ctx;
    g_hide_rows = false;
    W32(page + kRow, row);
    DrawRows(ctx, g_open, first, kMenuStep, 1);
    ctx = after;
}

// the kinds of rows on the game's options pages: (text, colour, alpha) and three with (text, colour)
#define SPY_ROW(name, args)                                \
    X86_EXTERN_FUNC(__imp__##name);                        \
    X86_FUNC(name) {                                       \
        if (g_hide_rows) return kernel::Return(ctx, 0, args); \
        __imp__##name(ctx, base);                          \
    }
SPY_ROW(sub_00025450, 3)
SPY_ROW(sub_00025680, 2)
SPY_ROW(sub_00025890, 2)
SPY_ROW(sub_000259B0, 2)

// ---- Pause menu: the object of a mission's pause, its options open while +0x144 is 2, rows 4 to 9 (+0x140)

namespace {

constexpr uint32_t kPauseRow = 0x140, kFirstPauseRow = 4, kLastPauseRow = 9, kRecompRow = 10;
constexpr int kPauseStep = 35;
bool g_pause_open = false;

// the controller that paused. Buttons: held this frame, held the last one
uint32_t PausePad() { return R32(*static_cast<uint8_t*>(kernel::HostPtr(0x1DE054)) ? 0x1F04B8 : 0x1F04BC); }
bool Pressed(uint32_t pad, uint32_t button) {
    const uint8_t* p = static_cast<uint8_t*>(kernel::HostPtr(pad));
    return !p[0] && p[0x14 + button] && !p[0x24 + button];
}
enum Button : uint32_t { kBack = 0, kStart = 1, kB = 2, kA = 5, kLeft = 10, kRight = 11, kUp = 12, kDown = 13 };

// one of the four directions, from the d-pad or a stick held, which repeats as in the main menu
int Direction(uint32_t pad) {
    using Clock = std::chrono::steady_clock;
    static int held = -1;
    static Clock::time_point next;
    for (int button : {kLeft, kRight, kUp, kDown})
        if (Pressed(pad, uint32_t(button))) return button;
    int now = -1;
    for (uint32_t stick = 0; stick < 2; stick++) {
        const float x = F32(pad + 4 + stick * 4), y = F32(pad + 0xC + stick * 4);
        if (x > 0.7f) now = kRight;
        else if (x < -0.7f) now = kLeft;
        else if (y > 0.7f) now = kUp;
        else if (y < -0.7f) now = kDown;
    }
    const auto t = Clock::now();
    if (now < 0 || (now == held && t < next)) return held = now, -1;
    next = t + std::chrono::milliseconds(now == held ? 120 : 600);
    held = now;
    return now;
}

void PauseSound(X86Context& ctx, uint32_t menu) { Call(ctx, menu, 0x81E20); }

}  // namespace

// 0x8B630: the options' input, every frame
X86_EXTERN_FUNC(__imp__sub_0008B630);
X86_FUNC(sub_0008B630) {
    const uint32_t menu = ctx.ecx, pad = PausePad(), row = R32(menu + kPauseRow);
    const bool leaving = *static_cast<uint8_t*>(kernel::HostPtr(menu + 0x28)) != 0;
    if (leaving) g_pause_open = false;
    if (g_pause_open) {
        const X86Context before = ctx;
        const int direction = Direction(pad);
        bool sound = true;
        if (Pressed(pad, kB) || Pressed(pad, kBack)) g_pause_open = false;
        else if (Pressed(pad, kA) || Pressed(pad, kStart) || direction == kRight) StepValue(ctx, kRecomp, 1);
        else if (direction == kLeft) StepValue(ctx, kRecomp, -1);
        else if (direction == kUp) MoveRow(kRecomp, -1);
        else if (direction == kDown) MoveRow(kRecomp, 1);
        else sound = false;
        if (sound) PauseSound(ctx, menu);
        ctx = before;
        return kernel::Return(ctx, 0, 0);
    }
    if (!leaving && row == kRecompRow && (Pressed(pad, kA) || Pressed(pad, kStart))) {
        const X86Context before = ctx;
        g_pause_open = true;
        g_row = 0;
        PauseSound(ctx, menu);
        ctx = before;
        return kernel::Return(ctx, 0, 0);
    }
    __imp__sub_0008B630(ctx, base);
    // around the end by way of the seventh row. From it the game's own steps lead to its neighbours
    const uint32_t now = R32(menu + kPauseRow);
    if ((row == kFirstPauseRow && now == kLastPauseRow) || (row == kLastPauseRow && now == kFirstPauseRow)) W32(menu + kPauseRow, kRecompRow);
}

// 0x87370 draws the options
X86_EXTERN_FUNC(__imp__sub_00087370);
X86_FUNC(sub_00087370) {
    constexpr uint32_t kFirstRow = 0x134, kGlow = 0x40, kAlpha = 0x30;
    constexpr int kGlowTop = 96, kGlowLeft = 10;
    const X86Context before = ctx;
    const uint32_t menu = ctx.ecx, row = R32(menu + kPauseRow), first = R32(menu + kFirstRow);
    if (g_pause_open || row == kRecompRow) {
        PlaceGlow(ctx, R32(menu + kGlow), first, g_pause_open ? kRows[g_row].text : "RECOMP", g_pause_open ? kRowScale : 1, kGlowLeft,
                  kGlowTop + (g_pause_open ? g_row * kPauseRowStep : 6 * kPauseStep));
        ctx = before;
    }
    if (g_pause_open) {
        g_hide_rows = true;
        TitleSwap title(0x1DC00C, kRecomp);
        __imp__sub_00087370(ctx, base);
        g_hide_rows = false;
    } else {
        __imp__sub_00087370(ctx, base);
    }
    const X86Context after = ctx;
    const float alpha = F32(menu + kAlpha);
    if (g_pause_open) {
        DrawRows(ctx, kRecomp, first, kPauseRowStep, alpha);
    } else {
        const uint32_t text = R32(first + 0x34);
        DrawString(ctx, text, "RECOMP", int(R32(first)), 0x1AE - int(R32(first + 4)) - 6 * kPauseStep, row == kRecompRow ? kOn : kOff,
                   alpha, F32(text + kTextScale));
    }
    ctx = after;
}

// The row CONTINUE, RESTART, OPTIONS, EXIT (+0x140 is 0 to 3), shown while +0x144 is 0. QUIT is a fifth, and asks with the
// prompt that EXIT opens. The game places the four for themselves, so all five are placed here, evenly
namespace {

constexpr uint32_t kQuitPlace = 4, kNoPlace = 100;
constexpr uint32_t kExitPrompt = 0x11D, kRestartPrompt = 0x11C;  // bytes: open
constexpr uint32_t kPrompt = 0x120, kPromptYes = 8;              // the prompt, and its byte: on YES
constexpr uint32_t kRowTexts[] = {0x6C, 0x70, 0x7C, 0x74};       // the four's text objects
constexpr uint32_t kRowNames[] = {0x1DBF6C, 0x1DBF80, 0x1DBF94, 0x1DBFA8};  // and language tables
constexpr int kRowLeft = 50, kRowRight = 600, kRowTextY = 378, kRowGlowY = 50;
bool g_quit_prompt = false;  // the prompt is QUIT's

struct PauseRow {
    uint32_t menu = 0, selected = 0;
    int x[5]{}, width[5]{};
} g_drawing;  // menu is 0 but for the time the game draws its row

uint8_t& Byte(uint32_t at) { return *static_cast<uint8_t*>(kernel::HostPtr(at)); }

}  // namespace

// 0x85A10: the row's input and its prompts', every frame
X86_EXTERN_FUNC(__imp__sub_00085A10);
X86_FUNC(sub_00085A10) {
    const uint32_t menu = ctx.ecx, pad = PausePad(), row = R32(menu + kPauseRow);
    if (g_quitting) return kernel::Return(ctx, 0, 0);
    const bool accept = !Byte(menu + 0x28) && (Pressed(pad, kA) || Pressed(pad, kStart));
    const bool asking = Byte(menu + kExitPrompt) || Byte(menu + kRestartPrompt);
    if (!asking) g_quit_prompt = false;
    if (g_quit_prompt && accept && Byte(R32(menu + kPrompt) + kPromptYes)) {
        Quit("pause menu");
        return kernel::Return(ctx, 0, 0);
    }
    __imp__sub_00085A10(ctx, base);
    if (asking) return;
    // around the end by way of QUIT. From it the game's own steps lead to its neighbours
    const uint32_t now = R32(menu + kPauseRow);
    if ((row == 0 && now == 3) || (row == 3 && now == 0)) W32(menu + kPauseRow, kQuitPlace);
    if (accept && row == kQuitPlace && now == kQuitPlace) {
        g_quit_prompt = true;
        Byte(menu + kExitPrompt) = 1;
        Byte(R32(menu + kPrompt) + kPromptYes) = 0;
    }
}

// 0xB0620 (string, x, y): draws a text
X86_EXTERN_FUNC(__imp__sub_000B0620);
X86_FUNC(sub_000B0620) {
    if (g_drawing.menu)
        for (uint32_t i = 0; i < kQuitPlace; i++)
            if (ctx.ecx == R32(g_drawing.menu + kRowTexts[i])) {
                W32(ctx.esp + 8, uint32_t(g_drawing.x[i]));
                if (i != g_drawing.selected) break;
                const X86Context before = ctx;
                Call(ctx, before.ecx, 0xB0BF0, {Bits(kOn.r), Bits(kOn.g), Bits(kOn.b), Bits(kOn.a * F32(g_drawing.menu + 0x30))});
                ctx = before;
                break;
            }
    __imp__sub_000B0620(ctx, base);
}

// 0x86520 draws the row, with the title and the buttons
X86_EXTERN_FUNC(__imp__sub_00086520);
X86_FUNC(sub_00086520) {
    const X86Context before = ctx;
    const uint32_t menu = ctx.ecx, exit = R32(menu + kRowTexts[3]);
    PauseRow row;
    row.selected = R32(menu + kPauseRow);
    int free = kRowRight - kRowLeft;
    for (uint32_t i = 0; i <= kQuitPlace; i++) {
        const char* name = i < kQuitPlace ? static_cast<char*>(kernel::HostPtr(R32(kRowNames[i] + 4 * uint32_t(Language())))) : "QUIT";
        row.width[i] = int(Width(ctx, R32(R32(menu + (i < kQuitPlace ? kRowTexts[i] : kRowTexts[3])) + kTextFont), name));
        free -= row.width[i];
    }
    for (int i = 0, x = kRowLeft; i <= int(kQuitPlace); i++) {
        row.x[i] = x;
        x += row.width[i] + free / int(kQuitPlace);
    }
    if (row.selected <= kQuitPlace) {
        // the game's four sizes come to this
        const int w = row.width[row.selected], all = 37 + w * 164 / 100;
        Call(ctx, R32(menu + 0x40), 0xEE340, {uint32_t(all), 30});
        Call(ctx, R32(menu + 0x40), 0xEE310, {uint32_t(row.x[row.selected] - (all - w) / 2), kRowGlowY});
    }
    ctx = before;
    row.menu = menu;
    g_drawing = row;
    W32(menu + kPauseRow, kNoPlace);  // the glow stays where it was put
    __imp__sub_00086520(ctx, base);
    W32(menu + kPauseRow, row.selected);
    g_drawing.menu = 0;
    const X86Context after = ctx;
    DrawString(ctx, exit, "QUIT", row.x[kQuitPlace], kRowTextY, row.selected == kQuitPlace ? kOn : kOff, F32(menu + 0x30), F32(exit + kTextScale));
    ctx = after;
}
