#include "goggles.h"

#include "engine.h"
#include "goggles_data.h"
#include "shaders/goggles_blur_ps.h"
#include "shaders/goggles_over_ps.h"
#include "shaders/goggles_ps.h"
#include "shaders/goggles_vs.h"

#include <d3d9.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace {
    using namespace NightVision;
    using namespace NightVision::Goggles;

    constexpr DWORD kPlain = D3DFVF_XYZRHW | D3DFVF_TEX1;
    constexpr UINT kStride = 16;

    // The render thread's, made on first use and let go as the device resets.
    IDirect3DStateBlock9* g_state = nullptr;
    IDirect3DVertexShader9* g_place = nullptr;
    IDirect3DPixelShader9* g_shade = nullptr;
    IDirect3DPixelShader9* g_blur = nullptr;
    IDirect3DPixelShader9* g_over = nullptr;
    IDirect3DVertexDeclaration9* g_layout = nullptr;
    // The housing drawn sharp and then soft, at half the frame's size.
    IDirect3DTexture9* g_drawn[2] = {};
    IDirect3DSurface9* g_depth = nullptr;
    UINT g_width = 0, g_height = 0;
    // Set when the device refuses one of them, so it is not asked every frame.
    bool g_refused = false;
    float g_last = 0.0f; // where the glass was the frame before

    template <class T>
    void Release(T*& object) {
        if (object != nullptr) {
            object->Release();
            object = nullptr;
        }
    }

    void ReleaseAll() {
        Release(g_state);
        Release(g_place);
        Release(g_shade);
        Release(g_blur);
        Release(g_over);
        Release(g_layout);
        Release(g_drawn[0]);
        Release(g_drawn[1]);
        Release(g_depth);
        g_width = g_height = 0;
    }

    float Smooth(float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    // How far up they are turned, in radians: the swing keyed in Blender.
    float Angle(float lowered) {
        const float at = std::clamp(lowered, 0.0f, 1.0f) * static_cast<float>(std::size(kSwing) - 1);
        const size_t frame = (std::min)(static_cast<size_t>(at), std::size(kSwing) - 2);
        return std::lerp(kSwing[frame], kSwing[frame + 1], at - static_cast<float>(frame));
    }

    // Where the picture is, as Screen has it: its middle in screen heights below the screen's, and its squash.
    float Below(float lowered) { return -1.05f * (1.0f - Smooth(lowered)); }
    float Squash(float lowered) { return 1.0f - 0.55f * (1.0f - Smooth(lowered)); }

    // How far above the screen's middle the glass is: with the picture, and higher before that is in sight.
    float Rise(float lowered) {
        const float early = (std::max)(1.0f - lowered / 0.3f, 0.0f);
        return 1.6f * early * early - Below(lowered);
    }

    bool Make(IDirect3DDevice9* device, UINT width, UINT height) {
        if (g_refused) {
            return false;
        }
        if (g_width == width && g_height == height) {
            return true;
        }
        ReleaseAll();
        const D3DVERTEXELEMENT9 layout[] = {
            {0, 0, D3DDECLTYPE_SHORT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
            {0, 8, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_NORMAL, 0},
            {0, 12, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
            D3DDECL_END(),
        };
        const auto pixel = [device](const uint32_t* code, IDirect3DPixelShader9** shader) {
            return device->CreatePixelShader(reinterpret_cast<const DWORD*>(code), shader);
        };
        const char* making = "state block";
        HRESULT made = device->CreateStateBlock(D3DSBT_ALL, &g_state);
        const auto next = [&](const char* name, auto create) {
            if (SUCCEEDED(made)) {
                making = name;
                made = create();
            }
        };
        next("vertex shader", [&] { return device->CreateVertexShader(reinterpret_cast<const DWORD*>(kGogglesVsShader), &g_place); });
        next("shading", [&] { return pixel(kGogglesPsShader, &g_shade); });
        next("blur", [&] { return pixel(kGogglesBlurPsShader, &g_blur); });
        next("overlay", [&] { return pixel(kGogglesOverPsShader, &g_over); });
        next("vertex layout", [&] { return device->CreateVertexDeclaration(layout, &g_layout); });
        for (IDirect3DTexture9*& drawn : g_drawn) {
            next("texture", [&] {
                return device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &drawn, nullptr);
            });
        }
        next("depth buffer", [&] {
            return device->CreateDepthStencilSurface(width, height, D3DFMT_D16, D3DMULTISAMPLE_NONE, 0, TRUE, &g_depth, nullptr);
        });
        if (FAILED(made)) {
            ReleaseAll();
            g_refused = true;
            FCSE::Logf("goggles: the device refused the %s (0x%08lX), so their housing is not drawn", making,
                       static_cast<unsigned long>(made));
            return false;
        }
        g_width = width;
        g_height = height;
        return true;
    }

    // Everything to a texture of ours, or the frame.
    bool Aim(IDirect3DDevice9* device, IDirect3DTexture9* to, IDirect3DSurface9* depth) {
        IDirect3DSurface9* surface = nullptr;
        if (FAILED(to->GetSurfaceLevel(0, &surface))) {
            return false;
        }
        const bool aimed = SUCCEEDED(device->SetRenderTarget(0, surface)) && SUCCEEDED(device->SetDepthStencilSurface(depth));
        Release(surface);
        return aimed;
    }

    void SetStates(IDirect3DDevice9* device) {
        const struct {
            D3DRENDERSTATETYPE state;
            DWORD value;
        } states[] = {
            {D3DRS_ZENABLE, D3DZB_TRUE},
            {D3DRS_ZWRITEENABLE, TRUE},
            {D3DRS_ZFUNC, D3DCMP_LESSEQUAL},
            {D3DRS_FILLMODE, D3DFILL_SOLID},
            {D3DRS_CULLMODE, D3DCULL_NONE},
            {D3DRS_FOGENABLE, FALSE},
            {D3DRS_STENCILENABLE, FALSE},
            {D3DRS_SCISSORTESTENABLE, FALSE},
            {D3DRS_ALPHATESTENABLE, FALSE},
            {D3DRS_ALPHABLENDENABLE, FALSE},
            {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
            {D3DRS_BLENDOP, D3DBLENDOP_ADD},
            // The housing's colour comes multiplied by its cover.
            {D3DRS_SRCBLEND, D3DBLEND_ONE},
            {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA},
            {D3DRS_SRGBWRITEENABLE, FALSE},
            {D3DRS_CLIPPING, TRUE},
            {D3DRS_CLIPPLANEENABLE, 0},
            {D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE | D3DCOLORWRITEENABLE_ALPHA},
        };
        for (const auto& [state, value] : states) {
            device->SetRenderState(state, value);
        }
        const struct {
            D3DSAMPLERSTATETYPE state;
            DWORD value;
        } samplers[] = {
            {D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP}, {D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP},
            {D3DSAMP_MAGFILTER, D3DTEXF_LINEAR},   {D3DSAMP_MINFILTER, D3DTEXF_LINEAR},
            {D3DSAMP_MIPFILTER, D3DTEXF_NONE},     {D3DSAMP_SRGBTEXTURE, FALSE},
        };
        for (const auto& [state, value] : samplers) {
            device->SetSamplerState(0, state, value);
        }
    }

    // `shader` over the whole target, reading `from`.
    void DrawQuad(IDirect3DDevice9* device, IDirect3DPixelShader9* shader, IDirect3DTexture9* from, UINT width, UINT height) {
        struct {
            float x, y, z, rhw, u, v;
        } quad[4];
        for (int i = 0; i < 4; i++) {
            const float across = static_cast<float>(i & 1), down = static_cast<float>(i >> 1);
            quad[i] = {across * static_cast<float>(width) - 0.5f, down * static_cast<float>(height) - 0.5f, 0.0f, 1.0f, across, down};
        }
        device->SetVertexShader(nullptr);
        device->SetFVF(kPlain);
        device->SetPixelShader(shader);
        device->SetTexture(0, from);
        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
    }

    void DrawHousing(IDirect3DDevice9* device, const Rear& rear, float aspect, float lowered, float light) {
        // What the wearer's own eyes make of the light there is: never quite nothing.
        const float level = 0.03f + 0.6f * light;
        const float angle = Angle(lowered);
        const float glass[4] = {rear.away, Rise(lowered) * 2.0f * kHalf * rear.away};
        const float turn[4] = {std::cos(angle), std::sin(angle)};
        const float lens[4] = {kHalf * aspect, kHalf, 2.0f, 400.0f};
        const float lit[4] = {level, level * 0.8f};
        device->SetVertexShader(g_place);
        device->SetVertexDeclaration(g_layout);
        device->SetVertexShaderConstantF(0, glass, 1);
        device->SetVertexShaderConstantF(1, turn, 1);
        device->SetVertexShaderConstantF(2, lens, 1);
        device->SetPixelShader(g_shade);
        device->SetPixelShaderConstantF(0, lit, 1);
        device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, rear.vertexCount, rear.indexCount / 3, rear.indices, D3DFMT_INDEX16,
                                       rear.vertices, kStride);
    }

    void DrawAll(IDirect3DDevice9* device, IDirect3DSurface9* frame, unsigned width, unsigned height, Device worn, float lowered,
                 float light) {
        const Rear& rear = kRears[static_cast<size_t>(worn)];
        const Spec& spec = SpecOf(worn);
        const float aspect = static_cast<float>(width) / static_cast<float>(height);
        const float rise = Rise(lowered);
        const float moved = (std::min)(std::fabs(rise - std::exchange(g_last, rise)), 0.1f);

        SetStates(device);
        device->SetTexture(0, nullptr);
        if (!Aim(device, g_drawn[0], g_depth) || FAILED(device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0, 1.0f, 0))) {
            return;
        }
        DrawHousing(device, rear, aspect, lowered, light);

        // Soft, more so the nearer it comes to the eye, and smeared by its own speed.
        device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
        const float soft = 0.0008f + 0.0042f * lowered * lowered * lowered;
        const float across[4] = {soft / aspect, 0.0f};
        const float down[4] = {0.0f, soft + 0.08f * moved};
        if (!Aim(device, g_drawn[1], nullptr)) {
            return;
        }
        device->SetPixelShaderConstantF(0, across, 1);
        DrawQuad(device, g_blur, g_drawn[0], g_width, g_height);
        if (!Aim(device, g_drawn[0], nullptr)) {
            return;
        }
        device->SetPixelShaderConstantF(0, down, 1);
        DrawQuad(device, g_blur, g_drawn[1], g_width, g_height);

        // The same circles as Screen's.
        const float radius = (std::min)(0.48f * spec.fieldOfView / 40.0f, 0.49f);
        const float circle[4] = {aspect, spec.tubes == 2 ? 0.36f * radius : 0.0f, radius, Smooth((lowered - 0.86f) / 0.14f)};
        // Down, Screen's own dark round the picture shows through: its glow on the eyecup and the world beside it.
        constexpr float kRest[4] = {0.45f, 0.2f};
        const float tilt[4] = {Below(lowered), Squash(lowered)};
        device->SetRenderTarget(0, frame);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
        device->SetPixelShaderConstantF(0, circle, 1);
        device->SetPixelShaderConstantF(1, kRest, 1);
        device->SetPixelShaderConstantF(2, tilt, 1);
        DrawQuad(device, g_over, g_drawn[0], width, height);
    }
}

void NightVision::Goggles::Draw(IDirect3DDevice9* device, unsigned width, unsigned height, Device worn, float lowered, float light) {
    if (worn == kNone || lowered <= 0.0f || !Make(device, (width + 1) / 2, (height + 1) / 2) || FAILED(g_state->Capture())) {
        return;
    }
    IDirect3DSurface9* frame = nullptr;
    IDirect3DSurface9* depth = nullptr;
    device->GetRenderTarget(0, &frame);
    device->GetDepthStencilSurface(&depth);
    if (frame != nullptr) {
        // The frame may have a depth of another size bound, which would clip what is drawn to it.
        device->SetDepthStencilSurface(nullptr);
        DrawAll(device, frame, width, height, worn, lowered, light);
        device->SetRenderTarget(0, frame);
        device->SetDepthStencilSurface(depth);
    }
    Release(frame);
    Release(depth);
    g_state->Apply();
}

void NightVision::Goggles::Reset() {
    ReleaseAll();
    g_refused = false;
}
