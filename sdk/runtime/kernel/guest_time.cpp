// The guest's clocks: the time stamp counter, the performance counter, the interrupt time and the tick count run from
// one steady count, which a focus pause holds still
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>

#include "kernel/kernel.h"

namespace kernel {

namespace {

std::atomic<uint32_t> g_version{0};  // odd while a hold starts or ends
std::atomic<int64_t> g_held_at{-1};  // the guest time a hold stopped at, -1 running
std::atomic<int64_t> g_held_total{0};
std::mutex g_hold_lock;

// local change (SpyHunter port): for tests, XBE_SLOW=<seconds>,<scale>: from then on the guest's clocks run at that
// share of real time, so a game drawn at 4 frames a second by a software renderer sees the times of one at 60
struct Slow {
    int64_t from = -1;
    double scale = 1;
};
const Slow& SlowSetting() {
    static const Slow slow = [] {
        Slow s;
        double from = 0, scale = 1;
        const char* v = std::getenv("XBE_SLOW");
        if (v && std::sscanf(v, "%lf,%lf", &from, &scale) == 2 && scale > 0) s = {int64_t(from * 1e9), scale};
        return s;
    }();
    return slow;
}

int64_t RealNs() {
    using namespace std::chrono;
    static const auto start = steady_clock::now();
    return duration_cast<nanoseconds>(steady_clock::now() - start).count();
}

int64_t SteadyNs() {
    const Slow& s = SlowSetting();
    int64_t ns = RealNs();
    return s.from < 0 || ns <= s.from ? ns : s.from + int64_t(double(ns - s.from) * s.scale);
}

}  // namespace

double GuestTimeScale() {
    const Slow& s = SlowSetting();
    return s.from < 0 || RealNs() <= s.from ? 1 : s.scale;
}

int64_t GuestNs() {
    for (;;) {
        uint32_t version = g_version;
        int64_t held = g_held_at;
        int64_t ns = held >= 0 ? held : SteadyNs() - g_held_total;
        if (!(version & 1) && version == g_version) return ns;
    }
}

void HoldGuestTime(bool held) {
    std::lock_guard<std::mutex> lock(g_hold_lock);
    if (held == (g_held_at >= 0)) return;
    g_version++;
    int64_t now = SteadyNs();
    if (held) {
        g_held_at = now - g_held_total;
    } else {
        g_held_total = now - g_held_at;
        g_held_at = -1;
    }
    g_version++;
}

}  // namespace kernel
