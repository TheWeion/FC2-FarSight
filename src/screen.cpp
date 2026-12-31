#include "screen.h"

#include "engine.h"
#include "goggles.h"
#include "heat.h"
#include "scope_frame.h"
#include "scope_rules.h"
#include "shaders/light_blur_ps.h"
#include "shaders/light_eyepiece_ps.h"
#include "shaders/light_halo_ps.h"
#include "shaders/light_meter_ps.h"
#include "shaders/light_ps.h"
#include "shaders/nvg_tube_ps.h"
#include "shaders/picker_atlas.h"
#include "shaders/picker_plate_ps.h"
#include "shaders/picker_ps.h"
#include "shaders/reticle_ps.h"
#include "shaders/sight_lens_ps.h"
#include "shaders/sight_ps.h"
#include "shaders/thermal_core_ps.h"
#include "shaders/thermal_fusion_ps.h"
#include "shaders/thermal_glass_ps.h"
#include "shaders/thermal_screen_ps.h"

#include <d3d9.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <mutex>
#include <numbers>
#include <random>
#include <utility>
#include <vector>

namespace {
    using namespace NightVision;
    using Screen::Look;

    // The engine's own Direct3D device class: EndScene, found by its body past the bytes other plugins'
    // hooks overwrite, and Reset, both taking only `this`. It holds the game's device.
    using EndSceneFn = HRESULT(__fastcall*)(void* self, void* unused);
    using ResetFn = bool(__fastcall*)(void* self, void* unused);
    FCSE::Relocation<EndSceneFn> g_endScene{
        FCSE::Pattern("?? ?? ?? ?? ?? ?? ?? 8B 41 38 8B 08 8B 91 A8 00 00 00 50 FF D2 C3")};
    FCSE::Relocation<ResetFn> g_reset{FCSE::Uplay(0x00422630)};
    constexpr ptrdiff_t kDevice = 0x38;
    EndSceneFn g_originalEndScene = nullptr;
    ResetFn g_originalReset = nullptr;

    // The game's own colour over its finished picture, black as he blacks out and again until he opens his eyes. The thermal picture has
    // nothing of that, and a tube makes the best of what is left. How it is drawn is kept by a number: its colour, how it goes on, and
    // its texture, as a tunnel's, which leaves a way to see and is not meant here.
    using MaskFn = bool(__fastcall*)(void* self, void* unused, void* pass, const uint8_t* settings, void* source, void* spare);
    using SettingsFn = const uint8_t*(__fastcall*)(void* all, void* unused, const void* number);
    FCSE::Relocation<MaskFn> g_mask{FCSE::Uplay(0x003DEBC0)};
    FCSE::Relocation<SettingsFn> g_settings{FCSE::Uplay(0x00449550)};
    FCSE::Relocation<void*> g_allSettings{FCSE::Uplay(0x00F97C00)};
    constexpr ptrdiff_t kNumber = 0x08, kMaskColour = 0x20, kMaskBlend = 0x48, kMaskTexture = 0x50;
    constexpr uint32_t kCovers = 1, kMultiplies = 4;
    MaskFn g_originalMask = nullptr;
    std::atomic<float> g_masked = -1.0f; // how much of the picture that takes away, once it is drawn; below 0 until then
    float g_closed = 0.0f;               // his eyes, as the last frames had it
    int g_closedFor = 0;                 // frames since it was drawn

    bool __fastcall MaskDetour(void* self, void* unused, void* pass, const uint8_t* settings, void* source, void* spare) {
        const uint8_t* mask = g_settings(g_allSettings.get(), nullptr, settings + kNumber);
        const uint32_t blend = Field<uint32_t>(mask, kMaskBlend);
        if ((blend == kCovers || blend == kMultiplies) && Field<const void*>(mask, kMaskTexture) == nullptr) {
            const auto* colour = &Field<float>(mask, kMaskColour);
            g_masked = std::clamp(colour[3] * (1.0f - *std::max_element(colour, colour + 3)), 0.0f, 1.0f);
        }
        return g_originalMask(self, unused, pass, settings, source, spare);
    }

    // Between the game's thread and the render thread.
    std::mutex g_lock;
    Look g_look;

    // What wearing each pair is like beyond its Spec.
    struct Wear {
        float past;  // light seen round the housing: none through a face mask, a trace elsewhere. Beside a monocular the other
                     // eye sees all of the world, but on one screen that would make the housing next to nothing
        float reach; // how far the housing goes, in the picture's radii
        float warm;  // seconds until the tube is at its full voltage
        float fade;  // seconds its glow takes to die
    };
    constexpr std::array<Wear, kDevices> kWear = {{
        {0.0f, 1.42f, 1.5f, 0.80f},
        {0.0f, 1.50f, 0.6f, 0.18f},
        {0.002f, 1.30f, 0.25f, 0.05f},
        {0.003f, 1.16f, 0.2f, 0.04f},
        {0.003f, 1.40f, 0.0f, 0.03f},
        {0.003f, 1.30f, 0.0f, 0.03f},
        {0.003f, 1.24f, 0.2f, 0.04f},
    }};

    // And what a flashlight by night does to a tube: how bright its beam still is, where 0.26 is right for a night and 1 burns out; how well
    // gating keeps what there is to see in it; how much sharpness the tube loses, in its own blur; and how much its plate's honeycomb shows.
    struct Strong {
        float held, gated, soft, comb;
        bool surges = false; // brightens and drops again, over and over
    };
    constexpr std::array<Strong, kDevices> kStrong = {{{2.2f, 0, 0, 0}, {0.55f, 0, 2.5f, 0.12f}, {0.26f, 0.25f, 1.5f, 0.12f}, {0.2f, 1.2f, 0, 0.06f}, {}, {}, {0.2f, 1.2f, 0, 0.06f}}};
    // The module's tube and the NATO sight's are gated too.
    constexpr Strong StrongOf(Module module) { return IsSoviet(module) ? Strong{0.35f, 0, 1.5f, 0.12f, true} : kStrong[static_cast<size_t>(Device::Gen3Dual)]; }

    // The constants every shader shares, by register.
    using Float4 = std::array<float, 4>;
    struct Constants {
        Float4 screen;   // width over height, one pixel in heights
        Float4 centre;   // the housing's middle in heights from the screen's, half the tubes' spacing, radius
        Float4 tube;     // highest gain, scintillation, bloom, blemish
        Float4 optics;   // blur in heights, distortion, falloff to the edge, afterglow
        Float4 power;    // brightness, blur while it focuses, magnification, grain
        Float4 phosphor; // and how bright all is by day, where 0.26 is right
        Float4 random;
        Float4 eye;      // the tilt's squash, the rim's softness, light past the housing, 1 for a housing
        Float4 box;      // half the picture in radii, blur of what is past the housing, the housing's reach
        Float4 core;     // the thermal core's pixels, its noise, its drift
        Float4 palette;
        Float4 area;     // the thermal picture's top left and size on the screen
        Float4 adapt;    // the meter's shares up and down, 1 to start afresh, the brightest light counted
        Float4 stage;    // each shader's own
        Float4 middle;   // the picture's middle in heights from the screen's, and its radius
        Float4 lens;     // a scope's with a module's picture in it, seen through the goggles: its middle likewise, its radius
        Float4 slow;     // how far into bullet time, and the pulse as it starts
        Float4 work;     // where the hand is at the button or knob, in heights from the middle; how much is seen there, and how far round it
        Float4 torch;    // the sharpness a tube loses to the flashlight, the honeycomb, the light that is wholly too much, gating
    } g_constants;

    // The render thread's, made on first use and let go as the device resets.
    IDirect3DStateBlock9* g_state = nullptr;
    enum Shader { kLight, kBlur, kMeter, kHalo, kTube, kEyepiece, kCore, kThermal, kFusion, kPlate, kPicker, kReticle, kSight, kSightLens, kGlass, kShaders };
    IDirect3DPixelShader9* g_shaders[kShaders] = {};
    IDirect3DTexture9* g_noise = nullptr;
    IDirect3DTexture9* g_pattern = nullptr;
    IDirect3DTexture9* g_wear = nullptr;
    IDirect3DTexture9* g_atlas = nullptr;
    IDirect3DSurface9* g_read = nullptr;
    struct Target {
        IDirect3DTexture9* texture = nullptr;
        UINT width = 0, height = 0;
    };
    // The game's picture, its light at a quarter, and that blurred.
    Target g_scene, g_light, g_blurs[2], g_halo;
    // A sight's marks, caught on their way to the frame, and whether there are any this frame.
    Target g_marks;
    bool g_marked = false;
    // The sight's screen this frame, null for none.
    const Scope::Window* g_window = nullptr;
    Module g_onGun = Module::None;
    // Set when the device refuses one of them, so it is not asked every frame.
    bool g_refused = false;

    // What Bullet Time draws over the finished frame, which goggles would hide: its tint, seen through them instead, and its
    // gauge, which goes on after them.
    struct Quad {
        IDirect3DPixelShader9* shader;
        Float4 constant;
        float corners[4][6];
    };
    std::vector<Quad> g_gauge;
    Float4 g_slow = {};
    float g_covered = 0.0f; // how far down they are while it draws

    // The render thread's too: what carries over from frame to frame.
    struct Carried {
        bool fresh = true; // nothing yet to ease from
        bool known = false; // whether the core's last frame was the world's heat, and no guess
        float glow = 0.0f;   // the picture's brightness
        float lens = 0.0f;   // seconds through the scope's module
        float coreAt = -1.0f; // when the thermal core gave its last frame
        float light = 0.0f;  // the scene's
        uint32_t frame = 0;
        int picture = 0, lightMeter = 0, heatMeter = 0; // which of the two is the newest
    };
    // One device's own, as the goggles are looked through at a scope whose module has a picture too: what it shows, now and
    // last frame; its thermal core's frame, and what that has of a scope's glass; and one pixel each of light and of heat, now and before.
    struct Eye {
        Target pictures[2], core, glass, lightMeters[2], heatMeters[2];
        Carried carried;
    } g_goggles, g_module, g_sight;
    Eye* g_eye = &g_goggles; // the one being drawn
    float g_seconds = 0.0f;
    Screen::Lens g_lens; // this frame's
    float g_torch = 0.0f;
    float g_picker = 0.0f; // its opacity

    template <class T>
    void Release(T*& object) {
        if (object != nullptr) {
            object->Release();
            object = nullptr;
        }
    }

    void DropGauge() {
        for (Quad& quad : g_gauge) {
            Release(quad.shader);
        }
        g_gauge.clear();
    }

    void ReleaseAll() {
        DropGauge();
        Release(g_state);
        for (IDirect3DPixelShader9*& shader : g_shaders) {
            Release(shader);
        }
        Release(g_noise);
        Release(g_pattern);
        Release(g_wear);
        Release(g_atlas);
        Release(g_read);
        for (Target* target : {&g_scene, &g_light, &g_blurs[0], &g_blurs[1], &g_halo, &g_marks}) {
            Release(target->texture);
            *target = {};
        }
        for (Eye* eye : {&g_goggles, &g_module, &g_sight}) {
            for (Target* target : {&eye->pictures[0], &eye->pictures[1], &eye->core, &eye->glass, &eye->lightMeters[0], &eye->lightMeters[1],
                                   &eye->heatMeters[0], &eye->heatMeters[1]}) {
                Release(target->texture);
            }
            *eye = {};
        }
        g_refused = false;
    }

    // Fills a new texture with colour(x, y).
    template <class Fn>
    HRESULT MakeTexture(IDirect3DDevice9* device, UINT width, UINT height, IDirect3DTexture9** texture, Fn colour) {
        D3DLOCKED_RECT rows = {};
        HRESULT made = device->CreateTexture(width, height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, texture, nullptr);
        if (SUCCEEDED(made) && SUCCEEDED(made = (*texture)->LockRect(0, &rows, nullptr, 0))) {
            for (UINT y = 0; y < height; y++) {
                auto* row = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(rows.pBits) + y * rows.Pitch);
                for (UINT x = 0; x < width; x++) {
                    row[x] = colour(x, y);
                }
            }
            (*texture)->UnlockRect(0);
        }
        return made;
    }

    // The faults a tube is born with: the seams of its fibre bundles in red, and in green spots burnt or never lit,
    // the brighter the sooner a tube has them.
    HRESULT MakePattern(IDirect3DDevice9* device) {
        constexpr UINT kSize = 1024;
        constexpr float kAcross = 34.0f; // hexagons
        std::minstd_rand random(1961);
        std::uniform_real_distribution<float> any(0.0f, 1.0f);
        std::vector<float> tints(4096), spots(kSize * kSize);
        for (float& tint : tints) {
            tint = any(random);
        }
        for (int i = 0; i < 60; i++) {
            const float size = any(random);
            const float radius = kSize * (0.0022f + 0.009f * size * size * size);
            const float x = kSize * any(random), y = kSize * any(random), grade = 0.35f + 0.65f * any(random);
            const auto from = [&](float at) { return static_cast<UINT>((std::max)(at - 2.0f * radius, 0.0f)); };
            const auto to = [&](float at) { return (std::min)(static_cast<UINT>(at + 2.0f * radius), kSize); };
            for (UINT py = from(y); py < to(y); py++) {
                for (UINT px = from(x); px < to(x); px++) {
                    const float dx = static_cast<float>(px) - x, dy = static_cast<float>(py) - y;
                    const float dark = grade * std::clamp(1.6f - std::sqrt(dx * dx + dy * dy) / radius, 0.0f, 1.0f);
                    spots[py * kSize + px] = (std::max)(spots[py * kSize + px], dark);
                }
            }
        }
        return MakeTexture(device, kSize, kSize, &g_pattern, [&](UINT px, UINT py) {
            const float u = (static_cast<float>(px) + 0.5f) * kAcross / kSize;
            const float v = (static_cast<float>(py) + 0.5f) * kAcross / kSize;
            // The nearest two of the hexagons' middles, which lie on two offset grids.
            constexpr float kTall = 1.7320508f;
            float nearest = 9.0f, second = 9.0f; // squared
            size_t which = 0;
            for (int grid = 0; grid < 2; grid++) {
                const float gx = u + 1.0f - 0.5f * static_cast<float>(grid);
                const float gy = (v + kTall) / kTall - 0.5f * static_cast<float>(grid);
                for (int i = 0; i < 4; i++) {
                    const int cx = static_cast<int>(gx) + (i & 1), cy = static_cast<int>(gy) + (i >> 1);
                    const float dx = gx - static_cast<float>(cx), dy = (gy - static_cast<float>(cy)) * kTall;
                    const float distance = dx * dx + dy * dy;
                    if (distance < nearest) {
                        second = nearest;
                        nearest = distance;
                        which = static_cast<size_t>(cx * 71 + cy * 131 + grid * 17);
                    } else {
                        second = (std::min)(second, distance);
                    }
                }
            }
            const float seam = std::clamp(1.0f - (std::sqrt(second) - std::sqrt(nearest)) * 9.0f, 0.0f, 1.0f);
            return D3DCOLOR_XRGB(static_cast<int>(255.0f * (0.75f * seam + 0.25f * tints[which % tints.size()])),
                                 static_cast<int>(255.0f * spots[py * kSize + px]), 0);
        });
    }

    // What becomes of a sight's eyepiece: in red hairlines from being wiped, and dust; in green gouges; in blue the
    // cracks round one blow.
    HRESULT MakeWear(IDirect3DDevice9* device) {
        constexpr int kSize = 256; // no finer than it is seen, or its lines would break up
        std::minstd_rand random(1974);
        std::uniform_real_distribution<float> any(0.0f, 1.0f);
        std::array<std::vector<float>, 3> marks;
        marks.fill(std::vector<float>(kSize * kSize));
        // All in the texture's own size; a line that begins where it ends is a speck.
        const auto line = [&](int which, float x, float y, float toX, float toY, float wide, float grade) {
            const float alongX = toX - x, alongY = toY - y, length = (std::max)(alongX * alongX + alongY * alongY, 1e-9f), soft = 1.0f / kSize;
            const auto from = [&](float a, float b) { return std::clamp(static_cast<int>(((std::min)(a, b) - wide - soft) * kSize), 0, kSize); };
            const auto to = [&](float a, float b) { return std::clamp(static_cast<int>(((std::max)(a, b) + wide + soft) * kSize) + 1, 0, kSize); };
            for (int py = from(y, toY); py < to(y, toY); py++) {
                for (int px = from(x, toX); px < to(x, toX); px++) {
                    const float dx = (static_cast<float>(px) + 0.5f) / kSize - x, dy = (static_cast<float>(py) + 0.5f) / kSize - y;
                    const float at = std::clamp((dx * alongX + dy * alongY) / length, 0.0f, 1.0f);
                    const float cover = std::clamp((wide - std::hypot(dx - at * alongX, dy - at * alongY)) / soft + 0.5f, 0.0f, 1.0f);
                    float& mark = marks[static_cast<size_t>(which)][static_cast<size_t>(py * kSize + px)];
                    mark = (std::max)(mark, grade * cover);
                }
            }
        };
        // Goes on from a place in short steps, bending a little at each, and gives where it ended.
        const auto wander = [&](int which, float x, float y, float turn, float length, float bend, float wide, float grade, float ends) {
            constexpr int kSteps = 9;
            for (int i = 0; i < kSteps; i++) {
                const float part = static_cast<float>(i) / kSteps, toX = x + std::cos(turn) * length / kSteps, toY = y + std::sin(turn) * length / kSteps;
                line(which, x, y, toX, toY, wide * std::lerp(1.0f, ends, part), grade * (0.7f + 0.3f * any(random)));
                x = toX, y = toY;
                turn += bend * (2.0f * any(random) - 1.0f);
            }
            return std::array{x, y};
        };
        for (int i = 0; i < 34; i++) {
            const float turn = (i % 4 == 0 ? 6.28f * any(random) : 0.5f + 0.7f * any(random));
            wander(0, any(random), any(random), turn, 0.06f + 0.34f * any(random), 0.05f, 0.0021f, 0.35f + 0.65f * any(random), 0.6f);
        }
        for (int i = 0; i < 70; i++) {
            const float x = any(random), y = any(random);
            line(0, x, y, x, y, 0.0015f + 0.003f * any(random), 0.4f + 0.5f * any(random));
        }
        for (int i = 0; i < 9; i++) {
            wander(1, 0.1f + 0.8f * any(random), 0.1f + 0.8f * any(random), 0.2f + 1.3f * any(random), 0.12f + 0.3f * any(random), 0.12f, 0.0045f, 1.0f, 0.4f);
        }
        constexpr float kBlow[2] = {0.70f, 0.30f};
        for (int i = 0; i < 8; i++) {
            const float turn = 0.785f * static_cast<float>(i) + 0.5f * any(random);
            const auto [x, y] = wander(2, kBlow[0], kBlow[1], turn, 0.12f + 0.12f * any(random), 0.05f, 0.0024f, 1.0f, 0.8f);
            wander(2, x, y, turn + 0.25f, 0.55f * any(random), 0.06f, 0.0019f, 0.9f, 0.5f);
            wander(2, x, y, turn - 0.5f - 0.3f * any(random), 0.05f + 0.25f * any(random), 0.06f, 0.0016f, 0.8f, 0.4f);
            // From one to the next, round the blow.
            const float out = i % 2 != 0 ? 0.045f : 0.085f, next = turn + 0.7f;
            line(2, kBlow[0] + out * std::cos(turn), kBlow[1] + out * std::sin(turn), kBlow[0] + out * std::cos(next), kBlow[1] + out * std::sin(next), 0.0016f, 0.8f);
        }
        line(2, kBlow[0], kBlow[1], kBlow[0], kBlow[1], 0.007f, 0.9f);
        return MakeTexture(device, kSize, kSize, &g_wear, [&](UINT x, UINT y) {
            const auto mark = [&](size_t which) { return static_cast<int>(255.0f * marks[which][y * kSize + x]); };
            return D3DCOLOR_XRGB(mark(0), mark(1), mark(2));
        });
    }

    HRESULT MakeAtlas(IDirect3DDevice9* device) {
        constexpr UINT kAcross = kAtlasWidth / kIconWidth;
        constexpr UINT kRows = (kIcons + kAcross - 1) / kAcross;
        const auto* letters = reinterpret_cast<const uint8_t*>(kAtlas);
        const auto* icons = reinterpret_cast<const uint8_t*>(kIconPixels);
        return MakeTexture(device, kAtlasWidth, kAtlasHeight + kRows * kIconHeight, &g_atlas, [&](UINT x, UINT y) -> uint32_t {
            if (y < kAtlasHeight) {
                return D3DCOLOR_XRGB(letters[y * kAtlasWidth + x], 0, 0);
            }
            y -= kAtlasHeight;
            const UINT icon = y / kIconHeight * kAcross + x / kIconWidth;
            if (x / kIconWidth >= kAcross || icon >= kIcons) {
                return 0;
            }
            const uint8_t* pixel = icons + ((icon * kIconHeight + y % kIconHeight) * kIconWidth + x % kIconWidth) * 2;
            return D3DCOLOR_XRGB(0, pixel[0], pixel[1]);
        });
    }

    bool Make(IDirect3DDevice9* device) {
        if (g_refused) {
            return false;
        }
        if (g_read != nullptr) {
            return true;
        }
        constexpr const uint32_t* kCode[kShaders] = {kLightPsShader,         kLightBlurPsShader,    kLightMeterPsShader,
                                                     kLightHaloPsShader,     kNvgTubePsShader,      kLightEyepiecePsShader,
                                                     kThermalCorePsShader,   kThermalScreenPsShader, kThermalFusionPsShader,
                                                     kPickerPlatePsShader,   kPickerPsShader,       kReticlePsShader,
                                                     kSightPsShader,         kSightLensPsShader,     kThermalGlassPsShader};
        HRESULT made = device->CreateStateBlock(D3DSBT_ALL, &g_state);
        int shader = 0;
        for (; shader < kShaders && SUCCEEDED(made); shader++) {
            made = device->CreatePixelShader(reinterpret_cast<const DWORD*>(kCode[shader]), &g_shaders[shader]);
        }
        std::minstd_rand random(2008);
        if (SUCCEEDED(made)) {
            made = MakeTexture(device, 256, 256, &g_noise, [&](UINT, UINT) { return static_cast<uint32_t>(random() ^ random() << 13); });
        }
        if (SUCCEEDED(made) && SUCCEEDED(made = MakePattern(device)) && SUCCEEDED(made = MakeWear(device)) && SUCCEEDED(made = MakeAtlas(device))) {
            made = device->CreateOffscreenPlainSurface(1, 1, D3DFMT_A16B16G16R16F, D3DPOOL_SYSTEMMEM, &g_read, nullptr);
        }
        if (FAILED(made)) {
            ReleaseAll();
            g_refused = true;
            FCSE::Logf("screen: the device refused what the goggles draw with (0x%08lX, %d shaders made), so they show nothing",
                       static_cast<unsigned long>(made), shader);
            return false;
        }
        return true;
    }

    // Makes sure of a texture to draw into; one just made holds nothing worth easing from.
    bool Ensure(IDirect3DDevice9* device, Target& target, UINT width, UINT height, D3DFORMAT format) {
        if (target.texture != nullptr && target.width == width && target.height == height) {
            return true;
        }
        Release(target.texture);
        target = {nullptr, width, height};
        g_eye->carried.fresh = true;
        g_eye->carried.coreAt = -1.0f;
        return SUCCEEDED(device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, format, D3DPOOL_DEFAULT,
                                               &target.texture, nullptr));
    }

    void SetStates(IDirect3DDevice9* device) {
        const struct {
            D3DRENDERSTATETYPE state;
            DWORD value;
        } states[] = {
            {D3DRS_ZENABLE, D3DZB_FALSE},
            {D3DRS_ZWRITEENABLE, FALSE},
            {D3DRS_FILLMODE, D3DFILL_SOLID},
            {D3DRS_CULLMODE, D3DCULL_NONE},
            {D3DRS_FOGENABLE, FALSE},
            {D3DRS_STENCILENABLE, FALSE},
            {D3DRS_SCISSORTESTENABLE, FALSE},
            {D3DRS_ALPHATESTENABLE, FALSE},
            {D3DRS_ALPHABLENDENABLE, FALSE},
            {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
            {D3DRS_BLENDOP, D3DBLENDOP_ADD},
            {D3DRS_SRCBLEND, D3DBLEND_SRCALPHA},
            {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA},
            {D3DRS_SRGBWRITEENABLE, FALSE},
            {D3DRS_CLIPPLANEENABLE, 0},
            {D3DRS_COLORWRITEENABLE, 0xF},
        };
        for (const auto& [state, value] : states) {
            device->SetRenderState(state, value);
        }
        for (DWORD sampler = 0; sampler < 6; sampler++) {
            for (const auto& [state, value] :
                 {std::pair{D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP}, std::pair{D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP}}) {
                device->SetSamplerState(sampler, state, value);
            }
            device->SetSamplerState(sampler, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
            device->SetSamplerState(sampler, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
            device->SetSamplerState(sampler, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
            device->SetSamplerState(sampler, D3DSAMP_SRGBTEXTURE, FALSE);
        }
        device->SetVertexShader(nullptr);
    }

    void Bind(IDirect3DDevice9* device, std::initializer_list<IDirect3DTexture9*> textures) {
        DWORD sampler = 0;
        for (IDirect3DTexture9* texture : textures) {
            // The noise goes on for ever.
            const DWORD address = texture == g_noise ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP;
            device->SetSamplerState(sampler, D3DSAMP_ADDRESSU, address);
            device->SetSamplerState(sampler, D3DSAMP_ADDRESSV, address);
            device->SetTexture(sampler++, texture);
        }
    }

    // Draws a rectangle in pixels, `inside` its corners to the shader. Left, top, right, bottom.
    void DrawQuad(IDirect3DDevice9* device, Shader shader, const Float4& corners, const Float4& inside) {
        struct {
            float x, y, z, rhw, u, v;
        } quad[4];
        for (size_t i = 0; i < 4; i++) {
            const size_t across = i & 1 ? 2 : 0;
            const size_t down = i & 2 ? 3 : 1;
            quad[i] = {corners[across] - 0.5f, corners[down] - 0.5f, 0.0f, 1.0f, inside[across], inside[down]};
        }
        device->SetPixelShader(g_shaders[shader]);
        device->SetPixelShaderConstantF(0, g_constants.screen.data(), sizeof(Constants) / sizeof(Float4));
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
    }

    // The same on the sight's screen: a circle in the square its corners are of.
    void DrawWindow(IDirect3DDevice9* device, Shader shader) {
        constexpr int kSides = 48;
        const auto& at = g_window->corners;
        float fan[kSides + 2][6]; // the middle, then once round
        for (int i = 0; i < kSides + 2; i++) {
            const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / kSides, out = i == 0 ? 0.0f : 0.5f;
            const float u = 0.5f + out * std::cos(angle), v = 0.5f + out * std::sin(angle);
            const auto place = [&](int k) { return std::lerp(std::lerp(at[0][k], at[1][k], u), std::lerp(at[3][k], at[2][k], u), v) - 0.5f; };
            const auto& z = g_window->depth;
            const float from[] = {place(0), place(1), std::lerp(std::lerp(z[0], z[1], u), std::lerp(z[3], z[2], u), v), 1.0f, u, v};
            std::copy_n(from, 6, fan[i]);
        }
        device->SetPixelShader(g_shaders[shader]);
        device->SetPixelShaderConstantF(0, g_constants.screen.data(), sizeof(Constants) / sizeof(Float4));
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        device->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, kSides, fan, sizeof(fan[0]));
    }

    // Fills `target` with what the shader makes of the textures, or of the part of them that is `from`.
    void Render(IDirect3DDevice9* device, const Target& target, Shader shader, std::initializer_list<IDirect3DTexture9*> textures,
                const Float4& from = {0, 0, 1, 1}) {
        IDirect3DSurface9* surface = nullptr;
        if (FAILED(target.texture->GetSurfaceLevel(0, &surface))) {
            return;
        }
        // None may be read and drawn into at once, by a sampler left from an earlier draw either.
        for (DWORD sampler = 0; sampler < 6; sampler++) {
            device->SetTexture(sampler, nullptr);
        }
        device->SetRenderTarget(0, surface);
        Release(surface);
        Bind(device, textures);
        DrawQuad(device, shader, {0, 0, static_cast<float>(target.width), static_cast<float>(target.height)}, from);
    }

    float HalfToFloat(uint16_t half) {
        return half < 0x400 ? 0.0f : std::ldexp(1.0f + static_cast<float>(half & 0x3FF) / 1024.0f, (half >> 10 & 31) - 15);
    }

    // The meter's pixel, asked for in one frame and read some frames later, so the card is never waited for.
    void ReadLight(IDirect3DDevice9* device) {
        if (g_eye->carried.frame % 8 == 0) {
            IDirect3DSurface9* meter = nullptr;
            if (SUCCEEDED(g_eye->lightMeters[g_eye->carried.lightMeter].texture->GetSurfaceLevel(0, &meter))) {
                device->GetRenderTargetData(meter, g_read);
                Release(meter);
            }
        } else if (D3DLOCKED_RECT row = {}; g_eye->carried.frame % 8 == 6 && SUCCEEDED(g_read->LockRect(&row, nullptr, D3DLOCK_READONLY))) {
            // As the eye takes it, not as the tube does.
            g_eye->carried.light = std::sqrt((std::min)(HalfToFloat(*static_cast<const uint16_t*>(row.pBits)), 1.0f));
            g_read->UnlockRect();
        }
    }

    float Smooth(float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    // One pixel of the meter: from `source`, eased at these seconds up and down.
    void Meter(IDirect3DDevice9* device, Target (&meters)[2], int& newest, IDirect3DTexture9* source, float seconds, float up,
               float down, float brightest, bool fresh) {
        g_constants.adapt = {1.0f - std::exp(-seconds / up), 1.0f - std::exp(-seconds / down), fresh ? 1.0f : 0.0f, brightest};
        Render(device, meters[1 - newest], kMeter, {source, meters[newest].texture});
        newest = 1 - newest;
    }

    // The thermal core's frame of that heat, null to guess it, at its own rate. Whether it has a new one.
    bool RenderCore(IDirect3DDevice9* device, const Spec& spec, float on, float seconds, IDirect3DTexture9* heat) {
        const bool due = g_eye->carried.coreAt < 0.0f || std::floor(on * spec.thermalRate) != std::floor(g_eye->carried.coreAt * spec.thermalRate);
        if (!due) {
            return false;
        }
        const bool known = heat != nullptr;
        // A guess is no measure of the world's heat.
        const bool fresh = g_eye->carried.fresh || std::exchange(g_eye->carried.known, known) != known;
        const float since = g_eye->carried.coreAt < 0.0f ? 1.0f : (std::max)(on - g_eye->carried.coreAt, seconds);
        g_eye->carried.coreAt = on;
        // Untouched by the shutter the columns stray for good, and a little again as time goes by.
        const float closed = on < 1.5f ? -40.0f : on < 6.0f ? 1.5f : on < 45.0f ? 6.0f : std::floor(on / 45.0f) * 45.0f;
        g_constants.core = {spec.thermalWidth, spec.thermalHeight, spec.thermalNoise, (std::min)(0.25f + (on - closed) / 45.0f, 1.0f)};
        IDirect3DTexture9* seen = known ? heat : g_scene.texture;
        D3DSURFACE_DESC size = {};
        seen->GetLevelDesc(0, &size);
        // Its lens blurs over a little more than each of its pixels, or thin leaves flicker as they pass from one to the next.
        constexpr float kBlur = 1.25f;
        g_constants.stage = {known ? 1.0f : 0.0f, kBlur / static_cast<float>(size.Width), kBlur / static_cast<float>(size.Height)};
        Render(device, g_eye->core, kCore, {seen, g_noise});
        // Read whole, not where the picture is on the screen.
        const Float4 area = std::exchange(g_constants.area, {0, 0, 1, 1});
        Meter(device, g_eye->heatMeters, g_eye->carried.heatMeter, g_eye->core.texture, since, 0.35f, 0.35f, 4.0f, fresh);
        g_constants.area = area;
        return true;
    }

    // The sight's marks over a thermal picture, on the whole of what is drawn into.
    void DrawMarks(IDirect3DDevice9* device, const D3DSURFACE_DESC& desc) {
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0x7);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        Bind(device, {g_marks.texture});
        DrawQuad(device, kReticle, {0, 0, static_cast<float>(desc.Width), static_cast<float>(desc.Height)}, {0, 0, 1, 1});
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    }

    // Copies the frame for the shaders to read.
    bool CopyFrame(IDirect3DDevice9* device, IDirect3DSurface9* frame) {
        IDirect3DSurface9* copy = nullptr;
        if (FAILED(g_scene.texture->GetSurfaceLevel(0, &copy))) {
            return false;
        }
        for (DWORD sampler = 0; sampler < 6; sampler++) {
            device->SetTexture(sampler, nullptr);
        }
        const bool copied = SUCCEEDED(device->StretchRect(frame, nullptr, copy, nullptr, D3DTEXF_NONE));
        Release(copy);
        return copied;
    }

    // By a knob or the menu: a tube is driven harder, its noise with it, and a thermal one's little screen has only its light to turn up.
    float Brightness(int gain, bool thermal) {
        constexpr float kTube[Turning::kGains] = {0.4f, 1.0f, 2.0f}, kLit[Turning::kGains] = {0.5f, 1.0f, 1.4f};
        return (thermal ? kLit : kTube)[gain];
    }

    // What a tube is told of the light is made at a quarter of the picture's size, and of that blurred at a quarter again.
    bool EnsureLight(IDirect3DDevice9* device, const D3DSURFACE_DESC& desc) {
        const UINT width = (desc.Width + 3) / 4, height = (desc.Height + 3) / 4;
        const auto ensure = [&](Target& target, UINT across, UINT down) { return Ensure(device, target, across, down, D3DFMT_A16B16G16R16F); };
        return ensure(g_light, width, height) && ensure(g_halo, width, height) && ensure(g_blurs[0], (width + 3) / 4, (height + 3) / 4) &&
               ensure(g_blurs[1], (width + 3) / 4, (height + 3) / 4) && ensure(g_eye->lightMeters[0], 1, 1) && ensure(g_eye->lightMeters[1], 1, 1);
    }

    // How much light there is in what is `seen`.
    void RenderLight(IDirect3DDevice9* device, const Spec& spec, IDirect3DTexture9* seen, const D3DSURFACE_DESC& desc, float seconds) {
        g_constants.stage = {1.0f / static_cast<float>(desc.Width), 1.0f / static_cast<float>(desc.Height)};
        Render(device, g_light, kLight, {seen});
        g_constants.stage = {1.1f / static_cast<float>(g_blurs[0].width), 0.0f};
        Render(device, g_blurs[0], kBlur, {g_light.texture});
        g_constants.stage = {0.0f, 1.1f / static_cast<float>(g_blurs[0].height)};
        Render(device, g_blurs[1], kBlur, {g_blurs[0].texture});
        const float slow = 0.12f + 0.5f * spec.bloom;
        Meter(device, g_eye->lightMeters, g_eye->carried.lightMeter, g_blurs[1].texture, seconds, slow, 3.0f * slow, 0.35f, g_eye->carried.fresh);
    }

    // And what a tube makes of it, `last` being its last picture; or of the part of it that is `from`.
    void RenderTube(IDirect3DDevice9* device, const Target& picture, IDirect3DTexture9* seen, IDirect3DTexture9* last, const Float4& from = {0, 0, 1, 1}) {
        IDirect3DTexture9* meter = g_eye->lightMeters[g_eye->carried.lightMeter].texture;
        g_constants.stage = {g_constants.middle[3] / g_constants.screen[0], g_constants.middle[3]};
        Render(device, g_halo, kHalo, {g_light.texture, meter});
        Render(device, picture, kTube, {seen, meter, g_halo.texture, g_blurs[1].texture, g_noise, last}, from);
    }

    // Fills in what the shaders are told about a device. `glow` is the picture's brightness and `settled` how far its
    // voltages have come up; `radius` is in screen heights.
    void Describe(const D3DSURFACE_DESC& desc, const Spec& spec, const Strong& strong, Mode mode, Palette palette, float radius, float middleX,
                  float middleY, float glow, float settled, float seconds) {
        const float aspect = static_cast<float>(desc.Width) / static_cast<float>(desc.Height);
        const float pixel = 1.0f / static_cast<float>(desc.Height);
        const bool thermal = mode == Mode::Thermal;
        const float lines = (std::max)(spec.lines, 1.0f);
        const float line = 2.0f * radius / lines;
        const float unsettled = (1.0f - settled) * (1.0f - settled);
        // An early tube's phosphor glows on; the later ones' hardly do.
        const float afterglow = std::pow(0.12f + 0.5f * spec.blemish, seconds * 60.0f);
        Constants& c = g_constants;
        c.screen = {aspect, pixel};
        c.tube = {15.0f + 150.0f * spec.gain * spec.gain, spec.noise, spec.bloom, thermal ? 0.0f : spec.blemish};
        c.optics = {0.9f * line, 0.18f * spec.distortion, 0.12f + 0.5f * spec.blemish, g_eye->carried.fresh ? 0.0f : afterglow};
        c.power = {glow, thermal ? 0.0f : 0.02f * unsettled, 1.0f + (thermal ? 0.0f : 0.5f * spec.blemish * unsettled),
                   256.0f * (std::max)(1.1f * line, pixel)};
        // The latest tubes gate their voltage and show something by day; with no automatic gain to speak of, an early one is swamped.
        c.phosphor = {spec.phosphor[0], spec.phosphor[1], spec.phosphor[2], 1.0f + 2.8f * spec.bloom * spec.bloom};
        // Slower than three times a second, which can bring on a fit.
        const float surge = strong.surges ? 1.0f + 0.7f * std::sin(g_seconds * 8.0f) * std::sin(g_seconds * 5.0f) : 1.0f;
        const float torch = thermal ? 0.0f : g_torch;
        c.phosphor[3] += torch * (strong.held * surge - c.phosphor[3]);
        // A beam covers but a part of what is measured, where the day covers it all.
        c.torch = {torch * strong.soft * c.optics[0], torch * strong.comb, 0.15f - 0.09f * torch, torch * strong.gated};
        if (thermal) {
            c.phosphor = {1.0f, 1.0f, 1.0f};
        }
        c.palette = {};
        c.palette[static_cast<size_t>(palette) % c.palette.size()] = 1.0f;
        // The thermal picture is 4 to 3, its corners cut by the round of the eyepiece. Beside a tube it fills the round, so
        // that both show all there is to see; the real one's sees 28 degrees of the tube's 38.
        const bool fused = (spec.modes & Has(Mode::Fusion)) != 0;
        const float tall = fused ? 1.005f : 0.76f;
        const float wide = tall * 4.0f / 3.0f;
        c.area = {0.5f + (middleX - wide * radius) / aspect, 0.5f + middleY - tall * radius, 2.0f * wide * radius / aspect,
                  2.0f * tall * radius};
        c.box = {thermal && !fused ? wide * 0.93f : 9.0f, thermal && !fused ? tall * 0.93f : 9.0f};
        c.middle = {middleX, middleY, radius, 2.0f * radius * (0.014f + 0.022f * spec.bloom)};
        c.lens = {9.0f, 9.0f, 0.0f};
    }

    // A sight's own little screen, 4 to 3, by its height in its eyepiece's widths: a thermal one's, whose corners the round cuts, and one that
    // holds a tube's round picture.
    float ShownTall() { return IsNight(g_onGun) ? 0.96f : 0.8f; }

    // What its core or tube has, and that on this screen. It looks where the gun points, over as much of the view as the screen covers: it
    // does not magnify. The picture goes in red, its marks' light in green and what they cover in blue.
    void RenderSight(IDirect3DDevice9* device, IDirect3DSurface9* frame, const D3DSURFACE_DESC& desc, Palette palette, int gain, float seconds) {
        const SightSpec& sight = SightOf(g_onGun);
        Spec spec = SpecOf(Device::ThermalHigh);
        spec.thermalWidth = sight.lines * 4.0f / 3.0f;
        spec.thermalHeight = sight.lines;
        spec.thermalRate = sight.rate;
        spec.thermalNoise = sight.noise;
        g_eye = &g_sight;
        const bool tube = IsNight(g_onGun);
        IDirect3DTexture9* seen = tube ? Heat::LightWithoutGun() : Heat::WithoutGun();
        const Target &screen = g_sight.pictures[0], &around = g_sight.glass;
        const bool made = (tube ? EnsureLight(device, desc)
                                : Ensure(device, g_sight.core, static_cast<UINT>(spec.thermalWidth), static_cast<UINT>(spec.thermalHeight), D3DFMT_A16B16G16R16F) &&
                                      Ensure(device, g_sight.heatMeters[0], 1, 1, D3DFMT_A16B16G16R16F) &&
                                      Ensure(device, g_sight.heatMeters[1], 1, 1, D3DFMT_A16B16G16R16F)) &&
                          Ensure(device, g_sight.pictures[0], 640, 480, D3DFMT_A8R8G8B8) && Ensure(device, g_sight.glass, 32, 16, D3DFMT_A8R8G8B8) &&
                          (seen != nullptr || (Ensure(device, g_scene, desc.Width, desc.Height, desc.Format) && CopyFrame(device, frame)));
        if (!made) {
            g_window = nullptr;
            return;
        }
        std::minstd_rand random(++g_sight.carried.frame);
        random.discard(3);
        std::uniform_real_distribution<float> any(0.0f, 1.0f);
        g_constants.random = {any(random), any(random), any(random), any(random)};
        const float width = static_cast<float>(desc.Width), height = static_cast<float>(desc.Height), tall = ShownTall() * g_window->Size();
        const Float4 area = {(g_window->aim[0] - tall * 2.0f / 3.0f) / width, (g_window->aim[1] - 0.5f * tall) / height, tall * 4.0f / 3.0f / width, tall / height};
        g_sight.carried.lens += seconds;
        if (tube) {
            // As the module's, with a phosphor whose colour the eyepiece gives it.
            const Spec& third = SpecOf(Device::Gen3);
            Describe(desc, third, StrongOf(g_onGun), Mode::NightVision, palette, 0.5f * tall / height, (g_window->aim[0] - 0.5f * width) / height, g_window->aim[1] / height - 0.5f,
                     Brightness(gain, false), 1.0f, seconds);
            for (int i = 0; i < 3; i++) {
                g_constants.phosphor[static_cast<size_t>(i)] = 1.0f;
            }
            // It keeps no last picture to glow on.
            g_constants.optics[3] = 0.0f;
            g_constants.area = area;
            IDirect3DTexture9* light = seen != nullptr ? seen : g_scene.texture;
            RenderLight(device, third, light, desc, seconds);
            device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED);
            RenderTube(device, screen, light, nullptr, {area[0], area[1], area[0] + area[2], area[1] + area[3]});
        } else {
            g_constants.area = area;
            RenderCore(device, spec, 10.0f + g_sight.carried.lens, seconds, seen);
            g_constants.power = {Brightness(gain, true)};
            g_constants.phosphor = {1.0f, 1.0f, 1.0f};
            g_constants.core = {spec.thermalWidth, spec.thermalHeight};
            // The real ones have no colours.
            g_constants.palette = {palette == Palette::BlackHot ? 0.0f : 1.0f, palette == Palette::BlackHot ? 1.0f : 0.0f};
            g_constants.area = {0, 0, 1, 1};
            g_constants.stage = {1.0f, 1.0f, 0.0f}; // no scope's glass in it
            device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED);
            Render(device, screen, kThermal, {g_sight.core.texture, g_sight.heatMeters[g_sight.carried.heatMeter].texture});
        }
        g_sight.carried.fresh = false;
        // The one knob does for the tube and for the marks in it.
        constexpr float kDiode[Turning::kGains] = {0.35f, 0.7f, 1.0f};
        g_constants.stage = {static_cast<float>(static_cast<int>(g_onGun) - static_cast<int>(Module::NatoSight)), 1.0f / tall, kDiode[gain]};
        device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
        Render(device, screen, kSight, {});
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);

        // The light round the shooter, for the glass.
        IDirect3DSurface9* small = nullptr;
        if (SUCCEEDED(around.texture->GetSurfaceLevel(0, &small))) {
            if (FAILED(device->StretchRect(frame, nullptr, small, nullptr, D3DTEXF_LINEAR))) {
                device->ColorFill(small, nullptr, 0);
            }
            Release(small);
        }
    }

    // Its eyepiece, over what is drawn into, which has the frame's size: behind what of the first person is nearer, as a hand in a reload.
    // `white` is what white is seen as, and `light` how much what falls on the glass counts. Leaves the constants as they were.
    void DrawSight(IDirect3DDevice9* device, const D3DSURFACE_DESC& desc, const Float4& white, float light) {
        const Constants before = g_constants;
        const auto& at = g_window->corners;
        const float tall = g_window->Size();
        // An eyepiece shows nothing from far to its side.
        const float across = std::hypot(at[1][0] - at[0][0], at[1][1] - at[0][1]), down = std::hypot(at[3][0] - at[0][0], at[3][1] - at[0][1]);
        const float facing = (std::min)(across, down) / tall;
        g_constants.power = {Smooth(g_sight.carried.lens / 0.2f) * Smooth((facing - 0.35f) / 0.3f), light};
        g_constants.phosphor = white;
        // The naked eye has the phosphor's green and the diode's red; to any goggles it is light like any other.
        const bool green = light > 0.0f && IsNight(g_onGun);
        const float* phosphor = SpecOf(Device::Gen3).phosphor;
        g_constants.palette = green ? Float4{phosphor[0], phosphor[1], phosphor[2]} : Float4{1.0f, 1.0f, 1.0f};
        g_constants.tube = green ? Float4{1.0f, 0.16f, 0.06f} : Float4{1.0f, 1.0f, 1.0f};
        g_constants.box = {ShownTall() * 4.0f / 3.0f, ShownTall(), IsNight(g_onGun) ? 1.0f : 0.0f};
        // Its picture lies far off, where the gun points. All the way it would leave the glass whenever the gun is not raised.
        constexpr float kFollows = 0.1f;
        const float off[2] = {g_window->aim[0] - 0.25f * (at[0][0] + at[1][0] + at[2][0] + at[3][0]),
                              g_window->aim[1] - 0.25f * (at[0][1] + at[1][1] + at[2][1] + at[3][1])};
        const float right = ((at[1][0] - at[0][0]) * off[0] + (at[1][1] - at[0][1]) * off[1]) / (across * tall);
        const float below = ((at[3][0] - at[0][0]) * off[0] + (at[3][1] - at[0][1]) * off[1]) / (down * tall);
        const float follows = kFollows / (std::max)(std::hypot(right, below), 1.0f);
        g_constants.stage = {follows * right, follows * below, static_cast<float>(g_window->worn), IsSoviet(g_onGun) ? 1.0f : 0.0f};

        IDirect3DSurface9* near_ = nullptr;
        D3DSURFACE_DESC shape = {};
        if (IDirect3DTexture9* depth = Heat::Near(); depth != nullptr && SUCCEEDED(depth->GetSurfaceLevel(0, &near_))) {
            near_->GetDesc(&shape);
        }
        const bool behind = shape.Width == desc.Width && shape.Height == desc.Height && shape.MultiSampleType == desc.MultiSampleType &&
                            SUCCEEDED(device->SetDepthStencilSurface(near_));
        device->SetRenderState(D3DRS_ZENABLE, behind ? D3DZB_TRUE : D3DZB_FALSE);
        device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0x7);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        Bind(device, {g_sight.pictures[0].texture, g_wear, g_sight.glass.texture});
        DrawWindow(device, kSightLens);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
        device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
        if (behind) {
            device->SetDepthStencilSurface(nullptr);
        }
        Release(near_);
        g_constants = before;
    }

    // The picture a device shows, into the newest of g_eye->pictures, and the eyepiece over the frame. `to` is where on the
    // screen it is, in pixels; `blend` leaves what is round it.
    bool DrawPicture(IDirect3DDevice9* device, IDirect3DSurface9* frame, const D3DSURFACE_DESC& desc, const Spec& spec,
                     Mode mode, float on, float seconds, const Float4& to, bool blend) {
        const bool thermal = mode != Mode::NightVision && spec.thermalWidth > 0.0f;
        bool made = Ensure(device, g_scene, desc.Width, desc.Height, desc.Format) && EnsureLight(device, desc);
        for (int i = 0; i < 2 && made; i++) {
            made = Ensure(device, g_eye->pictures[i], desc.Width, desc.Height, D3DFMT_A8R8G8B8) &&
                   (!thermal || Ensure(device, g_eye->heatMeters[i], 1, 1, D3DFMT_A16B16G16R16F));
        }
        made = made && (!thermal || Ensure(device, g_eye->core, static_cast<UINT>(spec.thermalWidth),
                                           static_cast<UINT>(spec.thermalHeight), D3DFMT_A16B16G16R16F));
        // Its marks are as fine at least as the better core's.
        const bool glass = g_eye == &g_goggles && mode == Mode::Thermal;
        made = made && (!glass || Ensure(device, g_eye->glass, static_cast<UINT>((std::max)(spec.thermalWidth, 320.0f)),
                                         static_cast<UINT>((std::max)(spec.thermalHeight, 240.0f)), D3DFMT_A8R8G8B8));
        const bool sight = glass && g_window != nullptr;
        made = made && (!sight || Ensure(device, g_marks, desc.Width, desc.Height, D3DFMT_A8R8G8B8));
        if (!made) {
            g_refused = true;
            FCSE::Logf("screen: the device refused a texture for the goggles, so they show nothing");
            return false;
        }
        if (!CopyFrame(device, frame)) {
            return false;
        }

        std::minstd_rand random(++g_eye->carried.frame);
        random.discard(3);
        std::uniform_real_distribution<float> any(0.0f, 1.0f);
        g_constants.random = {any(random), any(random), any(random), any(random)};

        // The housing wants to know it too.
        RenderLight(device, spec, g_scene.texture, desc, seconds);
        if (g_eye == &g_goggles) {
            ReadLight(device);
        }

        const int newest = 1 - g_eye->carried.picture;
        if (mode == Mode::Thermal) {
            const bool due = RenderCore(device, spec, on, seconds, Heat::Texture(device, g_lens));
            if (glass) {
                // A real pair would see but a warm pane, as neither glass nor a screen's light is anything to it. Here it is seen, by the
                // goggles' own pixels and in their colours.
                if (IDirect3DSurface9* apart = nullptr; sight && due && SUCCEEDED(g_marks.texture->GetSurfaceLevel(0, &apart))) {
                    device->SetTexture(1, nullptr);
                    device->SetRenderTarget(0, apart);
                    Release(apart);
                    device->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
                    DrawSight(device, desc, {0, 0, 0, 1}, 0.0f);
                }
                g_constants.stage = {static_cast<float>(g_eye->glass.width), static_cast<float>(g_eye->glass.height), g_marked || sight ? 1.0f : 0.0f,
                                     sight ? 1.0f : 0.0f};
                if (due) {
                    Render(device, g_eye->glass, kGlass, {g_scene.texture, g_marks.texture, g_noise});
                }
                g_constants.stage[2] = 1.0f;
            } else {
                g_constants.stage = {1.0f, 1.0f, 0.0f};
            }
            Render(device, g_eye->pictures[newest], kThermal, {g_eye->core.texture, g_eye->heatMeters[g_eye->carried.heatMeter].texture, g_eye->glass.texture});
        } else {
            RenderTube(device, g_eye->pictures[newest], g_scene.texture, g_eye->pictures[g_eye->carried.picture].texture);
            if (thermal) {
                RenderCore(device, spec, on, seconds, Heat::Texture(device, g_lens));
                IDirect3DSurface9* picture = nullptr;
                if (SUCCEEDED(g_eye->pictures[newest].texture->GetSurfaceLevel(0, &picture))) {
                    device->SetRenderTarget(0, picture);
                    Release(picture);
                    // The tube's own light, in alpha, is left for its afterglow.
                    device->SetRenderState(D3DRS_COLORWRITEENABLE, 0x7);
                    device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
                    Bind(device, {g_eye->core.texture});
                    DrawQuad(device, kFusion, {0, 0, static_cast<float>(desc.Width), static_cast<float>(desc.Height)}, {0, 0, 1, 1});
                    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
                    device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
                }
            }
        }
        if (g_window != nullptr && g_eye == &g_goggles && !sight) {
            // Seen by the tube its light is the phosphor's.
            const float* phosphor = spec.phosphor;
            IDirect3DSurface9* picture = nullptr;
            if (SUCCEEDED(g_eye->pictures[newest].texture->GetSurfaceLevel(0, &picture))) {
                device->SetRenderTarget(0, picture);
                Release(picture);
                DrawSight(device, desc, {std::sqrt(phosphor[0]), std::sqrt(phosphor[1]), std::sqrt(phosphor[2])}, 0.0f);
            }
        }
        g_eye->carried.picture = newest;
        g_eye->carried.fresh = false;

        device->SetRenderTarget(0, frame);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0x7);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, blend);
        Bind(device, {g_scene.texture, g_eye->pictures[newest].texture, g_light.texture, g_pattern});
        g_constants.stage = {mode == Mode::Thermal ? 1.0f : 0.0f};
        const float width = static_cast<float>(desc.Width), height = static_cast<float>(desc.Height);
        DrawQuad(device, kEyepiece, to, {to[0] / width, to[1] / height, to[2] / width, to[3] / height});
        return true;
    }

    // Whether a scope's lens shows its module's picture.
    bool Through() { return g_lens.radius > 1.0f && g_lens.module != Module::None; }

    void DrawGoggles(IDirect3DDevice9* device, IDirect3DSurface9* frame, const D3DSURFACE_DESC& desc, const Look& look,
                     float seconds) {
        const Spec& spec = SpecOf(look.device);
        const Wear& wear = kWear[static_cast<size_t>(look.device)];
        const bool thermal = look.mode == Mode::Thermal;
        float settled = 1.0f;
        if (look.on <= 0.0f) {
            g_eye->carried.glow *= std::exp(-seconds / wear.fade);
            settled = thermal ? 1.0f : g_eye->carried.glow;
            if (g_eye->carried.glow < 0.01f) {
                // Still dark: the core's first frame is taken as it is switched on, with the exposure right at once.
                g_eye->carried.coreAt = -1.0f;
            }
        } else if (thermal) {
            g_eye->carried.glow = 1.0f;
        } else {
            settled = Smooth(look.on / wear.warm);
            // It overshoots as the voltage comes, and an early one's supply wavers until it is up.
            const float flash = 0.5f * settled * (1.0f - settled) * 4.0f;
            const float waver = 1.0f - 0.35f * wear.warm * (1.0f - settled) * std::pow(std::sin(look.on * 41.0f), 2.0f);
            g_eye->carried.glow = settled * (1.0f + flash) * waver;
        }

        const float radius = (std::min)(0.48f * spec.fieldOfView / 40.0f, 0.49f);
        Describe(desc, spec, kStrong[static_cast<size_t>(look.device)], look.mode, look.palette, radius, 0.0f, 0.0f, g_eye->carried.glow * Brightness(look.gain, thermal), settled, seconds);
        // Down from the forehead on a hinge: it comes in from above, seen from below its edge.
        const float down = Smooth(look.lowered);
        g_constants.centre = {0.0f, -1.05f * (1.0f - down), spec.tubes == 2 ? 0.36f * radius : 0.0f, radius};
        // It darkens evenly to the eye, which sees the square root.
        const float past = std::lerp(1.0f, std::sqrt(wear.past), down);
        g_constants.eye = {1.0f - 0.55f * (1.0f - down), 0.018f + 0.025f * spec.blemish, past * past, 1.0f};
        g_constants.box[2] = down;
        g_constants.box[3] = wear.reach;
        g_constants.slow = g_slow;
        // shortcut: as the game's own field of view, 60 degrees high, has it; another moves the light by a little.
        const Control control = ControlOf(look.device, look.part);
        const float scale = 0.866f / control.own[1];
        g_constants.work = {control.own[0] * scale, -control.own[2] * scale, 0.7f * Smooth(look.working), 0.3f};
        if (Through()) {
            const float height = static_cast<float>(desc.Height);
            g_constants.lens = {(g_lens.x - 0.5f * static_cast<float>(desc.Width)) / height, g_lens.y / height - 0.5f, g_lens.radius / height};
        }
        DrawPicture(device, frame, desc, spec, look.mode, (std::max)(look.on, 0.001f), seconds,
                    {0, 0, static_cast<float>(desc.Width), static_cast<float>(desc.Height)}, false);
        Goggles::Draw(device, desc.Width, desc.Height, look.device, look.lowered, g_eye->carried.light);
    }

    // The module's picture in the scope's lens and nowhere else.
    void DrawLens(IDirect3DDevice9* device, IDirect3DSurface9* frame, const D3DSURFACE_DESC& desc,
                  const Screen::Lens& lens, const Look& look, float seconds) {
        const bool thermal = lens.module == Module::Thermal;
        const Spec& spec = SpecOf(thermal ? Device::ThermalHigh : Device::Gen3);
        const float height = static_cast<float>(desc.Height);
        const float x = (lens.x - 0.5f * static_cast<float>(desc.Width)) / height;
        const float y = lens.y / height - 0.5f;
        const float radius = lens.radius / height;
        g_eye->carried.lens += seconds;
        g_eye->carried.glow = Smooth(g_eye->carried.lens / 0.2f);
        Describe(desc, spec, StrongOf(lens.module), thermal ? Mode::Thermal : Mode::NightVision, look.sightPalette, radius, x, y, g_eye->carried.glow, 1.0f, seconds);
        g_constants.power[0] *= Brightness(look.sightGain, thermal);
        g_constants.centre = {x, y, 0.0f, radius};
        g_constants.eye = {1.0f, 0.015f, 1.0f, 0.0f};
        g_constants.slow = {};
        g_constants.work = {0.0f, 0.0f, 0.0f, 1.0f};
        // The scope's own glass bows the picture and is round: the core's picture fills it.
        g_constants.optics[1] = 0.0f;
        g_constants.box = {9.0f, 9.0f, 0.0f, 9.0f};
        g_constants.area = {0.5f + (x - 1.34f * radius) / g_constants.screen[0], 0.5f + y - 1.005f * radius,
                            2.68f * radius / g_constants.screen[0], 2.01f * radius};
        const float reach = lens.radius * 1.03f;
        // The shutter's schedule starts past its first two, as the module has been on all along.
        DrawPicture(device, frame, desc, spec, thermal ? Mode::Thermal : Mode::NightVision, 10.0f + g_eye->carried.lens, seconds,
                    {lens.x - reach, lens.y - reach, lens.x + reach, lens.y + reach}, true);
    }

    struct Letter {
        float x, y, z, rhw;
        D3DCOLOR colour;
        float u, v;
    };

    void AddCell(std::vector<Letter>& to, const Float4& at, const Float4& cell, D3DCOLOR colour) {
        const float height = static_cast<float>(kAtlasHeight + (kIcons + kAtlasWidth / kIconWidth - 1) / (kAtlasWidth / kIconWidth) * kIconHeight);
        constexpr int kCorners[6][2] = {{0, 1}, {2, 1}, {0, 3}, {0, 3}, {2, 1}, {2, 3}};
        for (const auto& [across, down] : kCorners) {
            to.push_back({at[across] - 0.5f, at[down] - 0.5f, 0.0f, 1.0f, colour, cell[across] / kAtlasWidth, cell[down] / height});
        }
    }

    // Text with its top left there, `size` the scale of the atlas's letters. Returns where it ends.
    float AddText(std::vector<Letter>& to, const char* text, float x, float y, float size, D3DCOLOR colour) {
        for (; *text != '\0'; text++) {
            const auto& glyph = kGlyphs[*text > ' ' && *text <= '~' ? *text - ' ' : 0];
            const float width = static_cast<float>(glyph.advance + 2 * kGlyphReach);
            const float left = x - static_cast<float>(kGlyphReach) * size;
            AddCell(to, {left, y, left + width * size, y + static_cast<float>(kGlyphHeight) * size},
                    {static_cast<float>(glyph.x), static_cast<float>(glyph.y), static_cast<float>(glyph.x) + width,
                     static_cast<float>(glyph.y + kGlyphHeight)},
                    colour);
            x += static_cast<float>(glyph.advance) * size;
        }
        return x;
    }

    void DrawLetters(IDirect3DDevice9* device, const std::vector<Letter>& letters, float soft, float icons) {
        if (letters.empty()) {
            return;
        }
        g_constants.stage = {soft, icons};
        device->SetPixelShader(g_shaders[kPicker]);
        device->SetPixelShaderConstantF(0, g_constants.screen.data(), sizeof(Constants) / sizeof(Float4));
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
        device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(letters.size() / 3), letters.data(), sizeof(Letter));
    }

    // The pairs carried, one under another at the right, in the HUD's units: 720 to the screen's height.
    void DrawPicker(IDirect3DDevice9* device, const D3DSURFACE_DESC& desc, const Look& look, float opacity) {
        constexpr float kWidth = 236.0f, kRow = 46.0f, kEdge = 10.0f, kFoot = 26.0f, kIcon = 60.0f;
        const float unit = static_cast<float>(desc.Height) / 720.0f;
        const float half = 0.5f * static_cast<float>(desc.Width);
        // On a wide screen it stays in the middle's sight.
        const float left = half + (std::min)(half, 640.0f * unit) - (kWidth + 48.0f) * unit;
        int rows = 0;
        for (uint32_t bits = look.carried; bits != 0; bits &= bits - 1) {
            rows++;
        }
        const float tall = 2.0f * kEdge + kRow * static_cast<float>(rows) + kFoot;
        const float top = 0.5f * static_cast<float>(desc.Height) - 0.5f * tall * unit;
        const auto plate = [&](float y, float height, float inset, bool chosen) {
            const float wide = kWidth - 2.0f * inset;
            g_constants.stage = {wide, height, opacity, chosen ? 1.0f : 0.0f};
            const float x = left + inset * unit, from = top + y * unit;
            DrawQuad(device, kPlate, {x, from, x + wide * unit, from + height * unit}, {0, 0, wide, height});
        };
        plate(0.0f, tall, 0.0f, false);

        static std::vector<Letter> letters, icons;
        letters.clear();
        icons.clear();
        const auto cream = [&](float share) { return D3DCOLOR_ARGB(static_cast<int>(255.0f * share * opacity), 222, 214, 184); };
        constexpr float kScale = 0.72f;
        float y = kEdge;
        for (size_t i = 0; i < kDevices; i++) {
            const auto device_ = static_cast<Device>(i);
            if ((look.carried & Bit(device_)) == 0) {
                continue;
            }
            const bool chosen = device_ == look.pick;
            if (chosen) {
                plate(y, kRow, 5.0f, true);
            }
            constexpr int kAcross = kAtlasWidth / kIconWidth;
            const float u = static_cast<float>(static_cast<int>(i) % kAcross * kIconWidth);
            const float v = static_cast<float>(kAtlasHeight + static_cast<int>(i) / kAcross * kIconHeight);
            const float iconLeft = left + 16.0f * unit, iconTop = top + (y + 3.0f) * unit;
            AddCell(icons, {iconLeft, iconTop, iconLeft + kIcon * unit, iconTop + kIcon * kIconHeight / kIconWidth * unit},
                    {u, v, u + kIconWidth, v + kIconHeight}, cream(chosen ? 1.0f : 0.6f));
            AddText(letters, SpecOf(device_).label, left + (28.0f + kIcon) * unit,
                    top + (y + 0.5f * kRow - 0.5f * kGlyphHeight * kScale) * unit, kScale * unit, cream(chosen ? 1.0f : 0.62f));
            y += kRow;
        }
        constexpr float kSmall = 0.52f;
        const float foot = top + (y + 5.0f) * unit;
        const float end = AddText(letters, look.dropKey, left + 20.0f * unit, foot, kSmall * unit, cream(1.0f));
        AddText(letters, "Drop", end + 8.0f * unit, foot, kSmall * unit, cream(0.62f));
        Bind(device, {g_atlas, g_noise});
        DrawLetters(device, icons, 0.0f, 1.0f);
        // A letter's edge stays about a pixel wide.
        DrawLetters(device, letters, std::clamp(0.09f / unit, 0.03f, 0.2f), 0.0f);
    }

    // A line in the middle, its top in the HUD's units: the scope module's below the game's own hint, and the name of the pair
    // the game's hand is over below that hand.
    constexpr float kBelowHint = 132.0f, kBelowHand = 592.0f;
    void DrawPrompt(IDirect3DDevice9* device, const D3DSURFACE_DESC& desc, const char* text, float top) {
        constexpr float kScale = 0.62f, kTall = 32.0f;
        const float unit = static_cast<float>(desc.Height) / 720.0f;
        static std::vector<Letter> letters;
        letters.clear();
        const float wide = AddText(letters, text, 0.0f, 0.0f, kScale, 0) + 36.0f;
        letters.clear();
        const float left = 0.5f * (static_cast<float>(desc.Width) - wide * unit);
        g_constants.stage = {wide, kTall, 1.0f, 0.0f};
        DrawQuad(device, kPlate, {left, top * unit, left + wide * unit, (top + kTall) * unit}, {0, 0, wide, kTall});
        AddText(letters, text, left + 18.0f * unit, (top + 0.5f * (kTall - kGlyphHeight * kScale)) * unit, kScale * unit,
                D3DCOLOR_XRGB(222, 214, 184));
        Bind(device, {g_atlas, g_noise});
        DrawLetters(device, letters, std::clamp(0.09f / unit, 0.03f, 0.2f), 0.0f);
    }

    // What this frame shows, settled once before any of it is drawn.
    struct Shown {
        Look look;
        const char* prompt = nullptr;
        float seconds = 0.0f;
        bool worn = false;
    };
    void Restart(Carried& carried) {
        carried.fresh = true;
        carried.coreAt = -1.0f;
        carried.glow = carried.lens = 0.0f;
    }
    Shown Settle() {
        Shown shown;
        {
            const std::lock_guard lock(g_lock);
            shown.look = g_look;
        }
        const Look& look = shown.look;
        shown.seconds = std::clamp(look.seconds - std::exchange(g_seconds, look.seconds), 0.0f, 0.1f);
        g_picker = look.carried == 0 ? 0.0f : std::clamp(g_picker + (look.picking ? shown.seconds : -shown.seconds) / 0.12f, 0.0f, 1.0f);
        shown.prompt = Scope::Prompt();
        shown.worn = look.device < Device::Count && look.lowered > 0.0f;
        g_lens = Scope::FrameLens();
        g_torch = look.torch;
        // The next picture starts afresh, not from what the last one saw.
        if (!shown.worn) {
            Restart(g_goggles.carried);
        }
        if (!Through()) {
            Restart(g_module.carried);
        }
        return shown;
    }

    // Leaves the device as it was, but for `draw`.
    template <class Fn>
    void Apart(IDirect3DDevice9* device, IDirect3DSurface9* frame, Fn draw) {
        if (!Make(device) || FAILED(g_state->Capture())) {
            return;
        }
        D3DSURFACE_DESC desc = {};
        frame->GetDesc(&desc);
        // Whatever part of the frame the game last drew in, this covers all of it.
        device->SetRenderTarget(0, frame);
        SetStates(device);
        draw(desc);
        device->SetRenderTarget(0, frame);
        // Last, as setting a target resets the viewport the block holds.
        g_state->Apply();
    }

    void DrawUnder(IDirect3DDevice9* device, IDirect3DSurface9* frame, const Shown& shown) {
        if (Through()) {
            g_eye = &g_module;
            Apart(device, frame, [&](const D3DSURFACE_DESC& desc) {
                // Goggles show it as any display, in their own colours.
                DrawLens(device, frame, desc, g_lens, shown.look, shown.seconds);
            });
            g_eye = &g_goggles;
        }
    }

    void DrawOver(IDirect3DDevice9* device, IDirect3DSurface9* frame, const Shown& shown) {
        const Device aimed = shown.look.aimed;
        if (g_marked && !(shown.worn && shown.look.mode == Mode::Thermal)) {
            // A thermal module's own; goggles go over it.
            Apart(device, frame, [&](const D3DSURFACE_DESC& desc) {
                g_constants.screen = {static_cast<float>(desc.Width) / static_cast<float>(desc.Height), 1.0f / static_cast<float>(desc.Height)};
                DrawMarks(device, desc);
            });
        }
        if (g_window != nullptr) {
            Apart(device, frame, [&](const D3DSURFACE_DESC& desc) {
                // Goggles that are down show it in their own picture, or they would take it for a light.
                const bool through = shown.worn && shown.look.lowered >= 1.0f;
                RenderSight(device, frame, desc, shown.look.sightPalette, shown.look.sightGain, shown.seconds);
                g_eye = &g_goggles;
                if (g_window != nullptr && !through) {
                    device->SetRenderTarget(0, frame);
                    SetStates(device);
                    DrawSight(device, desc, {1, 1, 1}, 1.0f);
                }
            });
        }
        if (!shown.worn && g_picker <= 0.0f && shown.prompt == nullptr && aimed == kNone) {
            return;
        }
        Apart(device, frame, [&](const D3DSURFACE_DESC& desc) {
            if (shown.worn) {
                DrawGoggles(device, frame, desc, shown.look, shown.seconds);
                device->SetRenderTarget(0, frame);
                SetStates(device);
            }
            device->SetRenderState(D3DRS_COLORWRITEENABLE, 0x7);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            for (const Quad& quad : g_gauge) {
                device->SetPixelShader(quad.shader);
                device->SetPixelShaderConstantF(0, quad.constant.data(), 1);
                device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
                device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad.corners, sizeof(quad.corners[0]));
            }
            if (g_picker > 0.0f) {
                DrawPicker(device, desc, shown.look, g_picker);
            }
            if (shown.prompt != nullptr) {
                DrawPrompt(device, desc, shown.prompt, kBelowHint);
            }
            if (aimed != kNone) {
                DrawPrompt(device, desc, SpecOf(aimed).label, kBelowHand);
            }
        });
    }

    // What the plugin has drawn goes dark with his eyes, as all of the game's did before.
    void DrawClosed(IDirect3DDevice9* device, IDirect3DSurface9* frame, const Shown& shown) {
        const float now = g_masked.exchange(-1.0f);
        g_closedFor = now >= 0.0f ? 0 : g_closedFor + 1;
        // The engine draws ahead, so a frame may be without it in between.
        g_closed = now >= 0.0f ? now : g_closedFor > 2 ? 0.0f : g_closed;
        if (g_closed <= 0.0f || (!shown.worn && !Through() && g_window == nullptr)) {
            return;
        }
        if (static bool said = false; !std::exchange(said, true)) {
            FCSE::Logf("screen: the first blackout, which the goggles go dark with");
        }
        Apart(device, frame, [&](const D3DSURFACE_DESC& desc) {
            const int left = static_cast<int>(255.0f * (1.0f - g_closed) + 0.5f);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
            device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_BLENDFACTOR);
            device->SetRenderState(D3DRS_BLENDFACTOR, D3DCOLOR_ARGB(255, left, left, left));
            DrawQuad(device, kPlate, {0, 0, static_cast<float>(desc.Width), static_cast<float>(desc.Height)}, {0, 0, 1, 1});
        });
    }

    // Where the sight's marks are to go instead of the frame: in thermal alone, once the goggles are down. Null for nowhere.
    IDirect3DSurface9* Marks(IDirect3DDevice9* device, IDirect3DSurface9* frame, const Shown& shown) {
        const bool goggles = shown.worn && shown.look.mode == Mode::Thermal && shown.look.lowered >= 1.0f;
        IDirect3DSurface9* marks = nullptr;
        D3DSURFACE_DESC desc = {};
        frame->GetDesc(&desc);
        if ((goggles || (Through() && g_lens.module == Module::Thermal)) && Make(device) &&
            Ensure(device, g_marks, desc.Width, desc.Height, D3DFMT_A8R8G8B8) && SUCCEEDED(g_marks.texture->GetSurfaceLevel(0, &marks))) {
            device->ColorFill(marks, nullptr, 0);
        }
        return marks;
    }

    // The pass that finishes the picture is the one into the back buffer with no depth bound; the interface is
    // drawn after it.
    IDirect3DSurface9* FinishedFrame(IDirect3DDevice9* device) {
        IDirect3DSurface9* target = nullptr;
        IDirect3DSurface9* backBuffer = nullptr;
        IDirect3DSurface9* depth = nullptr;
        device->GetRenderTarget(0, &target);
        device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer);
        device->GetDepthStencilSurface(&depth);
        if (target != backBuffer || depth != nullptr) {
            Release(target);
        }
        Release(backBuffer);
        Release(depth);
        return target;
    }

    HRESULT __fastcall EndSceneDetour(void* self, void* unused) {
        IDirect3DDevice9* device = Field<IDirect3DDevice9*>(self, kDevice);
        if (device == nullptr || device->TestCooperativeLevel() != D3D_OK) {
            return g_originalEndScene(self, unused);
        }
        Heat::PassEnded(device);
        IDirect3DSurface9* frame = FinishedFrame(device);
        if (frame == nullptr) {
            return g_originalEndScene(self, unused);
        }
        const Shown shown = Settle();
        // Aiming Overhaul draws its reticle in its own hook on this pass: over a scope's picture, which goes on
        // first, but before the wearer's goggles, which go on after it in a scene of their own.
        g_marked = false;
        DrawUnder(device, frame, shown);
        IDirect3DSurface9* marks = Marks(device, frame, shown);
        Scope::CatchReticle(marks);
        DropGauge();
        g_slow = {};
        g_covered = shown.worn ? shown.look.lowered : 0.0f;
        const HRESULT ended = g_originalEndScene(self, unused);
        g_covered = 0.0f;
        g_marked = Scope::CatchReticle(nullptr);
        g_window = Scope::FrameWindow(g_onGun);
        if (g_window == nullptr) {
            Restart(g_sight.carried);
        }
        Release(marks);
        if (SUCCEEDED(device->BeginScene())) {
            DrawOver(device, frame, shown);
            DrawClosed(device, frame, shown);
            device->EndScene();
        }
        Release(frame);
        return ended;
    }

    bool __fastcall ResetDetour(void* self, void* unused) {
        ReleaseAll();
        Heat::Reset();
        Goggles::Reset();
        return g_originalReset(self, unused);
    }
}

bool NightVision::Screen::Install() {
    // Without the reset's hook the effect's objects would make the device's reset fail.
    if (!Hook(g_reset, &ResetDetour, &g_originalReset) || !Hook(g_endScene, &EndSceneDetour, &g_originalEndScene)) {
        FCSE::Logf("screen: the frame cannot be hooked, so the goggles show nothing");
        return false;
    }
    if (!g_settings || !g_allSettings || !Hook(g_mask, &MaskDetour, &g_originalMask)) {
        FCSE::Logf("screen: the game's colour mask cannot be hooked, so the goggles stay bright as he blacks out");
    }
    return true;
}

bool NightVision::Screen::KeepSlowMotion(IDirect3DDevice9* device, const float (&corners)[4][6]) {
    if (g_covered <= 0.0f) {
        return false;
    }
    Quad quad = {};
    device->GetPixelShaderConstantF(0, quad.constant.data(), 1);
    if (corners[0][4] == 0.0f && corners[0][5] == 0.0f && corners[3][4] == 1.0f && corners[3][5] == 1.0f) {
        // The whole screen's. Until they are down some of that is still seen past them.
        g_slow = {quad.constant[0], quad.constant[1]};
        return g_covered >= 1.0f;
    }
    device->GetPixelShader(&quad.shader);
    std::copy_n(corners[0], 24, quad.corners[0]);
    g_gauge.push_back(quad);
    return true;
}

void NightVision::Screen::Set(const Look& look) {
    const std::lock_guard lock(g_lock);
    g_look = look;
}
