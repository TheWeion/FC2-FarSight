#include "scope_frame.h"

#include "engine.h"
#include "heat.h"
#include "scope_rules.h"

#include <d3d9.h>

#include <atomic>
#include <cmath>
#include <mutex>
#include <utility>

namespace {
    using namespace NightVision;

    // The engine device's Present, once a frame, found by its start past the bytes other plugins' hooks
    // overwrite. It holds the game's device.
    using PresentFn = void(__fastcall*)(void* self, void* unused, void* window);
    FCSE::Relocation<PresentFn> g_present{
        FCSE::Pattern("?? ?? ?? ?? ?? ?? 53 55 56 8B F1 8B 46 78 8B 48 14 8B 41 1C 8B 10 57 50 8B 42 08 FF D0")};
    constexpr ptrdiff_t kDevice = 0x38;
    PresentFn g_originalPresent = nullptr;

    // Direct3D's own, as Aiming Overhaul calls it: the engine's draws go another way.
    using DrawPrimitiveUPFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9* device, D3DPRIMITIVETYPE type, UINT count,
                                                          const void* vertices, UINT stride);
    constexpr size_t kDrawPrimitiveUPSlot = 83;
    DrawPrimitiveUPFn g_originalDraw = nullptr;
    bool g_drawTried = false;

    std::atomic<Module> g_fitted{Module::None};
    std::atomic<int> g_worn{0};
    // The render thread's.
    Scope::Circle g_drawn;
    IDirect3DSurface9* g_marks = nullptr; // where a reticle goes instead, held by who asked
    bool g_caught = false;
    Scope::Window g_window;
    bool g_windowSeen = false;
    float g_shots[2] = {}; // where they go, in pixels: Aiming Overhaul's dot, if there is one this frame or was the last, or the middle
    bool g_dotSeen = false, g_dotKnown = false;
    // Between the render thread and the game's.
    std::mutex g_lock;
    Scope::Circle g_last;

    // Whether Bullet Time is what called from there.
    bool IsBulletTime(const void* caller) {
        static const auto* const base = reinterpret_cast<const uint8_t*>(GetModuleHandleA("BulletTime.dll"));
        if (base == nullptr) {
            return false;
        }
        static const size_t size = Field<IMAGE_NT_HEADERS32>(base, Field<IMAGE_DOS_HEADER>(base, 0).e_lfanew).OptionalHeader.SizeOfImage;
        return static_cast<size_t>(static_cast<const uint8_t*>(caller) - base) < size;
    }

    HRESULT DrawApart(IDirect3DDevice9* device, D3DPRIMITIVETYPE type, UINT count, const void* vertices, UINT stride) {
        IDirect3DSurface9* frame = nullptr;
        D3DVIEWPORT9 viewport = {};
        DWORD writes = 0xF;
        device->GetViewport(&viewport);
        device->GetRenderState(D3DRS_COLORWRITEENABLE, &writes);
        if (FAILED(device->GetRenderTarget(0, &frame)) || FAILED(device->SetRenderTarget(0, g_marks))) {
            if (frame != nullptr) {
                frame->Release();
            }
            return g_originalDraw(device, type, count, vertices, stride);
        }
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
        const HRESULT drawn = g_originalDraw(device, type, count, vertices, stride);
        g_caught = true;
        device->SetRenderState(D3DRS_COLORWRITEENABLE, writes);
        device->SetRenderTarget(0, frame);
        device->SetViewport(&viewport);
        frame->Release();
        return drawn;
    }

    HRESULT STDMETHODCALLTYPE DrawDetour(IDirect3DDevice9* device, D3DPRIMITIVETYPE type, UINT count,
                                         const void* vertices, UINT stride) {
        if (IsBulletTime(__builtin_return_address(0))) {
            using Rectangle = const float (*)[4][6];
            if (type == D3DPT_TRIANGLESTRIP && count == 2 && stride == sizeof(float[6]) && Screen::KeepSlowMotion(device, *static_cast<Rectangle>(vertices))) {
                return D3D_OK;
            }
            const HRESULT drawn = g_originalDraw(device, type, count, vertices, stride);
            if (type == D3DPT_TRIANGLELIST) {
                Heat::Ripple(device, vertices, count, stride);
            }
            return drawn;
        }
        if (type == D3DPT_TRIANGLESTRIP && count == 2 && stride == sizeof(Scope::Corner) &&
            vertices != nullptr) {
            float constants[16];
            Scope::Circle lens;
            if (SUCCEEDED(device->GetPixelShaderConstantF(0, constants, 4)) &&
                Scope::ReadLens(*static_cast<const Scope::Corner(*)[4]>(vertices), constants, lens)) {
                g_drawn = lens;
            }
        }
        const bool sight = IsSight(g_fitted);
        if ((sight || g_marks != nullptr) && type == D3DPT_TRIANGLELIST && count == 2 && stride == sizeof(Scope::MarkCorner) && vertices != nullptr) {
            const auto& corners = *static_cast<const Scope::MarkCorner(*)[6]>(vertices);
            if (Scope::IsReticle(corners) && Scope::IsDot(corners)) {
                g_shots[0] = 0.5f * (corners[0].s + corners[2].s);
                g_shots[1] = 0.5f * (corners[0].t + corners[2].t);
                g_dotSeen = true;
                return D3D_OK;
            }
            if (g_marks != nullptr && Scope::IsReticle(corners)) {
                return DrawApart(device, type, count, vertices, stride);
            }
        }
        return g_originalDraw(device, type, count, vertices, stride);
    }

    void __fastcall PresentDetour(void* self, void* unused, void* window) {
        auto* device = Field<IDirect3DDevice9*>(self, kDevice);
        if (!g_drawTried && device != nullptr) {
            g_drawTried = true;
            void* draw = Field<void**>(device, 0)[kDrawPrimitiveUPSlot];
            if (!FCSE::ApiPointer()->Hook(draw, reinterpret_cast<void*>(&DrawDetour),
                                          reinterpret_cast<void**>(&g_originalDraw))) {
                FCSE::Logf("scope: Aiming Overhaul's lens cannot be watched, so no thermal, module or sight picture fits it");
            }
        }
        {
            const std::lock_guard lock(g_lock);
            g_last = g_drawn;
        }
        g_drawn = {};
        g_windowSeen = false;
        g_dotKnown = std::exchange(g_dotSeen, false);
        g_originalPresent(self, unused, window);
    }

    Screen::Lens With(const Scope::Circle& circle) {
        return circle.radius > 0.0f ? Screen::Lens{g_fitted, circle.x, circle.y, circle.radius, circle.lookX, circle.lookY}
                                    : Screen::Lens{};
    }
}

bool NightVision::Scope::InstallFrame() { return Hook(g_present, &PresentDetour, &g_originalPresent); }

bool NightVision::Scope::CatchReticle(IDirect3DSurface9* into) {
    g_marks = into;
    return std::exchange(g_caught, false);
}

bool NightVision::Scope::SightDrawn(const float (&view)[4][4], const float (&model)[3][4], const float (&scale)[2], float width, float height) {
    g_windowSeen = PlaceScreen(view, model, width, height, g_window);
    PointWithGun(view, model, scale, width, height, g_window);
    if (!g_dotSeen && !g_dotKnown) {
        // Not raised, when shots go to the middle of the picture.
        g_shots[0] = 0.5f * width;
        g_shots[1] = 0.5f * height;
    }
    return g_windowSeen;
}

const NightVision::Scope::Window* NightVision::Scope::FrameWindow(Module& sight) {
    sight = g_fitted;
    g_window.worn = g_worn;
    for (int i = 0; i < 2; i++) {
        g_window.aim[i] = std::lerp(g_shots[i], g_window.gun[i], g_window.astray);
    }
    return g_windowSeen && IsSight(sight) ? &g_window : nullptr;
}

void NightVision::Scope::SetFitted(Module module) { g_fitted = module; }

void NightVision::Scope::SetWorn(int worn) { g_worn = worn; }

NightVision::Module NightVision::Scope::FittedNow() { return g_fitted; }

NightVision::Screen::Lens NightVision::Scope::FrameLens() { return With(g_drawn); }

NightVision::Screen::Lens NightVision::Scope::LastLens() {
    const std::lock_guard lock(g_lock);
    return With(g_last);
}
