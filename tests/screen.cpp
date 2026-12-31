// Holds the shaders to what Windows allows them, which Wine does not. Built for Windows it then draws the goggles
// over night scenes on a real Direct3D 9 device, through the plugin's own hooks, and saves the pictures:
// screen.exe <directory> [1920 | 3840 | picture.png ...]: at both widths or that one, or over those pictures instead.
#include "shaders/light_blur_ps.h"
#include "shaders/light_eyepiece_ps.h"
#include "shaders/light_halo_ps.h"
#include "shaders/light_meter_ps.h"
#include "shaders/light_ps.h"
#include "shaders/nvg_tube_ps.h"
#include "shaders/picker_plate_ps.h"
#include "shaders/picker_ps.h"
#include "shaders/reticle_ps.h"
#include "shaders/sight_lens_ps.h"
#include "shaders/sight_ps.h"
#include "shaders/thermal_core_ps.h"
#include "shaders/thermal_fusion_ps.h"
#include "shaders/thermal_glass_ps.h"
#include "shaders/thermal_screen_ps.h"

#undef NDEBUG
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Pixel shader 2.a: 512 instructions, 22 temporaries, 32 constants, 16 samplers, 8 texture coordinates, and no
// flow control but predicates. What it does not know it refuses.
template <size_t N>
void HoldToProfile(const char* name, const uint32_t (&code)[N]) {
    assert(code[0] == 0xFFFF0201);
    int slots = 0;
    for (size_t i = 1; i < N;) {
        const uint32_t op = code[i] & 0xFFFF;
        if (op == 0xFFFF) {
            assert(i + 1 == N && slots <= 512);
            std::printf("%s: %d of 512 instructions\n", name, slots);
            return;
        }
        const size_t length = op == 0xFFFE ? code[i] >> 16 & 0x7FFF : code[i] >> 24 & 0xF;
        constexpr uint32_t kComment = 0xFFFE, kDeclare = 31, kDefine = 81;
        if (op != kComment) {
            // Moves and arithmetic, texkill, tex, exp, frc, log, cmp, dp2add, dsx, dsy, texldd, setp and texldl's kin.
            const bool known = op <= 24 || op == 31 || (op >= 32 && op <= 37) || op == 46 || op == 65 || op == 66 || op == 15 ||
                               op == 14 || op == 19 || op == 81 || (op >= 88 && op <= 94);
            assert(known);
            if (op != kDeclare && op != kDefine) {
                // Those that take more than one: lrp, pow, crs, nrm, sincos, dp2add, dsx, dsy and texldd.
                slots += op == 37 ? 8 : op == 32 || op == 36 || op == 93 ? 3 : op == 18 || op == 33 || op == 90 || op == 91 || op == 92 ? 2 : 1;
            }
            const size_t registers = op == kDefine ? 1 : length;
            for (size_t at = i + 1; at <= i + registers; at++) {
                if (op == kDeclare && at == i + 1) {
                    continue;
                }
                const uint32_t token = code[at];
                const uint32_t type = (token >> 28 & 7) | (token >> 8 & 0x18), number = token & 0x7FF;
                constexpr uint32_t kTemporary = 0, kInput = 1, kConstant = 2, kTexture = 3, kSampler = 10;
                assert((type != kTemporary || number < 22) && (type != kInput || number < 2) && (type != kConstant || number < 32) &&
                       (type != kTexture || number < 8) && (type != kSampler || number < 16));
            }
        }
        i += length + 1;
    }
    assert(!"no end");
}

static void CheckShaders() {
    HoldToProfile("light", kLightPsShader);
    HoldToProfile("light_blur", kLightBlurPsShader);
    HoldToProfile("light_eyepiece", kLightEyepiecePsShader);
    HoldToProfile("light_halo", kLightHaloPsShader);
    HoldToProfile("light_meter", kLightMeterPsShader);
    HoldToProfile("nvg_tube", kNvgTubePsShader);
    HoldToProfile("picker", kPickerPsShader);
    HoldToProfile("picker_plate", kPickerPlatePsShader);
    HoldToProfile("reticle", kReticlePsShader);
    HoldToProfile("sight", kSightPsShader);
    HoldToProfile("sight_lens", kSightLensPsShader);
    HoldToProfile("thermal_core", kThermalCorePsShader);
    HoldToProfile("thermal_fusion", kThermalFusionPsShader);
    HoldToProfile("thermal_glass", kThermalGlassPsShader);
    HoldToProfile("thermal_screen", kThermalScreenPsShader);
}

#ifndef _WIN32
int main() { CheckShaders(); }
#else

#include "engine.h"
#include "goggles.h"
#include "handling.h"
#include "heat.h"
#include "scope_frame.h"
#include "scope_rules.h"
#include "screen.h"

#include <d3d9.h>
#include <float.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <numeric>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

using namespace NightVision;

namespace {
    IDirect3DDevice9* g_device = nullptr;
    IDirect3DTexture9* g_near = nullptr;
    std::vector<uint32_t> g_shot; // the last frame's pixels, once one is asked for
    IDirect3DTexture9* g_heat = nullptr;
    IDirect3DTexture9* g_behind = nullptr; // the light behind the gun
    bool g_heatKnown = true;
    int g_passes = 0, g_resets = 0, g_goggles = 0;
    float g_light = 0.0f;
    Screen::Lens g_lens;
    Module g_onGun = Module::None;
    Scope::Window g_window;
    const char* g_prompt = nullptr;

    using EndSceneFn = HRESULT(__fastcall*)(void*, void*);
    using ResetFn = bool(__fastcall*)(void*, void*);
    EndSceneFn g_endScene = nullptr;
    ResetFn g_reset = nullptr;
    alignas(4) uint8_t g_engineDevice[0x40];
    D3DPRESENT_PARAMETERS g_present = {};

    // Aiming Overhaul's hook, below the plugin's: its reticle, black hairlines and posts, goes to the frame or where it is caught.
    IDirect3DTexture9* g_reticle = nullptr;
    IDirect3DSurface9* g_catch = nullptr;
    bool g_caught = false;
    Screen::Lens g_sight; // where it is
    void DrawReticle() {
        IDirect3DStateBlock9* state = nullptr;
        IDirect3DSurface9* frame = nullptr;
        assert(SUCCEEDED(g_device->CreateStateBlock(D3DSBT_ALL, &state)));
        g_device->GetRenderTarget(0, &frame);
        g_device->SetRenderTarget(0, g_catch != nullptr ? g_catch : frame);
        g_caught = g_catch != nullptr;
        for (const auto& [name, value] : {std::pair{D3DRS_ALPHABLENDENABLE, 1ul}, std::pair{D3DRS_SRCBLEND, 0ul + D3DBLEND_ONE},
                                          std::pair{D3DRS_DESTBLEND, 0ul + D3DBLEND_INVSRCALPHA}, std::pair{D3DRS_COLORWRITEENABLE, 0xFul},
                                          std::pair{D3DRS_ZENABLE, 0ul}}) {
            g_device->SetRenderState(name, value);
        }
        g_device->SetPixelShader(nullptr);
        g_device->SetVertexShader(nullptr);
        g_device->SetTexture(0, g_reticle);
        g_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        g_device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        g_device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        g_device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        const float left = g_sight.x - g_sight.radius - 0.5f, top = g_sight.y - g_sight.radius - 0.5f, side = 2.0f * g_sight.radius;
        const float quad[4][6] = {{left, top, 0, 1, 0, 0}, {left + side, top, 0, 1, 1, 0}, {left, top + side, 0, 1, 0, 1}, {left + side, top + side, 0, 1, 1, 1}};
        g_device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        g_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
        g_device->SetRenderTarget(0, frame);
        state->Apply();
        state->Release();
        frame->Release();
    }
    // Bullet Time's, likewise: its tint, here a plain red, and its gauge, a blue bar, unless the plugin keeps them.
    IDirect3DPixelShader9* g_plain = nullptr;
    float g_slow = 0.0f;
    int g_kept = 0;
    void DrawSlow() {
        const float width = static_cast<float>(g_present.BackBufferWidth), height = static_cast<float>(g_present.BackBufferHeight);
        const float bar[4] = {0.4f * width, 0.93f * height, 0.6f * width, 0.96f * height}, all[4] = {0, 0, width, height};
        const float tint[4] = {g_slow, 0, 0, 0}, blue[4] = {0, 0, 1, 1};
        IDirect3DPixelShader9* had = nullptr;
        D3DVIEWPORT9 viewport = {};
        g_device->GetPixelShader(&had);
        g_device->GetViewport(&viewport);
        const D3DVIEWPORT9 whole = {0, 0, g_present.BackBufferWidth, g_present.BackBufferHeight, 0.0f, 1.0f};
        g_device->SetViewport(&whole);
        g_device->SetPixelShader(g_plain);
        g_device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        g_kept = 0;
        for (const auto& [at, colour, u] : {std::tuple{all, tint, 0.0f}, std::tuple{bar, blue, -38.0f}}) {
            const float quad[4][6] = {{at[0], at[1], 0, 1, u, u}, {at[2], at[1], 0, 1, 1, u}, {at[0], at[3], 0, 1, u, 1}, {at[2], at[3], 0, 1, 1, 1}};
            g_device->SetPixelShaderConstantF(0, colour, 1);
            if (Screen::KeepSlowMotion(g_device, quad)) {
                g_kept++;
            } else {
                g_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
            }
        }
        g_device->SetPixelShader(had);
        g_device->SetViewport(&viewport);
        if (had != nullptr) {
            had->Release();
        }
    }
    HRESULT __fastcall EngineEndScene(void*, void*) {
        if (g_reticle != nullptr) {
            DrawReticle();
        }
        if (g_slow > 0.0f) {
            DrawSlow();
        }
        return g_device->EndScene();
    }
    bool __fastcall EngineReset(void*, void*) { return SUCCEEDED(g_device->Reset(&g_present)); }

    // The engine's two functions, by the addresses the plugin asks for.
    constexpr uintptr_t kResetAt = 0x10422630, kEndSceneAt = 0x10422510;
    // The colour mask, and where the engine keeps how it is to be drawn: by its number.
    constexpr uintptr_t kMaskAt = 0x103DEBC0;
    using MaskFn = bool(__fastcall*)(void*, void*, void*, const uint8_t*, void*, void*);
    MaskFn g_mask = nullptr;
    int g_masks = 0;
    bool __fastcall EngineMask(void*, void*, void*, const uint8_t*, void*, void*) { return ++g_masks > 0; }
    alignas(16) uint8_t g_maskSettings[0x60];
    const uint8_t* __fastcall EngineSettings(void*, void*, const uint32_t* number) {
        assert(*number == 7);
        return g_maskSettings;
    }
    void Mask(float red, float green, float blue, float share, uint32_t blend, const void* texture = nullptr) {
        const uint32_t settings[] = {0, 0, 7};
        const float colour[] = {red, green, blue, share};
        std::copy_n(colour, 4, &Field<float>(g_maskSettings, 0x20));
        Field<uint32_t>(g_maskSettings, 0x48) = blend;
        Field<const void*>(g_maskSettings, 0x50) = texture;
        const int before = g_masks;
        assert(g_mask(nullptr, nullptr, nullptr, reinterpret_cast<const uint8_t*>(settings), nullptr, nullptr) && g_masks == before + 1);
    }

    uintptr_t Resolve(FCSE_GameBuild, uint32_t rva) {
        return rva == 0x449550 ? reinterpret_cast<uintptr_t>(&EngineSettings) : 0x10000000 + rva;
    }
    uintptr_t FindPattern(const char*, uint32_t* count) {
        if (count != nullptr) {
            *count = 1;
        }
        return kEndSceneAt;
    }
    bool HookFn(void* target, void* detour, void** original) {
        const auto at = reinterpret_cast<uintptr_t>(target);
        assert(at == kResetAt || at == kEndSceneAt || at == kMaskAt);
        if (at == kMaskAt) {
            g_mask = reinterpret_cast<MaskFn>(detour);
            *original = reinterpret_cast<void*>(&EngineMask);
            return true;
        }
        if (at == kResetAt) {
            g_reset = reinterpret_cast<ResetFn>(detour);
            *original = reinterpret_cast<void*>(&EngineReset);
        } else {
            g_endScene = reinterpret_cast<EndSceneFn>(detour);
            *original = reinterpret_cast<void*>(&EngineEndScene);
        }
        return true;
    }
    void Log(const char* line) {
        std::printf("log: %s\n", line);
        assert(std::strstr(line, "the first blackout") != nullptr && "but for that, the plugin logs only what went wrong");
    }

    template <class T>
    void Release(T*& object) {
        if (object != nullptr) {
            object->Release();
            object = nullptr;
        }
    }

    // --- the scenes, drawn by hand: colour, and how warm each pixel is ---
    struct Pixel {
        float r = 0, g = 0, b = 0, heat = 0;
    };
    float Mix(float a, float b, float t) { return a + (b - a) * t; }
    float Length(float x, float y) { return std::sqrt(x * x + y * y); }
    float Smooth(float a, float b, float x) {
        x = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }
    float Hash(int x, int y) {
        uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
        h = (h ^ h >> 13) * 1274126177u;
        return static_cast<float>((h ^ h >> 16) & 0xFFFF) / 65535.0f;
    }
    float Noise(float x, float y) {
        const int ix = static_cast<int>(x + 4096.0f) - 4096, iy = static_cast<int>(y + 4096.0f) - 4096;
        const float fx = Smooth(0, 1, x - static_cast<float>(ix)), fy = Smooth(0, 1, y - static_cast<float>(iy));
        return Mix(Mix(Hash(ix, iy), Hash(ix + 1, iy), fx), Mix(Hash(ix, iy + 1), Hash(ix + 1, iy + 1), fx), fy);
    }
    float Fractal(float x, float y) {
        return 0.5f * Noise(x, y) + 0.25f * Noise(x * 2.1f, y * 2.1f) + 0.15f * Noise(x * 4.3f, y * 4.3f) + 0.1f * Noise(x * 9.1f, y * 9.1f);
    }
    // A standing man, his feet at (x, y) and `tall` high: how far inside him a point is.
    float Man(float px, float py, float x, float y, float tall) {
        const float u = (px - x) / tall, v = (y - py) / tall;
        const auto limb = [&](float ax, float ay, float bx, float by, float thick) {
            const float dx = bx - ax, dy = by - ay;
            const float t = std::clamp(((u - ax) * dx + (v - ay) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
            return thick - Length(u - ax - dx * t, v - ay - dy * t);
        };
        return (std::max)({limb(-0.07f, 0.03f, -0.05f, 0.48f, 0.045f), limb(0.08f, 0.03f, 0.05f, 0.48f, 0.045f),
                           limb(0.0f, 0.52f, 0.0f, 0.76f, 0.095f), limb(-0.12f, 0.76f, -0.14f, 0.50f, 0.032f),
                           limb(0.12f, 0.76f, 0.02f, 0.62f, 0.032f), limb(0.0f, 0.91f, 0.0f, 0.93f, 0.06f)});
    }

    enum Scene { kLandscape, kLamp, kFire, kPerson, kDay, kTorch };
    // At a place in screen heights from the middle.
    Pixel Draw(Scene scene, float x, float y) {
        const float light = scene == kDay ? 9.0f : 1.0f;
        const float ridge = 0.02f - 0.10f * Fractal(x * 1.7f + 9.0f, 1.0f);
        Pixel p;
        // The sky, lighter low down, with stars.
        const float low = Smooth(-0.6f, 0.0f, y);
        p = {0.035f + 0.03f * low, 0.045f + 0.04f * low, 0.075f + 0.055f * low, 0.05f + 0.06f * low};
        const int sx = static_cast<int>(std::floor(x * 260.0f)), sy = static_cast<int>(std::floor(y * 260.0f));
        if (scene != kDay && Hash(sx, sy) > 0.9965f) {
            const float bright = 0.6f * Hash(sx + 7, sy);
            p.r += bright, p.g += bright, p.b += bright;
        }
        float depth = 1.0f;
        if (y > ridge) {
            const float grain = Fractal(x * 14.0f, y * 14.0f);
            p = {0.030f + 0.02f * grain, 0.036f + 0.022f * grain, 0.045f + 0.02f * grain, 0.20f + 0.04f * grain};
        }
        const float ground = 0.06f + 0.015f * Noise(x * 3.0f, 4.0f);
        if (y > ground) {
            depth = 0.06f / (y - ground + 0.06f);
            const float scale = 26.0f * depth;
            const float grain = Fractal(x * scale + 40.0f, 60.0f * depth * 4.0f);
            const float grass = Noise(x * scale * 7.0f, y * 30.0f);
            p = {0.045f + 0.06f * grain, 0.055f + 0.07f * grain + 0.03f * grass, 0.045f + 0.035f * grain, 0.24f + 0.10f * grain};
        }
        // Trees, a hut and a track's edge.
        for (const auto& [tx, size] : {std::pair{-0.62f, 0.34f}, std::pair{0.78f, 0.42f}, std::pair{-1.05f, 0.5f}}) {
            const float trunk = std::fabs(x - tx - 0.012f * std::sin(y * 20.0f));
            const float crown = Length((x - tx) / 1.5f, y - (0.09f - size)) - 0.15f * size / 0.34f * (0.7f + 0.6f * Fractal(x * 11.0f, y * 11.0f));
            if ((trunk < 0.010f && y < 0.10f && y > 0.09f - size) || crown < 0.0f) {
                const float leaf = Noise(x * 90.0f, y * 90.0f);
                p = crown < 0.0f ? Pixel{0.020f + 0.03f * leaf, 0.040f + 0.055f * leaf, 0.022f + 0.02f * leaf, 0.26f}
                                 : Pixel{0.035f, 0.032f, 0.03f, 0.27f};
            }
        }
        const float hx = x - 0.36f, wall = 0.15f;
        if (std::fabs(hx) < wall && y > -0.10f && y < 0.12f) {
            const float line = std::fmod(std::fabs(hx) * 60.0f, 1.0f) < 0.12f ? 0.7f : 1.0f;
            p = {0.085f * line, 0.075f * line, 0.065f * line, 0.31f};
            if (std::fabs(hx + 0.05f) < 0.032f && y > -0.02f) {
                p = {0.012f, 0.012f, 0.014f, 0.34f};
            }
        }
        if (y < -0.10f && y > -0.10f - 0.09f * (1.0f - std::fabs(hx) / 0.19f)) {
            const float straw = Noise(x * 120.0f, y * 24.0f);
            p = {0.06f + 0.05f * straw, 0.055f + 0.045f * straw, 0.04f + 0.03f * straw, 0.22f};
        }
        // A flashlight's beam as the game has it, which makes what it falls on some forty times as bright to a tube.
        const float beam = scene == kTorch && y > ridge ? Mix(1.0f, 5.4f, Smooth(0.36f, 0.12f, Length(x, y))) : 1.0f;
        p.r *= light * beam, p.g *= light * beam, p.b *= light * beam;

        // A light at a place: its glow in the air, on what is about it, and itself.
        const auto shine = [&](float lx, float ly, float size, float reach, float r, float g, float b, float heat) {
            const float distance = Length(x - lx, y - ly);
            const float lit = std::exp(-distance / reach);
            p.r += lit * r * (0.10f + 2.2f * p.r), p.g += lit * g * (0.10f + 2.2f * p.g), p.b += lit * b * (0.10f + 2.2f * p.b);
            const float core = Smooth(size, size * 0.6f, distance);
            p = {Mix(p.r, r * 1.2f, core), Mix(p.g, g * 1.2f, core), Mix(p.b, b * 1.2f, core), Mix(p.heat, heat, core)};
        };
        if (scene == kLamp) {
            shine(0.36f, -0.06f, 0.012f, 0.16f, 1.0f, 0.86f, 0.55f, 0.9f);
            shine(-0.33f, 0.05f, 0.006f, 0.07f, 1.0f, 0.95f, 0.8f, 0.8f);
        }
        if (scene == kFire) {
            shine(-0.12f, 0.19f, 0.001f, 0.24f, 1.0f, 0.5f, 0.18f, 1.0f);
            const float up = (0.215f - y) / 0.13f;
            const float wide = 0.05f * (1.0f - up) * (0.6f + 0.8f * Noise(x * 40.0f, y * 30.0f));
            if (up > 0.0f && up < 1.0f && std::fabs(x + 0.12f + 0.02f * std::sin(y * 60.0f) * up) < wide) {
                p = {1.0f, 0.75f - 0.45f * up, 0.25f - 0.2f * up, 1.0f};
            }
            if (Man(x, y, 0.06f, 0.24f, 0.27f) > 0.0f) {
                p = {0.26f - 0.9f * (x - 0.02f), 0.14f - 0.5f * (x - 0.02f), 0.07f, 0.88f};
            }
        }
        const auto man = [&](float mx, float my, float tall) {
            const float in = Man(x, y, mx, my, tall);
            if (in > 0.0f) {
                const float v = (my - y) / tall;
                const float skin = v > 0.86f ? 1.0f : 0.0f;
                const float fold = 0.7f + 0.6f * Noise(x * 70.0f / tall * 0.4f, y * 50.0f / tall * 0.3f);
                p = {(0.055f + 0.03f * skin) * fold * light, (0.055f + 0.012f * skin) * fold * light, 0.045f * fold * light,
                     0.74f + 0.24f * skin + 0.05f * fold - 0.12f * Smooth(0.02f, 0.0f, in)};
            }
        };
        if (scene == kPerson || scene == kDay) {
            man(-0.08f, 0.34f, 0.46f);
        }
        if (scene != kFire) {
            man(0.13f, 0.13f, 0.12f);
            man(-0.42f, 0.10f, 0.07f);
        }
        return p;
    }

    struct Images {
        IDirect3DTexture9* picture = nullptr;
        IDirect3DTexture9* heat = nullptr;
    };
    Images Paint(Scene scene, UINT width, UINT height) {
        Images images;
        D3DLOCKED_RECT colour = {}, warmth = {};
        assert(SUCCEEDED(g_device->CreateTexture(width, height, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_MANAGED, &images.picture, nullptr)));
        assert(SUCCEEDED(g_device->CreateTexture(width, height, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_MANAGED, &images.heat, nullptr)));
        images.picture->LockRect(0, &colour, nullptr, 0);
        images.heat->LockRect(0, &warmth, nullptr, 0);
        const auto paint = [&](UINT row) {
            auto* out = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(colour.pBits) + row * colour.Pitch);
            auto* hot = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(warmth.pBits) + row * warmth.Pitch);
            for (UINT column = 0; column < width; column++) {
                const float x = (static_cast<float>(column) + 0.5f - 0.5f * static_cast<float>(width)) / static_cast<float>(height);
                const Pixel p = Draw(scene, x, (static_cast<float>(row) + 0.5f) / static_cast<float>(height) - 0.5f);
                const auto byte = [](float v) { return static_cast<int>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
                out[column] = D3DCOLOR_XRGB(byte(p.r), byte(p.g), byte(p.b));
                hot[column] = D3DCOLOR_XRGB(byte(p.heat), byte(p.heat > 0.45f ? p.heat - 0.27f : 0.0f), 0);
            }
        };
        // Most of the test's time goes here, so every core paints.
        std::atomic<UINT> next = 0;
        std::vector<std::thread> painters;
        for (unsigned i = 0; i < (std::max)(std::thread::hardware_concurrency(), 1u); i++) {
            painters.emplace_back([&] {
                _controlfp(_PC_24, _MCW_PC); // as Direct3D has set the main thread's
                for (UINT row = next++; row < height; row = next++) {
                    paint(row);
                }
            });
        }
        for (std::thread& painter : painters) {
            painter.join();
        }
        images.heat->UnlockRect(0);
        images.picture->UnlockRect(0);
        return images;
    }

    void Quad(float width, float height) {
        const struct {
            float x, y, z, rhw, u, v;
        } quad[4] = {{-0.5f, -0.5f, 0, 1, 0, 0}, {width - 0.5f, -0.5f, 0, 1, 1, 0}, {-0.5f, height - 0.5f, 0, 1, 0, 1},
                     {width - 0.5f, height - 0.5f, 0, 1, 1, 1}};
        g_device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        g_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
    }

    // One frame as the engine ends it: the picture into the back buffer with no depth, then the plugin's hook.
    void Frame(IDirect3DTexture9* picture) {
        g_shot.clear();
        const float width = static_cast<float>(g_present.BackBufferWidth), height = static_cast<float>(g_present.BackBufferHeight);
        g_device->BeginScene();
        g_device->SetPixelShader(nullptr);
        g_device->SetTexture(0, picture);
        g_device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        g_device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        g_device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        g_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        Quad(width, height);
        // What it finds on the device it leaves there.
        const D3DVIEWPORT9 mine = {3, 5, 77, 99, 0.25f, 0.5f};
        g_device->SetViewport(&mine);
        g_device->SetRenderState(D3DRS_ZFUNC, D3DCMP_GREATER);
        assert(SUCCEEDED(g_endScene(g_engineDevice, nullptr)));
        D3DVIEWPORT9 now = {};
        g_device->GetViewport(&now);
        IDirect3DBaseTexture9* bound = nullptr;
        IDirect3DSurface9 *target = nullptr, *back = nullptr;
        g_device->GetTexture(0, &bound);
        g_device->GetRenderTarget(0, &target);
        g_device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
        assert(std::equal(&mine.X, &mine.X + 4, &now.X) && bound == picture && target == back);
        Release(bound);
        Release(target);
        Release(back);
        const D3DVIEWPORT9 whole = {0, 0, g_present.BackBufferWidth, g_present.BackBufferHeight, 0.0f, 1.0f};
        g_device->SetViewport(&whole);
    }

    // The last frame is fetched once, for as many of its pixels as are asked for.
    uint32_t PixelAt(UINT x, UINT y) {
        if (g_shot.empty()) {
            IDirect3DSurface9 *back = nullptr, *read = nullptr;
            g_device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
            assert(SUCCEEDED(g_device->CreateOffscreenPlainSurface(g_present.BackBufferWidth, g_present.BackBufferHeight,
                                                                   g_present.BackBufferFormat, D3DPOOL_SYSTEMMEM, &read, nullptr)) &&
                   SUCCEEDED(g_device->GetRenderTargetData(back, read)));
            D3DLOCKED_RECT rows = {};
            read->LockRect(&rows, nullptr, D3DLOCK_READONLY);
            for (UINT row = 0; row < g_present.BackBufferHeight; row++) {
                const auto* from = reinterpret_cast<const uint32_t*>(static_cast<uint8_t*>(rows.pBits) + row * rows.Pitch);
                g_shot.insert(g_shot.end(), from, from + g_present.BackBufferWidth);
            }
            read->UnlockRect();
            Release(read);
            Release(back);
        }
        return g_shot[y * g_present.BackBufferWidth + x] & 0xFFFFFF;
    }

    void Save(const std::string& path) {
        using SaveFn = HRESULT(WINAPI*)(const char*, int, IDirect3DSurface9*, const void*, const RECT*);
        static const auto save = reinterpret_cast<SaveFn>(
            reinterpret_cast<void*>(GetProcAddress(LoadLibraryA("d3dx9_36.dll"), "D3DXSaveSurfaceToFileA")));
        IDirect3DSurface9* back = nullptr;
        g_device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
        constexpr int kPng = 3;
        assert(save != nullptr && SUCCEEDED(save(path.c_str(), kPng, back, nullptr, nullptr)));
        Release(back);
    }

    float g_seconds = 1.0f;
    // `seconds` of frames at 60 a second, the look told how far through it is, and the last one saved.
    void Run(const std::string& path, const Images& images, float seconds, Screen::Look look,
             const std::function<void(Screen::Look&, float)>& change = {}) {
        // The pair comes off between two looks, so none starts from another's picture.
        Screen::Set({});
        Frame(images.picture);
        g_heat = g_heatKnown ? images.heat : nullptr;
        for (float at = 1.0f / 60.0f; at <= seconds; at += 1.0f / 60.0f) {
            look.seconds = g_seconds += 1.0f / 60.0f;
            look.on += 1.0f / 60.0f;
            if (change) {
                change(look, at);
            }
            Screen::Set(look);
            Frame(images.picture);
        }
        Save(path);
    }

    // Microseconds for one frame, the middle one of 60, less what the scene's own drawing takes.
    void Time(const char* name, const Images& images, const Screen::Look& worn) {
        IDirect3DQuery9 *start = nullptr, *stop = nullptr, *rate = nullptr;
        g_device->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &start);
        g_device->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &stop);
        g_device->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ, &rate);
        if (start == nullptr || stop == nullptr || rate == nullptr) {
            std::printf("%s: this device has no clock\n", name);
        } else {
            double spent[2] = {}, ours[2] = {};
            for (int with = 0; with < 2; with++) {
                std::vector<double> each, called;
                Screen::Look look = with ? worn : Screen::Look{};
                for (int i = 0; i < 60; i++) {
                    look.seconds = g_seconds += 1.0f / 60.0f;
                    look.on += 1.0f / 60.0f;
                    Screen::Set(look);
                    uint64_t from = 0, to = 0, frequency = 1;
                    rate->Issue(D3DISSUE_END);
                    start->Issue(D3DISSUE_END);
                    LARGE_INTEGER before = {}, after = {}, second = {};
                    QueryPerformanceFrequency(&second);
                    QueryPerformanceCounter(&before);
                    Frame(images.picture);
                    QueryPerformanceCounter(&after);
                    called.push_back(1e6 * static_cast<double>(after.QuadPart - before.QuadPart) / static_cast<double>(second.QuadPart));
                    stop->Issue(D3DISSUE_END);
                    while (stop->GetData(&to, sizeof(to), D3DGETDATA_FLUSH) == S_FALSE) {
                    }
                    start->GetData(&from, sizeof(from), 0);
                    rate->GetData(&frequency, sizeof(frequency), D3DGETDATA_FLUSH);
                    each.push_back(1e6 * static_cast<double>(to - from) / static_cast<double>(frequency));
                }
                std::nth_element(each.begin(), each.begin() + 30, each.end());
                std::nth_element(called.begin(), called.begin() + 30, called.end());
                spent[with] = each[30];
                ours[with] = called[30];
            }
            std::printf("%s: %.0f us of the card's time, %.0f of the processor's\n", name, spent[1] - spent[0], ours[1] - ours[0]);
        }
        Release(start);
        Release(stop);
        Release(rate);
    }
}

// The other modules, as far as the screen calls them.
void Heat::PassEnded(IDirect3DDevice9* device) { g_passes += device == g_device; }
void Heat::Reset() { g_resets++; }
IDirect3DTexture9* Heat::Texture(IDirect3DDevice9* device, const Screen::Lens&) { return device == g_device ? g_heat : nullptr; }
IDirect3DTexture9* Heat::WithoutGun() { return g_heat; }
IDirect3DTexture9* Heat::LightWithoutGun() { return g_behind; }
IDirect3DTexture9* Heat::Near() { return g_near; }
Screen::Lens Scope::FrameLens() { return g_lens; }
const Scope::Window* Scope::FrameWindow(Module& sight) {
    sight = g_onGun;
    return IsSight(sight) ? &g_window : nullptr;
}
bool Scope::CatchReticle(IDirect3DSurface9* into) {
    g_catch = into;
    return std::exchange(g_caught, false);
}
const char* Scope::Prompt() { return g_prompt; }
#ifndef REAL_GOGGLES
void Goggles::Draw(IDirect3DDevice9*, unsigned width, unsigned, Device, float, float light) {
    g_goggles += width == g_present.BackBufferWidth;
    g_light = light;
}
void Goggles::Reset() { g_resets++; }
#endif

int main(int argc, char** argv) {
    CheckShaders();
    assert(argc >= 2);
    const std::string to = std::string(argv[1]) + "/";
    const unsigned only = argc == 3 ? static_cast<unsigned>(std::atoi(argv[2])) : 0;
    // "3840:2" is the second of the four parts of that size, which run side by side; without it all of them.
    const char* const colon = argc == 3 ? std::strchr(argv[2], ':') : nullptr;
    const auto part = [&](int which) { return colon == nullptr || std::atoi(colon + 1) == which; };
    const int pictures = only != 0 ? 0 : argc - 2;

    static FCSE_PluginAPI api = {};
    api.apiVersion = FCSE_API_VERSION;
    api.gameBuild = FCSE_GAME_BUILD_103_UPLAY;
    api.Log = &Log;
    api.ResolveFrom = &Resolve;
    api.FindPattern = &FindPattern;
    api.Hook = &HookFn;
    assert(FCSE::Bind(&api) && Screen::Install() && g_endScene != nullptr && g_reset != nullptr && g_mask != nullptr);

    IDirect3D9* direct3d = Direct3DCreate9(D3D_SDK_VERSION);
    const HWND window = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    assert(direct3d != nullptr && window != nullptr);
    g_present.BackBufferWidth = 1920;
    g_present.BackBufferHeight = 1080;
    g_present.BackBufferFormat = D3DFMT_A8R8G8B8;
    g_present.BackBufferCount = 1;
    g_present.SwapEffect = D3DSWAPEFFECT_DISCARD;
    g_present.hDeviceWindow = window;
    g_present.Windowed = TRUE;
    g_present.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    assert(SUCCEEDED(direct3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &g_present, &g_device)));
    Field<IDirect3DDevice9*>(g_engineDevice, 0x38) = g_device;

    // All that is made on first use, which is in the middle of play.
    LARGE_INTEGER before = {}, after = {}, second = {};
    QueryPerformanceFrequency(&second);
    Screen::Look first;
    first.device = Device::Gen1;
    first.lowered = 0.1f;
    Screen::Set(first);
    QueryPerformanceCounter(&before);
    Frame(nullptr);
    QueryPerformanceCounter(&after);
    std::printf("the first frame: %.0f ms\n", 1e3 * static_cast<double>(after.QuadPart - before.QuadPart) / static_cast<double>(second.QuadPart));

    const auto wear = [](Device device, Mode mode = Mode::NightVision, Palette palette = Palette::WhiteHot) {
        Screen::Look look;
        look.device = device;
        look.lowered = 1.0f;
        look.mode = (SpecOf(device).modes & Has(mode)) != 0 ? mode : Mode::Thermal;
        look.palette = palette;
        look.on = 6.5f; // past its warming and its first shutters
        return look;
    };
    const char* const names[kDevices] = {"gen1", "gen2", "gen3", "gen3dual", "thermallow", "thermalhigh", "fusion"};
    const char* const scenes[] = {"landscape", "lamp", "fire", "person", "day", "torch"};

    for (const auto& [width, height] : {std::pair{1920u, 1080u}, std::pair{3840u, 1600u}}) {
        if (pictures > 0) {
            break;
        }
        if (only != 0 && width != only) {
            continue;
        }
        if (width != g_present.BackBufferWidth) {
            g_present.BackBufferWidth = width;
            g_present.BackBufferHeight = height;
            const int resets = g_resets;
            // It fails while anything of the plugin's is still held.
            assert(g_reset(g_engineDevice, nullptr) && g_resets >= resets + 1);
        }
        const std::string size = "-" + std::to_string(width);
        std::vector<Images> images;
        for (int scene = kLandscape; scene <= (width == 1920 ? kTorch : kLamp); scene++) {
            images.push_back(Paint(static_cast<Scene>(scene), width, height));
            for (size_t i = 0; part(1) && i < kDevices; i++) {
                Screen::Look look = wear(static_cast<Device>(i));
                look.torch = scene == kTorch ? 1.0f : 0.0f;
                Run(to + names[i] + "-" + scenes[scene] + size + ".png", images.back(), 2.5f, look);
            }
        }
        for (int i = kLandscape; part(1) && i < static_cast<int>(images.size()); i++) {
            Run(to + "eye-" + scenes[i] + size + ".png", images[i], 0.02f, {});
        }
        const Images& scene = images[kLamp];
        int lit[4] = {};
        if (part(2)) {
            for (const Device device : {Device::Gen1, Device::Gen3Dual, Device::ThermalHigh}) {
                const std::string name = to + "swing-" + names[static_cast<size_t>(device)];
                const float flip = HandlingOf(device).flip;
                const auto swing = [&](Screen::Look& look, float at) {
                    look.lowered = (std::min)(at / flip, 1.0f);
                    look.on = (std::max)(at - Screen::kSwitch * flip, 0.0f);
                };
                for (const auto& [part, seconds] : {std::pair{"-25", 0.25f}, std::pair{"-50", 0.5f}, std::pair{"-75", 0.75f}}) {
                    Run(name + part + size + ".png", scene, seconds * flip + 0.001f, wear(device), swing);
                if (device == Device::ThermalHigh && seconds == 0.5f) {
                    // Its picture comes down with it: no row of it is drawn out over those above.
                    int same = 0, longest = 0;
                    uint32_t before = 0;
                    for (UINT y = 4; y < height / 8; y++) {
                        const uint32_t pixel = PixelAt(width / 2 + 7, y);
                        same = pixel == before ? same + 1 : 0;
                        longest = (std::max)(longest, same);
                        before = pixel;
                    }
                    std::printf("  on its way down: %d rows alike of %u\n", longest, height / 8);
                    assert(longest < static_cast<int>(height / 30));
                }
                }
                Run(name + "-up50" + size + ".png", scene, 1.0f + 0.5f * flip, wear(device), [&](Screen::Look& look, float at) {
                    look.lowered = (std::min)(1.0f - (at - 1.0f) / flip, 1.0f);
                    look.on = look.lowered >= Screen::kSwitch ? look.on : 0.0f;
                });
            }
            const char* const palettes[] = {"whitehot", "blackhot", "redhot", "ironbow"};
            for (int i = 0; i < 4; i++) {
                Run(to + "palette-" + palettes[i] + size + ".png", images[width == 1920 ? kFire : kLamp], 2.0f,
                    wear(Device::ThermalHigh, Mode::Thermal, static_cast<Palette>(i)));
            }
            Run(to + "fused" + size + ".png", images[width == 1920 ? kPerson : kLamp], 2.0f, wear(Device::Fusion, Mode::Fusion));
            for (const Module module : {Module::NightVision, Module::Thermal}) {
                g_lens = {module, 0.5f * static_cast<float>(width), 0.5f * static_cast<float>(height), 0.175f * static_cast<float>(height)};
                Run(to + (module == Module::Thermal ? "lens-thermal" : "lens-nvg") + size + ".png", scene, 1.5f, {});
            }
            // Round the lens the picture is untouched.
            Frame(scene.picture);
            const uint32_t inside = PixelAt(width / 2, height / 2), outside = PixelAt(width / 2, height / 4);
            g_lens = {};
            Frame(scene.picture);
            assert(inside != PixelAt(width / 2, height / 2) && outside == PixelAt(width / 2, height / 4));
        }
        if (part(3)) {
            // Through the goggles the module's picture is still there, in the goggles' own colours, and only in the lens.
            const struct {
                const char* name;
                Device device;
                Mode mode;
                Module module;
            } both[] = {{"gen1-thermal", Device::Gen1, Mode::NightVision, Module::Thermal},
                        {"gen3dual-thermal", Device::Gen3Dual, Mode::NightVision, Module::Thermal},
                        {"gen3dual-nvg", Device::Gen3Dual, Mode::NightVision, Module::NightVision},
                        {"thermalhigh-nvg", Device::ThermalHigh, Mode::Thermal, Module::NightVision},
                        {"thermalhigh-thermal", Device::ThermalHigh, Mode::Thermal, Module::Thermal},
                        {"fusion-thermal", Device::Fusion, Mode::Fusion, Module::Thermal}};
            for (const auto& [name, device, mode, module] : both) {
                const Screen::Look look = wear(device, mode, device == Device::ThermalHigh ? Palette::Ironbow : Palette::WhiteHot);
                Run(to + "through-none" + size + ".png", scene, 1.5f, look);
                const uint32_t plain = PixelAt(width / 2, height / 2), round = PixelAt(width / 2, height / 4);
                g_lens = {module, 0.5f * static_cast<float>(width), 0.5f * static_cast<float>(height), 0.175f * static_cast<float>(height)};
                Run(to + "through-" + name + size + ".png", scene, 1.5f, look);
                const uint32_t lens = PixelAt(width / 2, height / 2), still = PixelAt(width / 2, height / 4);
                g_lens = {};
                std::printf("  %s: %06x becomes %06x in the lens, %06x is %06x beside it\n", name, plain, lens, round, still);
                assert(plain != lens);
                for (int shift = 0; shift < 24; shift += 8) {
                    assert(std::abs(static_cast<int>(round >> shift & 0xFF) - static_cast<int>(still >> shift & 0xFF)) < 40);
                }
            }
            // What is on the gun has its own setting under any goggles: black hot is the other way round, and a tube turned up is brighter.
            const auto inLens = [&](Screen::Look look) {
                Run(to + "own" + size + ".png", scene, 1.5f, look);
                std::vector<double> greens;
                for (int i = 0; i < 400; i++) {
                    const float x = static_cast<float>(i % 20) / 19.0f - 0.5f, y = static_cast<float>(i / 20) / 19.0f - 0.5f;
                    greens.push_back(PixelAt(static_cast<UINT>(g_lens.x + x * g_lens.radius), static_cast<UINT>(g_lens.y + y * g_lens.radius)) >> 8 & 0xFF);
                }
                return greens;
            };
            const auto mean = [](const std::vector<double>& all) { return std::accumulate(all.begin(), all.end(), 0.0) / static_cast<double>(all.size()); };
            for (const Device device : {kNone, Device::Gen3, Device::ThermalHigh, Device::Fusion}) {
                Screen::Look look = device == kNone ? Screen::Look{} : wear(device);
                g_lens = {Module::Thermal, 0.5f * static_cast<float>(width), 0.5f * static_cast<float>(height), 0.175f * static_cast<float>(height)};
                const std::vector<double> white = inLens(look);
                look.sightPalette = Palette::BlackHot;
                const std::vector<double> black = inLens(look);
                double with = 0, ofWhite = 0, ofBlack = 0;
                for (size_t i = 0; i < white.size(); i++) {
                    const double a = white[i] - mean(white), b = black[i] - mean(black);
                    with += a * b, ofWhite += a * a, ofBlack += b * b;
                }
                std::printf("  its own setting, %s: black hot goes with white hot by %.2f\n", device == kNone ? "bare" : SpecOf(device).id, with / std::sqrt(ofWhite * ofBlack));
                assert(with / std::sqrt(ofWhite * ofBlack) < -0.5);
                for (const Module module : {Module::NightVision, Module::Thermal}) {
                    g_lens.module = module;
                    double lit[Turning::kGains];
                    for (int gain = 0; gain < Turning::kGains; gain++) {
                        look.sightGain = gain;
                        lit[gain] = mean(inLens(look));
                    }
                    std::printf("    %s turned up: %.0f, %.0f, %.0f\n", module == Module::Thermal ? "thermal" : "tube", lit[0], lit[1], lit[2]);
                    // Thermal goggles look at it with a gain of their own, which evens some of it out.
                    assert(lit[1] > lit[0] * 1.1 && lit[2] > lit[1] * 1.05);
                }
            }
            g_lens = {};
            // A sight's black lines are white in thermal, with dark beside them, on whatever is behind and through whatever is worn.
            assert(SUCCEEDED(g_device->CreateTexture(1024, 1024, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_reticle, nullptr)));
            D3DLOCKED_RECT rows = {};
            g_reticle->LockRect(0, &rows, nullptr, 0);
            for (int y = 0; y < 1024; y++) {
                for (int x = 0; x < 1024; x++) {
                    const int across = std::abs(x - 512), down = std::abs(y - 512), along = (std::max)(across, down);
                    const bool line = (std::min)(across, down) < (along > 340 ? 14 : 2) && along > 20 && along < 505;
                    reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(rows.pBits) + y * rows.Pitch)[x] = line ? 0xFF000000 : 0;
                }
            }
            g_reticle->UnlockRect(0);
            const float half = 0.175f * static_cast<float>(height);
            const struct {
                const char* name;
                Device device;
                Mode mode;
                Module module;
                Palette palette;
            } sights[] = {{"thermalhigh-none", Device::ThermalHigh, Mode::Thermal, Module::None, Palette::WhiteHot},
                          {"thermalhigh-nvg", Device::ThermalHigh, Mode::Thermal, Module::NightVision, Palette::WhiteHot},
                          {"thermalhigh-thermal", Device::ThermalHigh, Mode::Thermal, Module::Thermal, Palette::BlackHot},
                          {"gen3-thermal", Device::Gen3, Mode::NightVision, Module::Thermal, Palette::WhiteHot},
                          {"bare-thermal", kNone, Mode::NightVision, Module::Thermal, Palette::WhiteHot}};
            for (const auto& [name, device, mode, module, palette] : sights) {
                g_lens = g_sight = {module, 0.5f * static_cast<float>(width), 0.5f * static_cast<float>(height), half};
                Run(to + "reticle-" + name + size + ".png", scene, 1.5f, device == kNone ? Screen::Look{} : wear(device, mode, palette));
                // Across the upper hairline.
                int brightest = 0, darkest = 255;
                for (int x = -8; x <= 8; x++) {
                    const uint32_t pixel = PixelAt(static_cast<UINT>(static_cast<int>(width / 2) + x), static_cast<UINT>(g_sight.y - 0.3f * g_sight.radius));
                    brightest = (std::max)(brightest, static_cast<int>(pixel >> 8 & 0xFF));
                    darkest = (std::min)(darkest, static_cast<int>(pixel >> 8 & 0xFF));
                }
                std::printf("  the sight, %s: %d against %d\n", name, brightest, darkest);
                assert(brightest > 150 && brightest - darkest > 110);
            }
            // By night vision alone it is left as Aiming Overhaul draws it.
            g_lens = g_sight = {Module::None, 0.5f * static_cast<float>(width), 0.5f * static_cast<float>(height), half};
            Run(to + "reticle-gen3-none" + size + ".png", scene, 1.5f, wear(Device::Gen3));
            assert(g_catch == nullptr && !g_caught);
            // And a holographic sight's red dot is bright in every tube.
            g_reticle->LockRect(0, &rows, nullptr, 0);
            for (int y = 0; y < 1024; y++) {
                for (int x = 0; x < 1024; x++) {
                    const bool dot = std::hypot(x - 512, y - 512) < 500;
                    reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(rows.pBits) + y * rows.Pitch)[x] = dot ? 0xFFFF2010 : 0;
                }
            }
            g_reticle->UnlockRect(0);
            g_lens = {};
            g_sight.radius = 0.004f * static_cast<float>(height);
            for (const auto& [name, device] : {std::pair{"gen1", Device::Gen1}, std::pair{"gen2", Device::Gen2}, std::pair{"gen3", Device::Gen3}}) {
                Run(to + "red-dot-" + name + size + ".png", scene, 1.5f, wear(device));
                const int dot = static_cast<int>(PixelAt(width / 2, height / 2) >> 8 & 0xFF);
                const int beside = static_cast<int>(PixelAt(width / 2 + height / 40, height / 2) >> 8 & 0xFF);
                std::printf("  a red dot, %s: %d against %d\n", name, dot, beside);
                assert(dot > 170 && dot > beside + 60);
            }
            Release(g_reticle);
        }
        if (part(4)) {
            // A sight has its picture on its own screen and nowhere else, bare and through whatever is worn.
            const float mid[2] = {0.5f * static_cast<float>(width), 0.5f * static_cast<float>(height)}, tall = 0.18f * static_cast<float>(height);
            const struct {
                const char* name;
                Module sight;
                Device device;
                Mode mode;
                Palette palette;
                float slant; // how far its far side is squeezed, as when the gun is not raised
            } onGun[] = {{"nato-bare", Module::NatoSight, kNone, Mode::NightVision, Palette::WhiteHot, 1.0f},
                         {"soviet-bare", Module::SovietSight, kNone, Mode::NightVision, Palette::BlackHot, 1.0f},
                         {"nato-hip", Module::NatoSight, kNone, Mode::NightVision, Palette::RedHot, 0.95f},
                         {"nato-gen1", Module::NatoSight, Device::Gen1, Mode::NightVision, Palette::WhiteHot, 1.0f},
                         {"soviet-gen3", Module::SovietSight, Device::Gen3, Mode::NightVision, Palette::WhiteHot, 1.0f},
                         {"nato-thermalhigh", Module::NatoSight, Device::ThermalHigh, Mode::Thermal, Palette::Ironbow, 1.0f},
                         {"nato-fusion", Module::NatoSight, Device::Fusion, Mode::Fusion, Palette::WhiteHot, 1.0f},
                         {"pvs17-bare", Module::NatoNight, kNone, Mode::NightVision, Palette::WhiteHot, 1.0f},
                         {"malysh-bare", Module::SovietNight, kNone, Mode::NightVision, Palette::WhiteHot, 1.0f},
                         {"pvs17-gen1", Module::NatoNight, Device::Gen1, Mode::NightVision, Palette::WhiteHot, 1.0f},
                         {"malysh-thermalhigh", Module::SovietNight, Device::ThermalHigh, Mode::Thermal, Palette::WhiteHot, 1.0f}};
            for (const auto& [name, sight, device, mode, palette, slant] : onGun) {
                const Screen::Look look = device == kNone ? Screen::Look{.sightPalette = palette} : wear(device, mode, palette);
                Run(to + "sight-none" + size + ".png", scene, 1.5f, look);
                const float beside[2] = {mid[0], mid[1] - 0.75f * tall};
                const uint32_t plain = PixelAt(static_cast<UINT>(beside[0]), static_cast<UINT>(beside[1]));
                const float away = slant < 1.0f ? 0.12f * static_cast<float>(height) : 0.0f, half = 0.5f * tall * slant;
                const UINT cornerX = static_cast<UINT>(mid[0] + away - 0.47f * tall * slant), cornerY = static_cast<UINT>(mid[1] + away + 0.45f * tall);
                const uint32_t bare = PixelAt(cornerX, cornerY);
                g_onGun = sight;
                const float corners[4][2] = {{-half, -0.5f * tall}, {half, -0.5f * tall * slant}, {half, 0.5f * tall * slant}, {-half, 0.5f * tall}};
                for (int i = 0; i < 4; i++) {
                    g_window.corners[i][0] = mid[0] + away + corners[i][0];
                    g_window.corners[i][1] = mid[1] + away + corners[i][1];
                }
                g_window.aim[0] = mid[0];
                g_window.aim[1] = mid[1];
                std::fill_n(g_window.depth, 4, 0.5f);
                Run(to + "sight-" + name + size + ".png", scene, 1.5f, look);
                // The middle of its reticle, which stays a little towards where the gun points, and just outside it.
                const float mark_ = away - 0.1f * away;
                // NATO's thermal one is open there, with a stroke to each side. A night vision one's is red to the naked eye.
                const bool red = IsNight(sight) && device == kNone;
                const UINT aside = sight == Module::NatoSight ? static_cast<UINT>(0.8f * 0.14f * tall * slant) : 0;
                uint32_t mark = 0;
                for (int i = 0; i < 81; i++) {
                    mark = (std::max)(mark, PixelAt(static_cast<UINT>(mid[0] + mark_) + aside + i % 9 - 4, static_cast<UINT>(mid[1] + mark_) + i / 9 - 4) >> (red ? 16 : 8) & 0xFF);
                }
                if (red) {
                    // Everything else of it is the phosphor's green.
                    const uint32_t by = PixelAt(static_cast<UINT>(mid[0] - 0.2f * tall), static_cast<UINT>(mid[1] - 0.2f * tall));
                    std::printf("  beside its mark: %06x\n", by);
                    assert((by >> 8 & 0xFF) > 40 && (by >> 16 & 0xFF) + 20 < (by >> 8 & 0xFF));
                }
                const uint32_t outside = PixelAt(static_cast<UINT>(beside[0]), static_cast<UINT>(beside[1]));
                g_onGun = Module::None;
                std::printf("  the sight, %s: its mark is %u, %06x is %06x beside it\n", name, mark, plain, outside);
                assert(mark > 130);
                // It is round: past its edge, in the square's own corner, there is nothing of it.
                const uint32_t corner = PixelAt(cornerX, cornerY);
                for (int shift = 0; shift < 24; shift += 8) {
                    assert(std::abs(static_cast<int>(corner >> shift & 0xFF) - static_cast<int>(bare >> shift & 0xFF)) < 40);
                }
                for (int shift = 0; shift < 24; shift += 8) {
                    assert(std::abs(static_cast<int>(plain >> shift & 0xFF) - static_cast<int>(outside >> shift & 0xFF)) < 40);
                }
            }
            // The glass shows what has been done to its gun, each state more than the last.
            const auto Aim = [&](Module sight, int worn) {
                g_onGun = sight;
                g_window.worn = worn;
                for (int i = 0; i < 4; i++) {
                    g_window.corners[i][0] = mid[0] + (i == 1 || i == 2 ? 0.5f : -0.5f) * tall;
                    g_window.corners[i][1] = mid[1] + (i > 1 ? 0.5f : -0.5f) * tall;
                }
            };
            const auto Whole = [&] {
                std::vector<int> all;
                for (float y = -0.35f; y < 0.35f; y += 0.01f) {
                    for (float x = -0.3f; x < 0.3f; x += 0.01f) {
                        all.push_back(static_cast<int>(PixelAt(static_cast<UINT>(mid[0] + x * tall), static_cast<UINT>(mid[1] + y * tall)) >> 8 & 0xFF));
                    }
                }
                return all;
            };
            for (const auto& [sight, name] : {std::pair{Module::NatoSight, "nato"}, std::pair{Module::SovietSight, "soviet"}, std::pair{Module::NatoNight, "pvs17"},
                                              std::pair{Module::SovietNight, "malysh"}}) {
                std::vector<int> clean;
                int last = 0;
                for (int worn = 0; worn < 4; worn++) {
                    Aim(sight, worn);
                    Run(to + "sight-" + name + "-worn" + std::to_string(worn) + size + ".png", scene, 1.5f, Screen::Look{});
                    const std::vector<int> now = Whole();
                    if (worn == 0) {
                        clean = now;
                        continue;
                    }
                    int changed = 0;
                    for (size_t i = 0; i < now.size(); i++) {
                        changed += std::abs(now[i] - clean[i]) > 24;
                    }
                    std::printf("  the %s sight's glass, worn %d: %d%% of it\n", name, worn, changed * 100 / static_cast<int>(now.size()));
                    assert(changed > last && changed < static_cast<int>(now.size()) / 2);
                    last = changed;
                }
            }
            // Its brightness too.
            for (const Module sight : {Module::NatoSight, Module::SovietSight}) {
                Aim(sight, 0);
                int lit[Turning::kGains] = {};
                for (int gain = 0; gain < Turning::kGains; gain++) {
                    Run(to + "sight-gain" + std::to_string(gain) + size + ".png", scene, 1.5f, {.sightGain = gain});
                    const std::vector<int> all = Whole();
                    lit[gain] = std::accumulate(all.begin(), all.end(), 0) / static_cast<int>(all.size());
                }
                std::printf("  the sight turned up: %d, %d, %d\n", lit[0], lit[1], lit[2]);
                assert(lit[1] > lit[0] * 5 / 4 && lit[2] > lit[1] * 9 / 8);
            }
            // A night vision one's knob does both its tube and its marks. It shows the light behind the gun where that is known, else the frame's.
            for (const Module sight : {Module::NatoNight, Module::SovietNight}) {
                Aim(sight, 0);
                uint32_t lit[Turning::kGains] = {};
                int mean[Turning::kGains] = {};
                std::vector<int> all[Turning::kGains];
                for (int gain = 0; gain < Turning::kGains; gain++) {
                    Run(to + "sight-diode" + std::to_string(gain) + size + ".png", scene, 1.5f, {.sightGain = gain});
                    for (int i = 0; i < 81; i++) {
                        lit[gain] = (std::max)(lit[gain], PixelAt(width / 2 + i % 9 - 4, height / 2 + i / 9 - 4) >> 16 & 0xFF);
                    }
                    all[gain] = Whole();
                    mean[gain] = std::accumulate(all[gain].begin(), all[gain].end(), 0) / static_cast<int>(all[gain].size());
                }
                g_behind = scene.picture;
                Run(to + "sight-behind" + size + ".png", scene, 1.5f, {.sightGain = 1});
                g_behind = nullptr;
                const std::vector<int> behind = Whole();
                int most = 0;
                for (size_t i = 0; i < behind.size(); i++) {
                    most += std::abs(behind[i] - all[1][i]) > 40;
                }
                std::printf("  the diode turned up: %u, %u, %u, its picture: %d, %d, %d, and %d of %zu places otherwise by the light behind the gun\n", lit[0], lit[1], lit[2],
                            mean[0], mean[1], mean[2], most, behind.size());
                assert(lit[1] > lit[0] + 20 && lit[2] > lit[1] + 10 && mean[1] > mean[0] * 5 / 4 && mean[2] > mean[1] * 9 / 8 && most * 20 < static_cast<int>(behind.size()));
            }
            // Under a flashlight the Russian one's picture surges and drops, and the American's gated tube holds it.
            for (const Module sight : {Module::NatoNight, Module::SovietNight}) {
                Aim(sight, 0);
                int least = 255, most = 0;
                Run(to + "sight-torch-" + (sight == Module::NatoNight ? "nato" : "soviet") + size + ".png", images.back(), 3.5f, {.torch = 1.0f}, [&](Screen::Look&, float at) {
                    if (at > 1.5f) {
                        const int now = static_cast<int>(PixelAt(static_cast<UINT>(mid[0] - 0.2f * tall), static_cast<UINT>(mid[1] + 0.2f * tall)) >> 8 & 0xFF);
                        least = (std::min)(least, now), most = (std::max)(most, now);
                    }
                });
                g_onGun = Module::None;
                std::printf("  a night vision sight by a flashlight: from %d to %d\n", least, most);
                assert(width != 1920 || (sight == Module::NatoNight ? most - least < 40 : most - least > 60));
            }
            // And a hand before its right half hides that half, bare and through goggles.
            IDirect3DSurface9 *deep = nullptr, *had = nullptr;
            assert(SUCCEEDED(g_device->CreateTexture(width, height, 1, D3DUSAGE_DEPTHSTENCIL, static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z')), D3DPOOL_DEFAULT, &g_near, nullptr)));
            g_near->GetSurfaceLevel(0, &deep);
            g_device->GetDepthStencilSurface(&had);
            g_device->SetDepthStencilSurface(deep);
            const D3DRECT right = {static_cast<LONG>(width / 2), 0, static_cast<LONG>(width), static_cast<LONG>(height)};
            g_device->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
            g_device->Clear(1, &right, D3DCLEAR_ZBUFFER, 0, 0.25f, 0);
            g_device->SetDepthStencilSurface(had);
            Release(had);
            Release(deep);
            for (const auto& [name, device, mode] : {std::tuple{"bare", kNone, Mode::NightVision}, std::tuple{"gen3", Device::Gen3, Mode::NightVision},
                                                     std::tuple{"thermalhigh", Device::ThermalHigh, Mode::Thermal}}) {
                const Screen::Look look = device == kNone ? Screen::Look{} : wear(device, mode);
                g_onGun = Module::None;
                Run(to + "sight-none" + size + ".png", scene, 1.5f, look);
                const std::vector<int> without = Whole();
                Aim(Module::NatoSight, 0);
                Run(to + "sight-hand-" + name + size + ".png", scene, 1.5f, look);
                const std::vector<int> now = Whole();
                int changed[2] = {}, of[2] = {};
                for (size_t i = 0; i < now.size(); i++) {
                    const size_t across = i % (now.size() / 70);
                    if (across < 27 || across > 33) {
                        of[across > 30]++;
                        changed[across > 30] += std::abs(now[i] - without[i]) > 12;
                    }
                }
                std::printf("  a hand before the sight, %s: %d%% of the free half is the sight's, %d%% of the other\n", name, changed[0] * 100 / of[0], changed[1] * 100 / of[1]);
                assert(changed[0] * 2 > of[0] && changed[1] * 5 < of[1]);
            }
            g_onGun = Module::None;
            Release(g_near);
            // Bullet Time's gauge is over the goggles as it is without them, and its tint is not over them but in what they show.
            constexpr DWORD kPlain[] = {0xFFFF0200, 0x02000001, 0x800F0800, 0xA0E40000, 0x0000FFFF}; // mov oC0, c0
            assert(SUCCEEDED(g_device->CreatePixelShader(kPlain, &g_plain)));
            for (const auto& [name, device, mode] : {std::tuple{"gen3", Device::Gen3, Mode::NightVision}, std::tuple{"thermalhigh", Device::ThermalHigh, Mode::Thermal},
                                                     std::tuple{"bare", kNone, Mode::NightVision}}) {
                const Screen::Look look = device == kNone ? Screen::Look{} : wear(device, mode);
                Run(to + "slow-none" + size + ".png", scene, 1.5f, look);
                const auto light = [&](UINT y) {
                    int sum = 0;
                    for (int i = 0; i < 40; i++) {
                        sum += static_cast<int>(PixelAt(width / 2 - 100 + i * 5, y) >> 8 & 0xFF);
                    }
                    return sum / 40;
                };
                const int middle = light(height * 55 / 100), low = light(height * 81 / 100);
                g_slow = 1.0f;
                Run(to + "slow-" + name + size + ".png", scene, 1.5f, look);
                const uint32_t bar = PixelAt(width / 2, height * 94 / 100), seen = PixelAt(width / 2, height / 2);
                const int middleNow = light(height * 55 / 100), lowNow = light(height * 81 / 100);
                g_slow = 0.0f;
                std::printf("  slow motion, %s: %d kept, the gauge %06x; %d becomes %d in the middle and %d becomes %d by the rim\n", name, g_kept, bar, middle,
                            middleNow, low, lowNow);
                assert(bar == 0x0000FF);
                if (device == kNone) {
                    assert(g_kept == 0 && seen == 0xFF0000);
                } else {
                    assert(g_kept == 2 && std::abs(middleNow - middle) < 12 && lowNow < low * 9 / 10);
                }
            }
            Release(g_plain);
            // His hand at the button or knob is seen beside the picture, and what else is round it stays as dark as it was.
            for (const auto& [name, device, part] : {std::tuple{"thermallow", Device::ThermalLow, kModes}, std::tuple{"thermallow-dial", Device::ThermalLow, kUp},
                                                     std::tuple{"fusion", Device::Fusion, kModes}}) {
                const Control control = ControlOf(device, part);
                const auto& own = control.own;
                const auto high = static_cast<float>(height);
                const UINT x = width / 2 + static_cast<int>(0.866f * own[0] / own[1] * high), y = height / 2 - static_cast<int>(0.866f * own[2] / own[1] * high);
                const auto light = [&](UINT atX) {
                    int sum = 0;
                    for (UINT i = 0; i < 40; i++) {
                        const uint32_t pixel = PixelAt(atX + i, y);
                        sum += static_cast<int>((pixel >> 16 & 0xFF) + (pixel >> 8 & 0xFF) + (pixel & 0xFF));
                    }
                    return sum / 12; // in tenths, as it is dark there
                };
                Screen::Look look = wear(device, Mode::Thermal);
                Run(to + "idle-" + name + size + ".png", scene, 1.5f, look);
                const int before = light(x), other = light(width - x);
                look.working = 1.0f;
                look.part = part;
                Run(to + "working-" + name + size + ".png", scene, 1.5f, look);
                const int now = light(x), otherNow = light(width - x);
                std::printf("  a hand at its control, %s: %d becomes %d, and %d stays %d on the other side\n", name, before, now, other, otherNow);
                assert(now > before + 60 && std::abs(other - otherNow) < 15);
            }
            // A thermal pair has its picture as it is switched on, as bright as it will be.
            const auto row = [&] {
                std::vector<int> greens;
                for (UINT i = 1; i < 12; i++) {
                    greens.push_back(static_cast<int>(PixelAt(width * (12 + i) / 36, height / 2) >> 8 & 0xFF));
                }
                return greens;
            };
            // Every pair is as bright as it is turned.
            for (Device device = Device::Gen1; device != Device::Count; device = static_cast<Device>(static_cast<int>(device) + 1)) {
                int lit[Turning::kGains] = {};
                for (int gain = 0; gain < Turning::kGains; gain++) {
                    Screen::Look look = wear(device);
                    look.gain = gain;
                    Run(to + "gain" + std::to_string(gain) + "-" + SpecOf(device).id + size + ".png", scene, 1.0f, look);
                    const std::vector<int> all = row();
                    lit[gain] = std::accumulate(all.begin(), all.end(), 0) / static_cast<int>(all.size());
                }
                std::printf("  %s turned up: %d, %d, %d\n", SpecOf(device).id, lit[0], lit[1], lit[2]);
                assert(lit[1] > lit[0] * 5 / 4 && lit[2] > lit[1] * 9 / 8);
            }
            // As he blacks out they go dark with the game's picture, though that is drawn ahead now and then, and light again with it.
            for (const Device device : {Device::Gen3, Device::ThermalHigh}) {
                const auto mean = [&](const char* name, float share, uint32_t blend, const void* texture = nullptr, bool last = true) {
                    Run(to + "eyes-" + name + "-" + SpecOf(device).id + size + ".png", scene, 1.0f, wear(device), [&](Screen::Look&, float at) {
                        if (share > 0.0f && at < 0.8f && static_cast<int>(at * 60.0f + 0.5f) % 7 != 0) {
                            Mask(0, 0, 0, share, blend, texture);
                        } else if (share > 0.0f && last) {
                            Mask(0, 0, 0, at < 0.8f ? 0.0f : share, at < 0.8f ? 2 : blend, texture);
                        }
                    });
                    const std::vector<int> all = row();
                    return std::accumulate(all.begin(), all.end(), 0) / static_cast<int>(all.size());
                };
                const int open = mean("open", 0.0f, 0), half = mean("half", 0.5f, 4), shut = mean("shut", 1.0f, 1);
                const uint32_t rim = PixelAt(width / 2 + height * 45 / 100, height / 2);
                const int tunnel = mean("tunnel", 1.0f, 1, scene.picture), again = mean("again", 1.0f, 1, nullptr, false);
                std::printf("  %s as his eyes close: %d, %d, %d; %d in a tunnel, and %d once he is back\n", SpecOf(device).id, open, half, shut, tunnel, again);
                assert(std::abs(2 * half - open) < 12 && shut == 0 && (rim & 0xFFFFFF) == 0 && std::abs(tunnel - open) < 6 && std::abs(again - open) < 6);
            }
            Screen::Look dark = wear(Device::ThermalHigh);
            Run(to + "start" + size + ".png", scene, 0.5f, dark, [](Screen::Look& look, float at) { look.on = (std::max)(at - 0.44f, 0.0f); });
            const std::vector<int> started = row();
            Run(to + "started" + size + ".png", scene, 2.5f, wear(Device::ThermalHigh));
            const std::vector<int> settled = row();
            int apart = 0;
            for (size_t i = 0; i < settled.size(); i++) {
                apart += std::abs(started[i] - settled[i]);
            }
            std::printf("  thermal, just switched on: %d apart from settled\n", apart / static_cast<int>(settled.size()));
            assert(apart / static_cast<int>(settled.size()) < 24);
        }
        if (part(2)) {
            Run(to + "bare" + size + ".png", scene, 0.1f, {});
            const uint32_t bare = PixelAt(width / 2, height * 148 / 720);
            g_prompt = "[4] Night vision module: fitted";
            Run(to + "prompt" + size + ".png", scene, 0.1f, {});
            assert(bare != PixelAt(width / 2, height * 148 / 720));
            g_prompt = nullptr;
            Screen::Look over;
            over.aimed = Device::Fusion;
            Run(to + "aimed" + size + ".png", scene, 0.1f, over);
            for (const uint32_t carried : {0x7Fu, 0x44u}) {
                Screen::Look look;
                look.picking = true;
                look.carried = carried;
                look.pick = Device::Fusion;
                Run(to + (carried == 0x7Fu ? "picker-all" : "picker-two") + size + ".png", scene, 0.5f, look);
            }
            g_heatKnown = false;
            Run(to + "guess" + size + ".png", images[width == 1920 ? kFire : kLamp], 2.0f, wear(Device::ThermalHigh));
            g_heatKnown = true;
        }
        if (part(1)) {
            g_heat = scene.heat;
            std::printf("at %u x %u\n", width, height);
            Time("night vision, one tube", scene, wear(Device::Gen3));
            Time("night vision, two tubes", scene, wear(Device::Gen3Dual));
            Time("thermal", scene, wear(Device::ThermalHigh));
            Time("fused", scene, wear(Device::Fusion, Mode::Fusion));
            // By day a tube is washed out, the more so the earlier it is; and there is next to nothing to see past any housing.
            for (size_t i = 0; width == 1920 && i < kDevices; i++) {
                Run(to + "edges" + size + ".png", images[kDay], 1.0f, wear(static_cast<Device>(i)));
                for (const UINT x : {width / 40, width - width / 40}) {
                    const uint32_t pixel = PixelAt(x, height / 2);
                    assert((pixel & 0xFF) < 28 && (pixel >> 8 & 0xFF) < 28 && (pixel >> 16) < 28);
                }
                for (UINT x = 0; i < 4 && x < 16; x++) {
                    lit[i] += static_cast<int>(PixelAt(width * (40 + x) / 96, height * 3 / 5) >> 8 & 0xFF) / 16;
                }
            }
        }
        if (part(1) && width == 1920) {
            int night = 0;
            Run(to + "night" + size + ".png", images[kLandscape], 1.0f, wear(Device::Gen3Dual));
            for (UINT x = 0; x < 16; x++) {
                night += static_cast<int>(PixelAt(width * (40 + x) / 96, height * 3 / 5) >> 8 & 0xFF) / 16;
            }
            std::printf("  by day: %d %d %d %d, and the last by night %d\n", lit[0], lit[1], lit[2], lit[3], night);
            assert(lit[0] > 230 && lit[1] > 230 && lit[1] >= lit[2] && lit[2] >= lit[3] && lit[3] > night + 40);
            // In a flashlight's beam the more burns out the earlier the tube, and round it all goes dark but in the first, which nothing turns
            // down. Shone at nothing it does nothing.
            int burnt[4] = {};
            for (size_t i = 0; i < 4; i++) {
                int round[3] = {};
                for (int with = 0; with < 3; with++) {
                    Screen::Look look = wear(static_cast<Device>(i));
                    look.torch = with > 0 ? 1.0f : 0.0f;
                    Run(to + "torch-round" + size + ".png", images[with == 2 ? kTorch : kLandscape], 2.0f, look);
                    for (UINT j = 0; j < 400; j++) {
                        const UINT x = j % 20 * height / 100, y = j / 20 * height / 100;
                        burnt[i] += with == 2 && (PixelAt(width / 2 - height / 10 + x, height / 2 + y) >> 8 & 0xFF) > 225;
                        round[with] += static_cast<int>(PixelAt(width / 2 - height * 2 / 5 + x / 2, height * 7 / 10 + y / 2) >> 8 & 0xFF);
                    }
                }
                std::printf("  by a flashlight, %s: %d of 400 burnt out; round it %d for %d, and %d with nothing lit\n", SpecOf(static_cast<Device>(i)).id,
                            burnt[i], round[2] / 400, round[0] / 400, round[1] / 400);
                assert(std::abs(round[1] - round[0]) < 400 * 6 && (i == 0 ? round[2] > round[0] : round[2] < round[0] * 4 / 5));
            }
            // Thermal does not see it at all: each spot over a second, for its noise, is as bright.
            std::vector<int> seen[2] = {std::vector<int>(1600), std::vector<int>(1600)};
            for (int with = 0; with < 2; with++) {
                Screen::Look look = wear(Device::Fusion, Mode::Thermal);
                look.torch = static_cast<float>(with);
                Run(to + "torch-thermal" + size + ".png", images[kPerson], 2.0f, look, [&](Screen::Look&, float at) {
                    for (UINT j = 0; at > 1.0f && j < 1600; j++) {
                        seen[with][j] += static_cast<int>(PixelAt(width / 2 - height / 5 + j % 40 * height / 100, height / 2 - height / 5 + j / 40 * height / 100) >> 8 & 0xFF);
                    }
                });
            }
            int apart = 0;
            for (size_t i = 0; i < seen[0].size(); i++) {
                apart += std::abs(seen[1][i] - seen[0][i]) / 60;
            }
            std::printf("  by a flashlight, thermal: %d apart in %zu places\n", apart, seen[0].size());
            assert(apart < 400);
            assert(burnt[0] > burnt[1] && burnt[1] > burnt[2] && burnt[2] > burnt[3] && burnt[3] < 40);
        }
        for (Images& each : images) {
            Release(each.picture);
            Release(each.heat);
        }
        g_heat = nullptr;
    }

    // The housing is told how bright the night is.
#ifndef REAL_GOGGLES
    assert(pictures > 0 || (g_goggles > 0 && g_light > 0.0f && g_light < 1.0f));
#endif
    assert(g_passes > 0);

    // The user's own scenes, stretched to the screen.
    g_present.BackBufferWidth = 1920;
    g_present.BackBufferHeight = 1080;
    assert(g_reset(g_engineDevice, nullptr));
    using LoadFn = HRESULT(WINAPI*)(IDirect3DDevice9*, const char*, IDirect3DTexture9**);
    const auto load = reinterpret_cast<LoadFn>(
        reinterpret_cast<void*>(GetProcAddress(LoadLibraryA("d3dx9_36.dll"), "D3DXCreateTextureFromFileA")));
    for (int i = 2; i < 2 + pictures; i++) {
        Images own;
        assert(load != nullptr && SUCCEEDED(load(g_device, argv[i], &own.picture)));
        const std::string name = to + "own" + std::to_string(i - 1) + "-";
        g_heatKnown = false;
        for (size_t device = 0; device < kDevices; device++) {
            Screen::Look look = wear(static_cast<Device>(device));
            look.torch = std::strstr(argv[i], "night") != nullptr ? 1.0f : 0.0f;
            Run(name + names[device] + ".png", own, 2.5f, look);
        }
        Release(own.heat);
        Release(own.picture);
    }
    std::printf("the pictures are in %s\n", argv[1]);
}
#endif
