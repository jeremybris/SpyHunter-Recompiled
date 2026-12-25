// Hooks for spy.xbe, the 1983 arcade game.
#include "xdk/hle.h"
#include <cstdint>

// default.xbe's settings (src/game/hooks.cpp): read and written with the shared file, without effect here
bool g_spy_skip_intro = true;
bool g_spy_widescreen = true;
uint32_t g_spy_brightness = 100;
extern const bool kSpyClassic = true;
bool SpyWideFrame() { return false; }
void SpyApplyBrightness() {}
