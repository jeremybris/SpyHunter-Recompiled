// The cheat codes, which the game takes as a new agent's name (0x6D460; GDOG57 as an agent's name, 0x6E440).
//
// Most of them set a bit of 0x1F131C, which the movie player (0x5AE10) and the cheat grid (0x5B890, 0x5B900) look at when
// they are opened. The game forgets the bits whenever its agents page is opened (0x6D300) and never saves them, so the
// port keeps the switches in its settings file, all off at first, and sets the bits again. A code that is typed still
// works, and shows here as on until the game forgets it or it is switched off.
#include "cheats.h"

#include <cstring>
#include <iterator>

#include "app/app.h"

extern bool g_spy_cheats[6];  // src/common/game_info.cpp: settings.toml, in the order of kCheats

namespace {

using kernel::CallGuest;
using kernel::R32;
using kernel::W32;

constexpr uint32_t kUnlocked = 0x1F131C;     // a byte
constexpr uint32_t kAllMissions = 0x1F1340;  // a byte: every mission can be chosen
constexpr uint8_t kEverything = 0x20;

struct Cheat {
    const char* label;
    uint8_t bit;
};
constexpr Cheat kCheats[] = {
    {"EVERYTHING UNLOCKED", kEverything},    // GDOG57
    {"EARLY TEST ANIMATIC", 0x04},           // WOODY
    {"MAKING OF SPY HUNTER", 0x10},          // MAKING
    {"SALIVA: SPY HUNTER THEME", 0x01},      // GUNN
    {"SALIVA: YOUR DISEASE", 0x02},          // SALIVA
    {"SPYHUNTER CONCEPT ART", 0x08},         // SHAWN
};
constexpr int kSwitches = int(std::size(kCheats));
constexpr int kArcade = kSwitches;  // OGSPY, the last row: starts the other program, so it is never on for long
static_assert(kArcade + 1 == cheats::kCount);

uint8_t& Byte(uint32_t at) { return *static_cast<uint8_t*>(kernel::HostPtr(at)); }

// What was switched on in the cheat grid stays on in missions, also when the grid no longer offers it. Switches off
// whatever the agent has not unlocked by playing
void ResetCheatGrid(X86Context& ctx) {
    constexpr uint32_t kGrid = 0x1B1A48, kGridCount = 0x1B1B88, kEntrySize = 0x14, kNumber = 0xC;
    constexpr uint32_t kHud = 0x1F1320, kFlags = 0x1F1324;  // the HUD's colour, 1 or 2; a bit for each other one
    struct Entry {
        uint32_t number, hud, flag;
    };
    constexpr Entry kEntries[] = {{0x2, 1, 0},     {0x7, 2, 0},     {0x4, 0, 0x01}, {0x6, 0, 0x02},  {0x8, 0, 0x04},   {0xA, 0, 0x08},
                                  {0xB, 0, 0x10},  {0xC, 0, 0x20},  {0xE, 0, 0x40}, {0x64, 0, 0x80}, {0x65, 0, 0x100}};
    for (uint32_t i = 0; i < R32(kGridCount); i++) {
        const uint32_t at = kGrid + i * kEntrySize;
        for (const Entry& e : kEntries) {
            if (e.number != R32(at + kNumber) || (CallGuest(ctx, 0x5B900, {at}) & 0xFF)) continue;
            if (e.hud && R32(kHud) == e.hud) W32(kHud, 0);
            W32(kFlags, R32(kFlags) & ~e.flag);
        }
    }
}

void StartArcade(X86Context& ctx) {
    static const uint32_t code = [] {
        const uint32_t at = mem::AllocSystem(16);
        std::memcpy(kernel::HostPtr(at), "OGSPY", 6);
        return at;
    }();
    LOGR("cheats: starting the 1983 game");
    const uint32_t esi = ctx.esi;
    ctx.esi = code;  // 0x6D460 takes the name there
    CallGuest(ctx, 0x6D460, {});
    ctx.esi = esi;
}

}  // namespace

const char* cheats::Label(int row) { return row == kArcade ? "1983 SPY HUNTER ARCADE GAME" : kCheats[row].label; }

bool cheats::IsOn(int row) { return row != kArcade && (g_spy_cheats[row] || (Byte(kUnlocked) & kCheats[row].bit)); }

void cheats::Switch(X86Context& ctx, int row) {
    if (row == kArcade) return StartArcade(ctx);
    const Cheat& cheat = kCheats[row];
    const bool on = !IsOn(row);
    g_spy_cheats[row] = on;
    if (on) {
        SpyApplyCheats();
    } else {
        Byte(kUnlocked) &= uint8_t(~cheat.bit);
        if (cheat.bit == kEverything) {
            Byte(kAllMissions) = 0;
            ResetCheatGrid(ctx);
        }
    }
    LOGR("cheats: %s is now %s", cheat.label, on ? "on" : "off");
    app::Save();
}

// whenever the game reads the controllers: the game has forgotten them after its agents page
void SpyApplyCheats() {
    for (int i = 0; i < kSwitches; i++)
        if (g_spy_cheats[i]) {
            Byte(kUnlocked) |= kCheats[i].bit;
            if (kCheats[i].bit == kEverything) Byte(kAllMissions) = 1;
        }
}
