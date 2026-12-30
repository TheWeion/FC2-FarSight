#include "scope_frame.h"

#include "engine.h"
#include "scope_rules.h"

#include <d3d9.h>

#include <atomic>
#include <mutex>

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
    // The render thread's.
    Scope::Circle g_drawn;
    // Between the render thread and the game's.
    std::mutex g_lock;
    Scope::Circle g_last;

    HRESULT STDMETHODCALLTYPE DrawDetour(IDirect3DDevice9* device, D3DPRIMITIVETYPE type, UINT count,
                                         const void* vertices, UINT stride) {
        if (type == D3DPT_TRIANGLESTRIP && count == 2 && stride == sizeof(Scope::Corner) &&
            vertices != nullptr) {
            float constants[16];
            Scope::Circle lens;
            if (SUCCEEDED(device->GetPixelShaderConstantF(0, constants, 4)) &&
                Scope::ReadLens(*static_cast<const Scope::Corner(*)[4]>(vertices), constants, lens)) {
                g_drawn = lens;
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
                FCSE::Logf("scope: Aiming Overhaul's lens cannot be watched, so no thermal or module picture fits it");
            }
        }
        {
            const std::lock_guard lock(g_lock);
            g_last = g_drawn;
        }
        g_drawn = {};
        g_originalPresent(self, unused, window);
    }

    Screen::Lens With(const Scope::Circle& circle) {
        return circle.radius > 0.0f ? Screen::Lens{g_fitted, circle.x, circle.y, circle.radius, circle.lookX, circle.lookY}
                                    : Screen::Lens{};
    }
}

bool NightVision::Scope::InstallFrame() { return Hook(g_present, &PresentDetour, &g_originalPresent); }

void NightVision::Scope::SetFitted(Module module) { g_fitted = module; }

NightVision::Screen::Lens NightVision::Scope::FrameLens() { return With(g_drawn); }

NightVision::Screen::Lens NightVision::Scope::LastLens() {
    const std::lock_guard lock(g_lock);
    return With(g_last);
}
