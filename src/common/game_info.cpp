#include <string>

#include "app/app.h"
#include "app/panel.h"

void SpyPadInput(int port, input::Pad& pad);  // pad_input.cpp

// src/game/hooks.cpp. SpyHunterClassic has them too (src/classic/hooks.cpp), to keep what the shared settings file says
extern bool g_spy_skip_intro;
extern bool g_spy_widescreen;
extern uint32_t g_spy_brightness;
extern const bool kSpyClassic;
// the rows of the game's Cheats page (src/game/cheats.cpp)
bool g_spy_cheats[6];
bool SpyWideFrame();

// rows of the F10 panel
static void Toggle(const char* label, bool& flag) {
    if (!app::panel::OptionRow(label, flag ? "ON" : "OFF")) return;
    flag = !flag;
    app::Save();
}
static void Brightness() {
    int step = app::panel::OptionRow("BRIGHTNESS", (std::to_string(g_spy_brightness) + "%").c_str());
    if (!step) return;
    g_spy_brightness = uint32_t(app::panel::StepRange(int(g_spy_brightness), 100, 200, 10, step));
    app::Save();
}
static void SpyInit() {
    if (kSpyClassic) return;
    app::panel::AddRows({"DISPLAY MODE",
                         [] {
                             Toggle("WIDESCREEN", g_spy_widescreen);
                             Brightness();
                         },
                         [] {
                             g_spy_widescreen = true;
                             g_spy_brightness = 100;
                         }});
    app::panel::AddRows({"PAUSE ON FOCUS LOSS", [] { Toggle("SKIP INTRO VIDEOS", g_spy_skip_intro); },
                         [] { g_spy_skip_intro = true; }});
}

// The shape of the frame just now, on every monitor: bars fill the rest
static float SpyFrameAspect() { return SpyWideFrame() ? 16.0f / 9.0f : 4.0f / 3.0f; }

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"SpyHunter",               // window and splash
    .short_title = L"SpyHunter",       // message boxes
    .name = L"SpyHunter",                      // window classes, crash dumps, handover event
    .log = "spyhunter",                        // log file prefix
    .settings = "settings.toml",          // settings file beside the exe
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xbe with its folders beside it.",
    .images = {{"default.xbe", "SpyHunter"}, {"spy.xbe", "SpyHunterClassic"}},  // each recompiled xbe and its exe, for title launches
    .options = {{"skip_intro", &g_spy_skip_intro, nullptr}, {"widescreen", &g_spy_widescreen, nullptr}, {"brightness", nullptr, &g_spy_brightness},
                {"cheat_unlock_all", &g_spy_cheats[0], nullptr}, {"cheat_animatic", &g_spy_cheats[1], nullptr}, {"cheat_making_of", &g_spy_cheats[2], nullptr},
                {"cheat_saliva_theme", &g_spy_cheats[3], nullptr}, {"cheat_saliva_disease", &g_spy_cheats[4], nullptr}, {"cheat_concept_art", &g_spy_cheats[5], nullptr}},  // game settings kept in the settings file
    .load = nullptr,                      // reads more from the settings file's toml::table
    .save = nullptr,                      // writes more into it
    .init = SpyInit,                      // after the settings load, before the window and boot
    .loaded = nullptr,                    // image in memory, before its entry point runs
    .window = nullptr,                    // the game window is up
    .message = app::panel::Message,       // window messages first; true takes one
    .ui = app::panel::Draw,               // ImGui drawing each frame, the settings panel on F10
    .pad = SpyPadInput,                    // keyboard as port 0, scripted pad (pad_input.cpp)
    .frame_aspect = SpyFrameAspect,
    .rumble = nullptr,                    // changes a rumble before it is set
};
