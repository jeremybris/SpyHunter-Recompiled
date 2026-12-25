// Pause on focus loss: the title's thread waits while the window is in the background or minimized, its sound and
// clocks stopped with it
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifdef _WIN32
#include <windows.h>
#else
#include <chrono>
#include <thread>
#endif

#include "app/app.h"
#include "audio/audio.h"
#include "kernel/kernel.h"

namespace xnet {
bool InSession();  // xdk/xnet.cpp
}  // namespace xnet

namespace app {

namespace {

constexpr uint32_t kPollMs = 20;

bool ShouldPause() {
    // the other consoles in a network game would time out
    if (!Get().pause_on_focus_loss || xnet::InSession()) return false;
#ifndef _WIN32
    return !WindowActive();
#else
    // a window still hidden is opened by this same thread
    HWND hwnd = static_cast<HWND>(Window());
    if (!hwnd || !IsWindowVisible(hwnd)) return false;
    return GetForegroundWindow() != hwnd || IsIconic(hwnd);
#endif
}

}  // namespace

void WaitForFocus() {
    if (!ShouldPause()) return;
    audio::SetPaused(true);
    kernel::HoldGuestTime(true);
#ifdef _WIN32
    while (ShouldPause()) Sleep(kPollMs);
#else
    while (ShouldPause()) std::this_thread::sleep_for(std::chrono::milliseconds(kPollMs));
#endif
    kernel::HoldGuestTime(false);
    audio::SetPaused(false);
}

}  // namespace app
