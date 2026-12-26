// The game's cheat codes as switches: the rows of the Cheats page (recomp_menu.cpp)
#pragma once
#include "xdk/hle.h"

namespace cheats {

constexpr int kCount = 7;
const char* Label(int row);
bool IsOn(int row);
void Switch(X86Context& ctx, int row);  // from the game's thread, in a call of the game's

}  // namespace cheats

void SpyApplyCheats();
