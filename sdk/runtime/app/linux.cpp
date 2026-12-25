// Linux host: the SDL window and its event loop, messages, the command line, crash logging. Stands in for main.cpp,
// splash.cpp, handover.cpp and system_info.cpp; the game is described by app::kGame.
#include <signal.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <future>
#include <mutex>
#include <string_view>
#include <thread>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <imgui.h>
#include <backends/imgui_impl_sdl3.h>

#include "app/app.h"
#include "app/panel.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "gpu/capture.h"
#include "image_symbols.h"
#include "kernel/kernel.h"
#include "xdk/sound_capture.h"

#include <windows.h>  // compat/linux: the key messages and codes

namespace app {

namespace {

SDL_Window* g_window = nullptr;
std::vector<std::string> g_args;
uint32_t g_apply_event = 0;  // user events: apply the display settings, show the window
uint32_t g_open_event = 0;
uint32_t g_cursor_event = 0;
std::string g_monitor;  // the monitor setting the window was last placed by
// read by the renderer's and the game's threads, written by the window thread
std::atomic<uint32_t> g_pixels_w{0}, g_pixels_h{0};
std::atomic<uint32_t> g_desktop_w{1280}, g_desktop_h{720};
std::atomic<uint32_t> g_refresh{0};
std::atomic<uintptr_t> g_display{0};
std::atomic<bool> g_active{true};  // the window has the keyboard, or never had it yet
std::atomic<bool> g_keys[256];     // by Windows code
std::atomic<bool> g_pads_changed{false};

// the monitors as SDL has them, read on the window thread for the others
struct Display {
    Monitor monitor;
    SDL_DisplayID id;
    std::vector<Mode> modes;
};
std::mutex g_displays_lock;
std::vector<Display> g_displays;

std::string Utf8(const wchar_t* text) {
    std::string out;
    for (; text && *text; text++) {
        uint32_t c = uint32_t(*text);
        if (c < 0x80) {
            out += char(c);
        } else if (c < 0x800) {
            out += char(0xC0 | (c >> 6));
            out += char(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += char(0xE0 | (c >> 12));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        } else {
            out += char(0xF0 | (c >> 18));
            out += char(0x80 | ((c >> 12) & 0x3F));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        }
    }
    return out;
}

// the window's display: its desktop size in pixels and refresh rate. Window thread
void ReadDisplay() {
    SDL_DisplayID display = g_window ? SDL_GetDisplayForWindow(g_window) : SDL_GetPrimaryDisplay();
    if (!display) display = SDL_GetPrimaryDisplay();
    g_display = display;
    if (const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(display)) {
        float density = mode->pixel_density > 0 ? mode->pixel_density : 1.0f;
        g_desktop_w = uint32_t(float(mode->w) * density + 0.5f);
        g_desktop_h = uint32_t(float(mode->h) * density + 0.5f);
    }
    const SDL_DisplayMode* current = SDL_GetCurrentDisplayMode(display);
    g_refresh = current && current->refresh_rate > 1 ? uint32_t(current->refresh_rate + 0.5f) : 0;
}

Mode Pixels(const SDL_DisplayMode& mode) {
    float density = mode.pixel_density > 0 ? mode.pixel_density : 1.0f;
    return {uint32_t(float(mode.w) * density + 0.5f), uint32_t(float(mode.h) * density + 0.5f)};
}

// every monitor and what it can show. Window thread
void ReadDisplays() {
    std::vector<Display> list;
    int count = 0;
    SDL_DisplayID primary = SDL_GetPrimaryDisplay();
    SDL_DisplayID* ids = SDL_GetDisplays(&count);
    for (int i = 0; ids && i < count; i++) {
        const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(ids[i]);
        if (!desktop) continue;
        const char* name = SDL_GetDisplayName(ids[i]);
        Display d{{name ? name : "", int(list.size()) + 1, Pixels(*desktop), ids[i] == primary}, ids[i], {}};
        // two of one make are told apart by their number
        for (const Display& other : list)
            if (other.monitor.device == d.monitor.device) {
                d.monitor.device += " " + std::to_string(d.monitor.number);
                break;
            }
        d.modes.push_back(d.monitor.desktop);
        int modes = 0;
        SDL_DisplayMode** all = SDL_GetFullscreenDisplayModes(ids[i], &modes);
        for (int m = 0; all && m < modes; m++) d.modes.push_back(Pixels(*all[m]));
        SDL_free(all);
        list.push_back(std::move(d));
    }
    SDL_free(ids);
    std::lock_guard lock(g_displays_lock);
    g_displays = std::move(list);
}

void ReadWindow() {
    int w = 0, h = 0;
    bool hidden = (SDL_GetWindowFlags(g_window) & SDL_WINDOW_MINIMIZED) != 0;
    if (!hidden) SDL_GetWindowSizeInPixels(g_window, &w, &h);
    g_pixels_w = uint32_t(std::max(w, 0));
    g_pixels_h = uint32_t(std::max(h, 0));
}

// local change (SpyHunter port): no mouse cursor over the game in either fullscreen mode, except for the settings panel.
// Window thread
void ShowRightCursor() {
    if (Get().display_mode != DisplayMode::Windowed && !panel::IsOpen()) SDL_HideCursor();
    else SDL_ShowCursor();
}

// window thread only
void ApplyNow() {
    std::string monitor;
    {
        std::lock_guard lock(UiLock());
        monitor = Get().monitor;
    }
    const Settings& s = Get();
    // only when the setting changed, so a window dragged to another monitor stays there
    bool placed = monitor != g_monitor;
    if (placed) {
        g_monitor = monitor;
        SDL_SetWindowFullscreen(g_window, false);
        SDL_SyncWindow(g_window);
        SDL_DisplayID to = SDL_DisplayID(reinterpret_cast<uintptr_t>(FindMonitor(monitor)));
        SDL_SetWindowPosition(g_window, SDL_WINDOWPOS_CENTERED_DISPLAY(to), SDL_WINDOWPOS_CENTERED_DISPLAY(to));
    }
    ReadDisplay();
    SDL_DisplayID display = SDL_DisplayID(g_display.load());
    if (s.display_mode == DisplayMode::Windowed) {
        SDL_SetWindowFullscreen(g_window, false);
        SDL_SetWindowBordered(g_window, true);
        Mode out = Output();
        float density = SDL_GetWindowPixelDensity(g_window);
        if (density <= 0) density = 1.0f;
        SDL_SetWindowSize(g_window, int(float(out.width) / density), int(float(out.height) / density));
        SDL_SetWindowPosition(g_window, SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED_DISPLAY(display));
    } else {
        // borderless is the desktop's mode; fullscreen with a resolution asks the display for that mode
        SDL_DisplayMode mode{};
        bool exclusive = s.display_mode == DisplayMode::Fullscreen && s.width && s.height &&
                         (s.width != g_desktop_w || s.height != g_desktop_h) &&
                         SDL_GetClosestFullscreenDisplayMode(display, int(s.width), int(s.height), 0.0f, true, &mode);
        SDL_SetWindowFullscreenMode(g_window, exclusive ? &mode : nullptr);
        SDL_SetWindowFullscreen(g_window, true);
    }
    SDL_SyncWindow(g_window);
    ReadWindow();
    ReadDisplay();
    ShowRightCursor();
}

// the Windows code of a key, by what the layout has on it; 0 for one nothing asks about
int WindowsKey(SDL_Keycode key) {
    if (key >= SDLK_A && key <= SDLK_Z) return int(key - SDLK_A) + 'A';
    if (key >= SDLK_0 && key <= SDLK_9) return int(key);
    switch (key) {
        case SDLK_BACKSPACE: return VK_BACK;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: return VK_RETURN;
        case SDLK_ESCAPE: return VK_ESCAPE;
        case SDLK_SPACE: return VK_SPACE;
        case SDLK_LEFT: return VK_LEFT;
        case SDLK_UP: return VK_UP;
        case SDLK_RIGHT: return VK_RIGHT;
        case SDLK_DOWN: return VK_DOWN;
        case SDLK_F3: return VK_F3;
        case SDLK_F4: return VK_F4;
        case SDLK_F10: return VK_F10;
    }
    return 0;
}

void ReleaseKeys() {
    for (auto& key : g_keys) key = false;
}

void DumpThreads() {
    // still set from the last F3: the title presents nothing, so no frame will take its state
    if (gpu::g_capture.exchange(true)) kernel::WriteState(gpu::CaptureFolder("hang_"));
    for (auto& t : kernel::Threads()) {
        if (!t->ctx) continue;
        LOGR("thread %X", t->id);
        kernel::LogGuestStack(*t->ctx, 32);
    }
}

// a key going down or up: to the game first, as a window message (the F10 panel), then the host's own
void OnKey(const SDL_KeyboardEvent& e) {
    int vk = WindowsKey(e.key);
    if (!vk) return;
    g_keys[vk] = e.down;
    intptr_t result = 0, lp = e.repeat ? 1 << 30 : 0;
    if (kGame.message && kGame.message(g_window, e.down ? WM_KEYDOWN : WM_KEYUP, uintptr_t(vk), lp, &result)) return;
    if (!e.down || e.repeat) return;
    if (vk == VK_F3) DumpThreads();
    if (vk == VK_F4 && dsound::g_toggle_capture) dsound::g_toggle_capture();
}

// a fault: the guest's registers and return addresses go to the log, then the system's own handling runs (a core
// dump where the system keeps them)
void OnCrash(int sig, siginfo_t* info, void*) {
    static std::atomic<bool> entered{false};
    if (!entered.exchange(true)) {
        kernel::Thread* t = kernel::Current();
        LOGE("signal %d (%s) at address %p", sig, strsignal(sig), info ? info->si_addr : nullptr);
        if (t && t->ctx) {
            uint64_t va = info ? uint64_t(reinterpret_cast<uintptr_t>(info->si_addr)) : 0;
            uint64_t g = uint64_t(reinterpret_cast<uintptr_t>(kernel::g_base));
            LOGE("  on guest thread %X, guest address %08llX", t->id, (unsigned long long)(va - g));
            kernel::LogGuestStack(*t->ctx, 256);
        }
        logx::Flush();
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

void PushEvent(uint32_t type, int code, void* data = nullptr) {
    SDL_Event e{};
    e.type = type;
    e.user.code = code;
    e.user.data1 = data;
    SDL_PushEvent(&e);
}

}  // namespace

std::filesystem::path ExeDir() {
    static const std::filesystem::path dir = [] {
        std::error_code ec;
        std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? std::filesystem::current_path() : exe.parent_path();
    }();
    return dir;
}

std::filesystem::path ArgPath(const std::wstring& given) {
    if (given.empty()) return {};
    std::error_code ec;
    return std::filesystem::absolute(given, ec);
}

namespace {

// empty when the game writes beside the executable
const std::filesystem::path& MovedData() {
    static const std::filesystem::path dir = [] {
        std::filesystem::path p = Arg(L"--data");
        if (p.empty())
            if (const char* env = std::getenv("RECOMPLAUNCHER_DATA"); env && *env) p = env;
        if (p.empty()) return p;
        std::error_code ec;
        std::filesystem::create_directories(p, ec);
        return std::filesystem::absolute(p, ec);
    }();
    return dir;
}

}  // namespace

bool DataMoved() { return !MovedData().empty(); }
std::filesystem::path DataDir() { return DataMoved() ? MovedData() : ExeDir(); }
std::filesystem::path CacheDir() { return DataMoved() ? MovedData() / "cache" : ExeDir(); }

std::vector<std::string> Arguments() { return g_args; }

std::wstring Arg(const wchar_t* name) {
    std::string key = Utf8(name);
    std::string value;
    for (size_t i = 0; i < g_args.size() && value.empty(); i++) {
        if (g_args[i] == key && i + 1 < g_args.size()) value = g_args[i + 1];
        else if (g_args[i].starts_with(key + "=")) value = g_args[i].substr(key.size() + 1);
    }
    return std::filesystem::path(value).wstring();
}

bool Flag(const wchar_t* name) { return std::find(g_args.begin(), g_args.end(), Utf8(name)) != g_args.end(); }

void Print(const std::wstring& line) {
    std::fputs((Utf8(line.c_str()) + "\n").c_str(), stdout);
    std::fflush(stdout);
}

void Tell(const wchar_t* text) {
    std::string utf8 = Utf8(text);
    std::fprintf(stderr, "%s\n", utf8.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, Utf8(kGame.short_title).c_str(), utf8.c_str(), nullptr);
}

bool Ask(const wchar_t* text) {
    std::string utf8 = Utf8(text), title = Utf8(kGame.short_title);
    const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "No"},
                                                {0, 1, "Yes"}};
    SDL_MessageBoxData box{SDL_MESSAGEBOX_WARNING, nullptr, title.c_str(), utf8.c_str(), 2, buttons, nullptr};
    int chosen = 0;
    if (!SDL_ShowMessageBox(&box, &chosen)) {
        std::fprintf(stderr, "%s\n(No way to ask: taken as No.)\n", utf8.c_str());
        return false;
    }
    return chosen == 1;
}

int Instance() {
    static const int n = std::clamp(std::atoi(Utf8(Arg(L"--instance").c_str()).c_str()), 0, 8);
    return n;
}

void* Window() { return g_window; }

std::recursive_mutex& UiLock() {
    static std::recursive_mutex m;
    return m;
}

void ApplyDisplay() { PushEvent(g_apply_event, 0); }
void RefreshCursor() { PushEvent(g_cursor_event, 0); }

void Quit() {
    SDL_Event e{};
    e.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&e);
}

void OpenGameWindow(bool apply) {
    std::promise<void> done;
    PushEvent(g_open_event, apply, &done);
    done.get_future().wait();
}

// no splash and no handover window here: a relaunch replaces the process, window and all
bool OpenSplash() { return false; }
void SplashFirstFrame() {}
void CloseSplash() {}
bool StartHandover() { return false; }
bool HandingOver() { return false; }
void FinishHandover() {}

Mode Desktop() { return {g_desktop_w, g_desktop_h}; }
uintptr_t MonitorId() { return g_display; }
Mode WindowPixels() { return {g_pixels_w, g_pixels_h}; }
bool WindowActive() { return g_active; }
bool KeyHeld(int vk) { return vk > 0 && vk < 256 && g_keys[vk]; }

std::vector<Monitor> Monitors() {
    std::vector<Monitor> list;
    std::lock_guard lock(g_displays_lock);
    for (const Display& d : g_displays) list.push_back(d.monitor);
    if (list.empty()) list.push_back({"", 1, Desktop(), true});
    return list;
}

// an SDL_DisplayID
void* FindMonitor(const std::string& device) {
    std::lock_guard lock(g_displays_lock);
    SDL_DisplayID found = 0;
    for (const Display& d : g_displays) {
        if (!device.empty() && d.monitor.device == device) return reinterpret_cast<void*>(uintptr_t(d.id));
        if (d.monitor.primary || !found) found = d.id;
    }
    return reinterpret_cast<void*>(uintptr_t(found));
}

std::vector<Mode> DisplayModes(const std::string& device) {
    std::lock_guard lock(g_displays_lock);
    for (const Display& d : g_displays)
        if (d.monitor.device == device) return d.modes;
    return {};
}

std::vector<const char*> VulkanInstanceExtensions() {
    uint32_t count = 0;
    const char* const* names = SDL_Vulkan_GetInstanceExtensions(&count);
    return names ? std::vector<const char*>(names, names + count) : std::vector<const char*>{};
}

bool CreateVulkanSurface(void* instance, void* surface_out) {
    if (SDL_Vulkan_CreateSurface(g_window, static_cast<VkInstance>(instance), nullptr, static_cast<VkSurfaceKHR*>(surface_out)))
        return true;
    LOGE("vulkan: no surface for the window: %s", SDL_GetError());
    return false;
}

void UiNewFrame() {
    // the controllers' events go to core/input.cpp: ImGui looks for one again when told of any
    if (g_pads_changed.exchange(false)) {
        SDL_Event e{};
        e.type = SDL_EVENT_GAMEPAD_ADDED;
        ImGui_ImplSDL3_ProcessEvent(&e);
    }
    ImGui_ImplSDL3_NewFrame();
}
void UiPadsChanged() { g_pads_changed = true; }

void Pace(uint32_t blanks) {
    using clock = std::chrono::steady_clock;
    static clock::time_point next = clock::now();
    uint32_t cap = Get().fps_cap;
    if (cap == kFpsCapRefresh) cap = g_refresh;
    auto now = clock::now();
    // local change (MX Unleashed port): a title that asks for 30 or 20 frames a second steps its world by that
    if (blanks > 1 && (!cap || cap > 60 / blanks)) cap = 60 / blanks;
    if (!cap) {
        next = now;
        return;
    }
    auto period = std::chrono::nanoseconds(1000000000ull / cap);
    next += period;
    if (next < now - period) next = now;
    while (clock::now() + std::chrono::milliseconds(2) < next) std::this_thread::sleep_for(std::chrono::microseconds(500));
    while (clock::now() < next) std::this_thread::yield();
}

void LogSystem() {
    std::string os = "Linux", cpu = "unknown";
    std::ifstream release("/etc/os-release");
    for (std::string line; std::getline(release, line);)
        if (line.starts_with("PRETTY_NAME=")) {
            os = line.substr(12);
            std::erase(os, '"');
        }
    std::ifstream info("/proc/cpuinfo");
    for (std::string line; std::getline(info, line);)
        if (line.starts_with("model name")) {
            cpu = line.substr(line.find(':') + 2);
            break;
        }
    utsname kernel_info{};
    uname(&kernel_info);
    uint64_t memory = uint64_t(sysconf(_SC_PHYS_PAGES)) * uint64_t(sysconf(_SC_PAGESIZE));
    std::time_t now = std::time(nullptr);
    char date[32] = {};
    std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    LOGR("%s (%s), %s", Utf8(kGame.title).c_str(), IMAGE_XBE, date);
    LOGR("Path: %s", ExeDir().c_str());
    LOGR("System: %s, kernel %s", os.c_str(), kernel_info.release);
    LOGR("CPU: %s, %u threads; memory %.1f GB", cpu.c_str(), std::thread::hardware_concurrency(),
         double(memory) / double(1ull << 30));
    LogSettings();
}

}  // namespace app

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) app::g_args.push_back(argv[i]);
    struct sigaction crash {};
    crash.sa_sigaction = app::OnCrash;
    crash.sa_flags = SA_SIGINFO | SA_NODEFER;
    for (int sig : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) sigaction(sig, &crash, nullptr);
    signal(SIGPIPE, SIG_IGN);

    bool prepare = app::Flag(L"--prepare");
    // the log goes to its file alone: a launcher reads what the setup step prints
    if (prepare) (void)!std::freopen("/dev/null", "w", stderr);
    // one log a session: a relaunch into another image carries on its predecessor's
    bool relaunched = std::find(app::g_args.begin(), app::g_args.end(), "--relaunched") != app::g_args.end();
    std::string log = app::kGame.log;
    if (app::Instance() > 1) log += "-" + std::to_string(app::Instance());
    logx::Init((app::DataDir() / "logs").string(), log, relaunched);
    app::Load();
    if (app::kGame.init) app::kGame.init();
    if (relaunched && !logx::kVerbose) LOGR("Relaunched: %s", IMAGE_XBE);
    else app::LogSystem();

    app::GameFiles game;
    // 2 tells a launcher that named the copy it was the wrong one
    if (!app::FindGame(game)) return prepare || app::Arg(L"--game").empty() ? 1 : 2;
    if (prepare) {
        bool ok = app::PrepareGameCodeQuiet(game);
        logx::Flush();
        return ok ? 0 : 1;
    }
    if (!app::PrepareGameCode(game)) return 1;

    SDL_SetAppMetadata(app::Utf8(app::kGame.title).c_str(), nullptr, nullptr);
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        LOGE("SDL could not open the display: %s", SDL_GetError());
        std::fprintf(stderr, "No display to open the game's window on: %s\n", SDL_GetError());
        return 1;
    }
    app::g_apply_event = SDL_RegisterEvents(3);
    app::g_open_event = app::g_apply_event + 1;
    app::g_cursor_event = app::g_apply_event + 2;
    app::ReadDisplays();
    std::string title = app::Utf8(app::kGame.title);
    if (app::Instance()) title += " [" + std::to_string(app::Instance()) + "]";
    SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE;
    app::g_window = SDL_CreateWindow(title.c_str(), 1280, 720, flags);
    if (!app::g_window) {
        LOGE("no window: %s", SDL_GetError());
        app::Tell(L"The game's window could not be opened. It needs a graphics driver with Vulkan.");
        return 1;
    }
    app::ApplyNow();
    SDL_ShowWindow(app::g_window);
    SDL_SyncWindow(app::g_window);
    app::ReadWindow();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    // the frame is started on the renderer's thread, where the cursor must not be touched
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NoMouseCursorChange;
    ImGui_ImplSDL3_InitForVulkan(app::g_window);

    input::Init();
    if (app::kGame.window) app::kGame.window(app::g_window);
    std::string hdd = app::Instance() > 1 ? "hdd" + std::to_string(app::Instance()) : "hdd";
    if (!kernel::Boot(std::move(game.xbe), IMAGE_XBE, game.dir.string(), (app::DataDir() / hdd).string())) {
        app::Tell(L"The game failed to start, see the log in the logs folder.");
        return 1;
    }

    // every event but the controllers', which core/input.cpp takes on the game's threads
    bool focused = false;  // it once had the keyboard
    for (bool running = true; running;) {
        SDL_Event e;
        if (!SDL_WaitEventTimeout(nullptr, 100)) continue;
        while (running && (SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_JOYSTICK_AXIS_MOTION - 1) == 1 ||
                           SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FINGER_DOWN, SDL_EVENT_LAST) == 1)) {
            {
                std::lock_guard lock(app::UiLock());
                if (ImGui::GetCurrentContext()) ImGui_ImplSDL3_ProcessEvent(&e);
            }
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            } else if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) {
                app::OnKey(e.key);
            } else if (e.type == app::g_cursor_event) {
                app::ShowRightCursor();
            } else if (e.type == app::g_apply_event) {
                app::ApplyNow();
            } else if (e.type == app::g_open_event) {
                if (e.user.code) app::ApplyNow();
                SDL_ShowWindow(app::g_window);
                SDL_RaiseWindow(app::g_window);
                static_cast<std::promise<void>*>(e.user.data1)->set_value();
            } else if (e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST) {
                app::ReadWindow();
                if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) focused = app::g_active = true;
                if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) app::ReleaseKeys();
                // a desktop that never gave the window the keyboard does not pause the game
                if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || e.type == SDL_EVENT_WINDOW_MINIMIZED) app::g_active = !focused;
                if (e.type == SDL_EVENT_WINDOW_RESTORED && (SDL_GetWindowFlags(app::g_window) & SDL_WINDOW_INPUT_FOCUS))
                    app::g_active = true;
                if (e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED) app::ReadDisplay();
            } else if (e.type >= SDL_EVENT_DISPLAY_FIRST && e.type <= SDL_EVENT_DISPLAY_LAST) {
                app::ReadDisplays();
                app::ReadDisplay();
            }
        }
    }
    if (dsound::g_capture) dsound::g_toggle_capture();
    logx::Flush();
    kernel::Shutdown(0);
}
