// Hooks for default.xbe. A strong definition replaces the recompiled function at that address; [[hook]] entries of
// config/game.toml call functions defined here from the middle of one.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>

#include "cheats.h"
#include "gpu/shaders.h"
#include "gpu/state.h"
#include "xdk/hle.h"

bool SetHostGamma(const uint8_t* ramp);  // sdk/runtime/xdk/d3d8.cpp

// ---- Intro movies --------------------------------------------------------------------------------------------------
// 0x41080 shows the save notice and the legal screen, then plays M_LOGO, POVLOGO and INTRO one after another. The hook
// stands before the first of them; true goes on behind the last.
bool g_spy_skip_intro = true;  // settings.toml: skip_intro

bool SpySkipIntro(X86Context&, uint8_t*) {
    if (g_spy_skip_intro) LOGR("intro movies skipped (skip_intro in settings.toml)");
    return g_spy_skip_intro;
}

// The two still screens before them, for the same setting. Both only wait: 0x428B0, "autosave is enabled", runs after the
// saves were checked, sets its flag first and then lets three seconds pass (+0x58 bit 1: faded out, go on); 0x41080 shows
// the legal screen for four (+0x20: its number, 2 is behind the last). Screens that report or ask something stay.
void SpySkipSaveNotice(X86Context& ctx, uint8_t*) {
    if (g_spy_skip_intro) kernel::W32(ctx.esi + 0x58, kernel::R32(ctx.esi + 0x58) | 2);
}
void SpySkipLegal(X86Context& ctx, uint8_t*) {
    if (g_spy_skip_intro) *static_cast<uint8_t*>(kernel::HostPtr(ctx.esi + 0x20)) = 2;
}

// ---- Brightness ----------------------------------------------------------------------------------------------------
// The console's version is dark: it keeps the PlayStation 2's vertex colours, where 0x80 is full, and multiplies by them
// once instead of twice. That is how it looks on the console too, so 100 leaves it alone. Higher values lift the dark
// tones with the display's gamma ramp, which the game never sets; white stays white.
static void TestAgent();
uint32_t g_spy_brightness = 100;  // settings.toml: brightness, 100 to 200

void SpyApplyBrightness() {  // whenever the game reads the controllers
    static uint32_t applied = 100;
    TestAgent();
    SpyApplyCheats();
    uint32_t want = std::clamp(g_spy_brightness, 100u, 200u);
    if (want == applied) return;
    uint8_t ramp[768];
    for (int i = 0; i < 256; i++)
        ramp[i] = ramp[i + 256] = ramp[i + 512] = uint8_t(std::lround(255.0 * std::pow(i / 255.0, 100.0 / want)));
    if (SetHostGamma(ramp)) applied = want;
}

// ---- Widescreen ----------------------------------------------------------------------------------------------------
// The game only knows 4:3. In a mission the frame is shown at 16:9:
// - 0xB7670 (camera in ecx) works out a camera's projection, and the planes it leaves things out by, when the camera is
//   marked as changed. It gets a wider horizontal angle.
// - What lies on the picture is drawn with screen space vertices. It is drawn narrower, so the frame's stretch gives it
//   its shape back: the gauges toward the side they are at, which keeps them in the corners, everything else toward the
//   middle (Place), the rear view's picture with its frame. A draw over the whole width, a fade, stays as it is.
// - The rings around targets are where the game's wider camera has the target, and only their shape is narrowed.
// The menus, the loading screens and the movies are flat pictures for 4:3, and are shown at that.
bool g_spy_widescreen = true;  // settings.toml: widescreen

constexpr float kWider = (16.0f / 9.0f) / (4.0f / 3.0f);

// 0xD6C20 draws every mesh of a scene, and nothing of the menus and loading screens
static uint32_t g_meshes = 0;                 // the game's thread: meshes drawn since the last frame was shown
static std::atomic<bool> g_wide_frame{false};  // the frame being drawn is a scene shown at 16:9
static uint32_t FrameKind() {
    g_wide_frame = g_spy_widescreen && g_meshes;
    g_meshes = 0;
    return g_wide_frame;
}
extern uint32_t (*g_title_frame)();  // sdk/runtime/xdk/d3d8.cpp
static const bool g_title_frame_set = (g_title_frame = FrameKind, true);

bool SpyWideFrame() { return g_wide_frame; }  // any thread

static float F32(uint32_t at) {
    float v;
    std::memcpy(&v, kernel::HostPtr(at), 4);
    return v;
}
static void SetF32(uint32_t at, float v) { std::memcpy(kernel::HostPtr(at), &v, 4); }

X86_EXTERN_FUNC(__imp__sub_000B7670);
X86_FUNC(sub_000B7670) {
    constexpr uint32_t kFlags = 0x9E8, kAngleX = 0xA0C, kMode = 0xA1C, kLeft = 0xA20, kRight = 0xA24;  // the sides: 0 to 1
    constexpr uint32_t kChanged = 0x40, kPerspective = 0;
    constexpr double kHalfDegree = 3.14159265358979 / 360;
    static std::unordered_map<uint32_t, bool> wide_was;  // the game's thread only

    const uint32_t camera = ctx.ecx;
    if (kernel::R32(camera + kMode) != kPerspective) return __imp__sub_000B7670(ctx, base);
    // a camera for a part of the width, the rear view, keeps its angle: its part is narrowed instead (0x1048C0)
    const bool wide = g_spy_widescreen && F32(camera + kLeft) < 0.01f && F32(camera + kRight) > 0.99f;
    auto [was, fresh] = wide_was.try_emplace(camera, wide);
    if (!fresh && was->second != wide) kernel::W32(camera + kFlags, kernel::R32(camera + kFlags) | kChanged);
    was->second = wide;
    const float angle = F32(camera + kAngleX);
    if (wide) SetF32(camera + kAngleX, float(std::atan(std::tan(angle * kHalfDegree) * kWider) / kHalfDegree));
    __imp__sub_000B7670(ctx, base);
    if (wide) SetF32(camera + kAngleX, angle);
}

// 0x1048C0 (a setting on the stack) applies a setting of the device. Kind 3 is the part of the screen a camera draws to:
// left, right, top, bottom, the last pixel counted in. The rear view's is narrowed as the frame around it is.
X86_EXTERN_FUNC(__imp__sub_001048C0);
X86_FUNC(sub_001048C0) {
    constexpr uint32_t kScreenPart = 3;
    const uint32_t setting = kernel::R32(ctx.esp + 4);
    if (!g_wide_frame || !setting || kernel::R32(setting) != kScreenPart) return __imp__sub_001048C0(ctx, base);
    const uint32_t left = kernel::R32(setting + 4), right = kernel::R32(setting + 8);
    if (left >= right || right >= 640 || (left == 0 && right == 639)) return __imp__sub_001048C0(ctx, base);
    const auto narrowed = [](uint32_t x) { return uint32_t(std::lround(320 + (float(x) - 320) / kWider)); };
    kernel::W32(setting + 4, narrowed(left));
    kernel::W32(setting + 8, narrowed(right + 1) - 1);
    __imp__sub_001048C0(ctx, base);
    kernel::W32(setting + 4, left);
    kernel::W32(setting + 8, right);
}

// where a draw of the frame goes, State::title_frame
enum Place : uint32_t { kAsIs, kMiddle, kLeft, kRight, kEnds };

// the game's thread: which part of the HUD is being drawn. 0x3B250 calls them one after the other
static bool g_gauges = false, g_divider = false, g_rings = false;

static uint32_t PlaceDraw(uint32_t, float left, float right) {
    if (left <= 0.5f && right >= 639) return kAsIs;
    if (g_gauges) return left + right < 640 ? kLeft : kRight;
    return g_divider ? kEnds : kMiddle;
}
extern uint32_t (*g_title_draw)(uint32_t, float, float);  // sdk/runtime/xdk/d3d8.cpp
static const bool g_title_draw_set = (g_title_draw = PlaceDraw, true);

// 0x39610: the gauges, two groups at the top corners: time, weapons and damage, and speed or place, weapons and turbo.
// For one player they slide in from the sides
X86_EXTERN_FUNC(__imp__sub_00039610);
X86_FUNC(sub_00039610) {
    g_gauges = true;
    __imp__sub_00039610(ctx, base);
    g_gauges = false;
}
// 0x38C50: the line between two players' halves, with the time in its middle
X86_EXTERN_FUNC(__imp__sub_00038C50);
X86_FUNC(sub_00038C50) {
    g_divider = true;
    __imp__sub_00038C50(ctx, base);
    g_divider = false;
}
// these four move the rings, each toward the place of its target on the screen, through 0xEF350 (sprite in ecx, left, top)
#define SPY_RINGS(fn)                \
    X86_EXTERN_FUNC(__imp__##fn);    \
    X86_FUNC(fn) {                   \
        g_rings = true;              \
        __imp__##fn(ctx, base);      \
        g_rings = false;             \
    }
SPY_RINGS(sub_00038020)
SPY_RINGS(sub_00038590)
SPY_RINGS(sub_000384B0)
SPY_RINGS(sub_000386F0)
#undef SPY_RINGS

X86_EXTERN_FUNC(__imp__sub_000EF350);
X86_FUNC(sub_000EF350) {
    if (g_rings && g_wide_frame) {  // drawn as kMiddle: from here its middle goes back to where it is now
        const float half = float(int32_t(kernel::R32(ctx.ecx + 0x1C)) / 2), x = float(int32_t(kernel::R32(ctx.esp + 4)));
        kernel::W32(ctx.esp + 4, uint32_t(std::lround(320 + (x + half - 320) * kWider - half)));
    }
    __imp__sub_000EF350(ctx, base);
}

namespace {
struct FlatShapes : gpu::ShaderHooks {
    uint32_t VertexVariant(const gpu::State& s) const override {
        const bool screen_space = !(s.vs_handle & 1) && (s.vs_handle & 0xE) == 4;  // D3DFVF_XYZRHW
        return screen_space ? s.title_frame : 0;
    }
    std::string Vertex(std::string hlsl, uint32_t variant) const override {
        static const char* const kX[] = {"", "320 + (rhw.x - 320) * 0.75", "rhw.x * 0.75", "640 + (rhw.x - 640) * 0.75",
                                         "rhw.x < 1 || rhw.x > 639 ? rhw.x : 320 + (rhw.x - 320) * 0.75"};
        const std::string at = "    oPos = float4(rhw.xy,";
        size_t p = variant && variant <= kEnds ? hlsl.find(at) : std::string::npos;
        if (p != std::string::npos) hlsl.insert(p, std::string("    if (surf.x == 640) rhw.x = ") + kX[variant] + ";\n");
        return hlsl;
    }
} g_flat_shapes;
const bool g_flat_shapes_set = (gpu::g_shader_hooks = &g_flat_shapes, true);
}  // namespace

// ---- Fewer draws ---------------------------------------------------------------------------------------------------
// 0xD6C20 (mesh in ecx, later esi) draws a mesh one triangle strip at a time, 4 or 5 vertices each: 29,000 draws a frame
// in a mission. The hook stands before that loop and draws them together; true goes on behind it.
bool DrawStrips(const uint16_t* pairs, uint32_t strips, uint32_t base);  // sdk/runtime/xdk/d3d8.cpp

bool SpyDrawMesh(X86Context& ctx, uint8_t*) {
    static const bool off = std::getenv("SPY_NO_MERGE") != nullptr;  // to compare the pictures
    const uint32_t strips = kernel::R32(ctx.esi + 4) >> 16;
    g_meshes++;
    if (off || strips < 2) return false;
    return DrawStrips(static_cast<const uint16_t*>(kernel::HostPtr(kernel::R32(ctx.esi + 0x14))), strips, kernel::R32(ctx.esi + 0x18));
}

// 0xC4770 copies a piece of the screen to a texture made for it every frame, locks that one to read it, and frees it.
// Both the lock and the freeing waited for the GPU to finish everything before. Now one such texture of each size is
// kept, and the lock is D3DLOCK_NOOVERWRITE (0x20) in place of D3DLOCK_READONLY (0x80), for which the renderer hands
// over the last finished copy, a frame older.
static const bool g_wait_copy = std::getenv("SPY_NO_LATE") != nullptr;  // to compare
static std::unordered_map<uint32_t, uint32_t> g_copy_textures;            // height << 16 | width: texture. The game's thread

// at the call of CreateTexture(width, height, 1, 0, format, 0, out): true goes on behind it
bool SpyMakeScreenCopy(X86Context& ctx, uint8_t*) {
    auto kept = g_copy_textures.find(kernel::R32(ctx.esp + 4) << 16 | kernel::R32(ctx.esp));
    if (kept == g_copy_textures.end()) return false;
    kernel::W32(kept->second, kernel::R32(kept->second) + 1);  // a reference, which the game releases
    kernel::W32(kernel::R32(ctx.esp + 24), kept->second);
    ctx.esp += 28;
    ctx.eax = 0;
    return true;
}
// at 0xC4882, the copy made: the texture is still in the caller's hands through its surface
void SpyKeepScreenCopy(X86Context& ctx, uint8_t*) {
    const uint32_t surface = kernel::R32(ctx.esp + 0xC), texture = surface ? kernel::R32(surface + 0x14) : 0;
    if (g_wait_copy || !texture) return;
    const uint32_t size = kernel::R32(surface + 16);  // D3DPixelContainer::Size: width, height, less one, for linear ones
    const uint32_t key = (((size >> 12) & 0xFFF) + 1) << 16 | ((size & 0xFFF) + 1);
    if (!g_copy_textures.emplace(key, texture).second) return;
    kernel::W32(texture, kernel::R32(texture) + 1);  // ours, for good
    LOGR("screen copy: texture %08X kept, %ux%u", texture, key & 0xFFFF, key >> 16);
}
void SpyLockScreenCopy(X86Context& ctx, uint8_t*) {
    if (!g_wait_copy && kernel::R32(ctx.esp + 12) == 0x80) kernel::W32(ctx.esp + 12, 0x20);
}

// ---- For tests -----------------------------------------------------------------------------------------------------
// SPY_TEST_ALL_MISSIONS=1 marks every objective of every mission as done for the agent in use, to try the missions
// without playing up to them. The game saves that: for test slots only.
// [0x1F1368] + 0x34: the agent in use. Its record: +0xA the missions reached, +0x60 one byte for each,
// +0xAC + mission * 10 one byte for each objective, +0x142 how many are done (0x87BE6 counts them after a mission).
static void TestAgent() {
    static const bool on = std::getenv("SPY_TEST_ALL_MISSIONS") != nullptr;
    if (!on) return;
    const uint32_t menu = kernel::R32(0x1F1368), agent = menu ? kernel::R32(menu + 0x34) : 0;
    if (!agent) return;
    uint8_t* rec = static_cast<uint8_t*>(kernel::HostPtr(agent));
    if (rec[0x142] >= 65) return;
    for (uint32_t mission = 1; mission <= 14; mission++) std::memset(rec + 0xAC + mission * 10, 1, 7);
    std::memset(rec + 0x60, 1, 15);
    rec[0xA] = 14;
    rec[0x142] = 65;
    LOGR("test: every objective of the agent at %08X marked as done", agent);
}
extern const bool kSpyClassic = false;
