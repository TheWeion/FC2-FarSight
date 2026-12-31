// heat.exe <Dunia.dll> [picture.png]: the heat module on the game's real image, fed by a small engine of the test's own
// that draws a scene through a real Direct3D 9 device as the game's frame does. Steam build only.
#include <windows.h>
static ULONGLONG g_ticks = 1000;
static ULONGLONG TestTicks() { return g_ticks; }
#define GetTickCount64 TestTicks
// Its insides are read too, so it is built as part of this.
#include "../src/heat.cpp"

#include <d3dx9.h>

#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>

namespace {
    uint8_t* g_base = nullptr;
    constexpr size_t kCode = 0xDFF000;
    std::set<uint32_t> g_asked;
    std::map<uint32_t, void*> g_detours;
    std::map<uint32_t, void*> g_fakes;
    std::string g_log;

    template <class Fn>
    Fn At(uint32_t rva) { return reinterpret_cast<Fn>(g_base + rva); }

    void Jump(uint32_t rva, void* to) {
        DWORD was;
        uint8_t* from = g_base + rva;
        VirtualProtect(from, 5, PAGE_EXECUTE_READWRITE, &was);
        from[0] = 0xE9;
        const int32_t offset = static_cast<int32_t>(static_cast<uint8_t*>(to) - from - 5);
        std::memcpy(from + 1, &offset, 4);
    }

    uintptr_t ResolveFrom(FCSE_GameBuild, uint32_t rva) {
        g_asked.insert(rva);
        return reinterpret_cast<uintptr_t>(g_base + rva);
    }

    // How many places in the code match, and the last of them.
    int Matches(const char* pattern, uint32_t& found) {
        std::vector<int> bytes;
        for (const char* p = pattern; *p != '\0'; p += p[2] == ' ' ? 3 : 2) {
            bytes.push_back(p[0] == '?' ? -1 : std::stoi(std::string(p, 2), nullptr, 16));
        }
        int matches = 0;
        for (size_t at = 0x1000; at + bytes.size() < kCode; at++) {
            size_t i = 0;
            while (i < bytes.size() && (bytes[i] < 0 || g_base[at + i] == bytes[i])) {
                i++;
            }
            if (i == bytes.size()) {
                found = static_cast<uint32_t>(at);
                matches++;
            }
        }
        return matches;
    }

    IDirect3DDevice9* g_device = nullptr;
    bool HookFn(void* target, void* detour, void** original) {
        const uint32_t rva = static_cast<uint32_t>(static_cast<uint8_t*>(target) - g_base);
        if (!g_fakes.contains(rva)) {
            // Direct3D's own, which the device's table is turned from.
            void** entry = Field<void**>(g_device, 0) + 82;
            DWORD was;
            assert(*entry == target && VirtualProtect(entry, sizeof(*entry), PAGE_READWRITE, &was));
            *original = target;
            *entry = detour;
            return true;
        }
        g_detours[rva] = detour;
        *original = g_fakes.at(rva);
        return true;
    }
    void LogFn(const char* line) {
        std::printf("  log: %s\n", line);
        g_log += line;
        g_log += '\n';
    }

    // Each address is the start of the function meant, and nothing else in the code looks like it.
    void CheckAddresses() {
        const struct {
            uint32_t rva;
            const char* pattern;
        } functions[] = {
            {0x06EE10, "55 8B EC 83 E4 F0 81 EC 34 01 00 00 53 56 8B F1"},
            {0x115680, "55 8B EC 83 E4 F0 81 EC 74 07 00 00 53 8B 5D 08"},
            {0x69C9C0, "55 8B EC 83 E4 F0 81 EC B4 00 00 00 53 56 8B F1 C7 44 24 4C"},
            {0x711FD0, "83 EC 10 F3 0F 10 05 ?? ?? ?? ?? 53 55 56 57 8B F9 F3 0F 11 44 24 10 E8 ?? ?? ?? ?? 8B E8 85 ED 74 6D"},
            {0x711110, "83 EC 20 53 33 DB 39 1D ?? ?? ?? ?? 0F 85 AB 00 00 00 53 6A 04 E8"},
            {0x657D60, "83 3D ?? ?? ?? ?? 00 75 15 E8 C2 FF FF FF 50 68 ?? ?? ?? ?? B9 ?? ?? ?? ?? E8 62 31 1F 00"},
            {0x657D90, "83 3D ?? ?? ?? ?? 00 75 15 E8 C2 FF FF FF 50 68 ?? ?? ?? ?? B9 ?? ?? ?? ?? E8 32 31 1F 00"},
            {0x657DC0, "83 3D ?? ?? ?? ?? 00 75 15 E8 62 FF FF FF 50 68 ?? ?? ?? ?? B9 ?? ?? ?? ?? E8 02 31 1F 00"},
            {0x41B130, "83 EC 24 8B 51 04 A1 ?? ?? ?? ?? 89"},
            {0x423AF0, "83 EC 08 56 8B F1 8B 46 38 50 E8 B1"},
            {0x423A70, "83 EC 08 56 8B F1 8B 46 38 50 E8 31"},
            {0x060BA0, "83 3D ?? ?? ?? ?? 00 56 8B F1 75 07 33 C9 E8 ?? ?? ?? ?? 68 ?? ?? ?? ?? 8B CE E8 ?? ?? ?? ?? 5E C3 CC CC CC "
                       "CC CC CC CC CC CC CC CC CC CC CC CC 8B 44 24 04 D9 81 8C 00"},
            {0x51D2F0, "55 8B EC 83 E4 F0 81 EC 88 00 00 00 56 57 8B 7D 08 83 FF FF"},
            {0x4DD4F0, "56 8B F1 8B 86 C8 00 00 00 85 C0 74"},
            {0x29B7F0, "51 56 8B F1 E8 ?? ?? ?? ?? 56 8D 4C"},
            {0x228AD0, "56 8B 74 24 08 85 F6 74 20 56 E8 B1"},
            {0x105D60, "56 8B F1 8B 86 18 01 00 00 57 8B 7C 24 0C 3B C7 74 6C 50 E8"},
            {0x298DB0, "51 8B 44 24 08 56 8B F1 8B 08 8D 54 24 0C 52 8D 44 24 08 89 4C 24 10 50 8D 4E 38 E8 ?? ?? ?? ?? 8B 4C 24 04 33 C0 3B 4E 48"},
        };
        for (const auto& [rva, pattern] : functions) {
            uint32_t found = 0;
            const int matches = Matches(pattern, found);
            if (matches != 1 || found != rva) {
                std::printf("%06x: %d matches, at %06x\n", rva, matches, found);
            }
            assert(matches == 1 && found == rva);
            assert(g_asked.erase(rva) == 1);
        }
        // Data, by the one instruction of the engine's own that reads each where its use was learned from.
        const struct {
            uint32_t rva, reader;
            const char* pattern;
            uint32_t operand;
        } data[] = {
            {0x1609834, 0x43F939, "A1 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 89 44 24 24 83 C8 FF 89 44 24 50", 7},
            {0x16080B4, 0x3B41E0, "A1 ?? ?? ?? ?? 56 8B F1 57 8D 7E 08 50 8B CF E8 ?? ?? ?? ?? C7 06 ?? ?? ?? ?? 33 C0 89 46 24 88 46 28 "
                                  "C7 46 20 ?? ?? ?? ?? 68 ?? ?? ?? ?? 8B CF 89 46 74", 1},
            {0x1606294, 0x6F013F, "8B 35 ?? ?? ?? ?? 50 8D 8C 24 84 00 00 00 E8 ?? ?? ?? ?? 50 8D 4C 24 20 51 8B CE E8", 2},
            {0xFE4174, 0x05E242, "8B 0D ?? ?? ?? ?? 81 C1 DC 04 00 00 E8 ?? ?? ?? ?? D9 5C 24 1C 8B 0D", 2},
        };
        for (const auto& [rva, reader, pattern, operand] : data) {
            uint32_t found = 0;
            assert(Matches(pattern, found) == 1 && found == reader);
            assert(Field<uint8_t*>(g_base, reader + operand) == g_base + rva);
            assert(g_asked.erase(rva) == 1);
        }
        // Nothing asked for was left unchecked.
        assert(g_asked.empty());
        std::printf("addresses: 14 functions and 4 data addresses, each found once and where expected\n");
    }

    // ---- A small engine ----

    alignas(16) uint8_t g_wrapper[0x40], g_manager[0x40], g_weather[0x500];
    alignas(16) uint8_t g_provider[0x90], g_other[0x10];
    constexpr UINT kWidth = 1280, kHeight = 720;
    constexpr uint32_t kTransform = 0x1234, kEmitter = 0x4321;

    int g_engineDraws = 0;
    // The thermal sight on the gun, and the screen its model was found to have. It looks at the living man's face.
    Module g_sight = Module::None;
    bool g_reloading = false; // whether a hand is before the right half of that screen
    bool g_kicked = false; // whether the gun pointed elsewhere as its depth was laid
    Scope::Window g_window;
    // What Aiming Overhaul does to the gun as it is aimed: how far it is moved up, how much the world is magnified past it,
    // and whether a lens shows that world, when the gun's depth goes to a surface of its own and not to the scene's.
    float g_raised = 0.0f, g_zoom = 1.0f;
    bool g_lensUp = false;
    IDirect3DSurface9 *g_ownTarget = nullptr, *g_ownDepth = nullptr;
    HRESULT __fastcall FakeDrawIndexed(uint8_t* self, void*, uint32_t type, int32_t base, uint32_t least, uint32_t vertices, uint32_t start,
                                       uint32_t count) {
        g_engineDraws++;
        IDirect3DDevice9* device = Field<IDirect3DDevice9*>(self, 0x38);
        const auto draw = [&] {
            // Each is a box, whatever its model is said to have.
            return device->DrawIndexedPrimitive(type == 0 ? D3DPT_TRIANGLELIST : D3DPT_TRIANGLESTRIP, base, least, vertices, start, (std::min)(count, 12u));
        };
        D3DVIEWPORT9 viewport;
        device->GetViewport(&viewport);
        // The gun's depth is told by its viewport, and its colour by how near its projection begins.
        float projection[4][4];
        device->GetVertexShaderConstantF(8, projection[0], 4);
        if ((viewport.MaxZ >= 0.5f && projection[2][3] < -0.05f) || (g_raised == 0.0f && g_zoom == 1.0f)) {
            return draw();
        }
        float rows[4][4], wider[4][4];
        device->GetVertexShaderConstantF(0, rows[0], 4);
        for (int i = 0; i < 4; i++) {
            const float scale = i < 2 ? 1.0f / g_zoom : 1.0f;
            for (int k = 0; k < 4; k++) {
                wider[i][k] = scale * (rows[i][k] + (k == 3 ? rows[i][2] * g_raised : 0.0f));
            }
        }
        device->SetVertexShaderConstantF(0, wider[0], 4);
        if (g_lensUp) {
            IDirect3DSurface9 *target = nullptr, *depth = nullptr;
            device->GetRenderTarget(0, &target);
            device->GetDepthStencilSurface(&depth);
            device->SetRenderTarget(0, g_ownTarget);
            device->SetDepthStencilSurface(g_ownDepth);
            draw();
            device->SetRenderTarget(0, target);
            device->SetDepthStencilSurface(depth);
            device->SetViewport(&viewport);
            target->Release();
            depth->Release();
        } else {
            draw();
        }
        device->SetVertexShaderConstantF(0, rows[0], 4);
        return D3D_OK;
    }
    HRESULT __fastcall FakeDraw(uint8_t* self, void*, uint32_t type, uint32_t start, uint32_t count) {
        g_engineDraws++;
        IDirect3DDevice9* device = Field<IDirect3DDevice9*>(self, 0x38);
        return device != nullptr ? device->DrawPrimitive(type == 0 ? D3DPT_TRIANGLELIST : D3DPT_TRIANGLESTRIP, start, count) : D3D_OK;
    }
    void __fastcall FakeParameters(void*, void*, const uint8_t* const*, uint32_t) {}
    void __fastcall FakeMove(uint8_t*, void*, float) {}
    void __fastcall FakeShot(uint8_t*, void*, const void*) {}
    void __fastcall FakeDamage(uint8_t* counters, void*, const void*) { Field<float>(Field<uint8_t*>(counters, 0x44), 0x10) -= 60.0f; }
    void __fastcall FakeActivate(uint8_t*) {}
    void __fastcall FakeLock(uint8_t*) {}
    void __fastcall FakeSmoke(uint8_t* effects, void*, int32_t which) { Field<int32_t>(effects, 0x118) = which; }
    // An engine's smoke, a fall's spray, a wound's blood, a road's dust, fire, and what a round throws up of ground and of water, each system with two emitters of which the second draws, and from their
    // numbers what they give a draw in the engine's second pass.
    constexpr uint32_t kPass = 1;
    struct System {
        alignas(4) uint8_t resource[0x40], parameters[0x10], emitters[2 * 0x1C], emitter[8], materials[0x10], material[0x40];
        uint32_t numbers[2][2]; // each with whose turn it is
        const uint8_t*& Material() { return Field<const uint8_t*>(materials, 4 + 4 * kPass); }
    };
    System g_systems[7];
    System &g_engineSmoke = g_systems[0], &g_fallSpray = g_systems[1], &g_woundBlood = g_systems[2], &g_roadDust = g_systems[3], &g_woodFire = g_systems[4];
    System &g_shotDust = g_systems[5], &g_shotSplash = g_systems[6];
    constexpr uint32_t kDustNumber = 4;
    const uint8_t* g_table[8];
    const uint32_t g_turns[8] = {2, 2, 2, 2, 2, 2, 2, 2};
    struct {
        const uint8_t* const* emitters = g_table;
        uint32_t count = 8, room = 8;
        const uint32_t* turns = g_turns;
    } g_tableHeld;
    void PutSystem(System& system, uint32_t number) {
        // The first is no longer there: its number is the dust's now.
        system.numbers[0][0] = kDustNumber;
        system.numbers[0][1] = 1;
        system.numbers[1][0] = number;
        system.numbers[1][1] = 2;
        Field<void*>(system.resource, 0x38) = system.parameters;
        Field<void*>(system.parameters, 0) = system.emitters;
        Field<uint32_t>(system.parameters, 4) = 2;
        Field<void*>(system.emitters, 0x08) = system.numbers[0];
        Field<void*>(system.emitters, 0x1C + 0x08) = system.numbers[1];
        g_table[number] = system.emitter;
        Field<void*>(system.emitter, 0) = system.materials;
        system.Material() = system.material;
        Field<uint32_t>(system.material, 0x10) = kEmitter;
    }
    System* g_emitting = nullptr; // whose particles are drawn
    bool g_queued = true;         // or past the engine's queue, which tells the shader nothing
    uint8_t* __fastcall FakeLoaded(uint8_t* manager, void*, const uint32_t* path) {
        assert(manager == g_other);
        return *path == FCSE::Crc32("vehicles.motors.wrangler_smoke")                  ? g_engineSmoke.resource
               : *path == FCSE::Crc32("environment.waterfall_gen.waterfall_crash_mid") ? g_fallSpray.resource
               : *path == FCSE::Crc32("healing_effects.heal.large_blood")              ? g_woundBlood.resource
               : *path == FCSE::Crc32("bullet_impact.bullet_impact.b_imp_ground_hard") ? g_shotDust.resource
               : *path == FCSE::Crc32("bullet_impact.bullet_impact.b_imp_water")       ? g_shotSplash.resource
                                                                                       : nullptr;
    }
    int g_freed = 0;
    void __fastcall FakeUnlist(uint8_t*) {}
    void __cdecl FakeFree(void*) { g_freed++; }

    // An entity, and all of it that is read: a component, its proxy, the entity, which is its own graphic, and bones.
    struct Thing {
        alignas(16) uint8_t component[0x110], proxy[0x10], entity[0x200], counter[0x20], bones[3 * 0xA0];
        Vec place;

        void Put(const Vec& at) {
            Field<void*>(component, 0x08) = proxy;
            Field<void*>(component, 0x44) = counter;
            Field<int32_t>(proxy, 0x08) = 1;
            Field<void*>(proxy, 0x0C) = entity;
            Field<float>(counter, 0x10) = 100.0f;
            for (int i = 0; i < 4; i++) {
                Field<float>(entity, 0x170 + 20 * i) = 1.0f;
            }
            Field<void*>(entity, 0xE0 + 0x20) = bones;
            Move(at);
        }
        void Move(const Vec& at) {
            place = at;
            Field<Vec>(entity, 0x60) = at;
            Field<Vec>(entity, 0x170 + 48) = at;
        }
        void Bone(int i, const char* name, const Vec& at) {
            Field<uint32_t>(bones, i * 0xA0) = FCSE::Crc32(name);
            Field<Vec>(bones, i * 0xA0 + 0x50) = at;
            Field<int32_t>(entity, 0xE0 + 0x2C) = i + 1;
        }
    };
    uint8_t* __fastcall FakeGraphic(uint8_t* entity) { return entity; }
    void __fastcall FakeBone(uint8_t* graphic, void*, int32_t bone, float* matrix) {
        assert(reinterpret_cast<uintptr_t>(matrix) % 16 == 0 && bone >= 0 && bone < Field<int32_t>(graphic, 0xE0 + 0x2C));
        const Vec& at = Field<Vec>(Field<uint8_t*>(graphic, 0xE0 + 0x20), bone * 0xA0 + 0x50);
        const Vec& place = Field<Vec>(graphic, 0x170 + 48);
        const float made[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, place.x + at.x, place.y + at.y, place.z + at.z, 1};
        std::memcpy(matrix, made, sizeof(made));
    }
    Thing g_alive, g_hidden, g_corpse, g_beast, g_bird, g_facing, g_leaving, g_gunThing, g_wading;

    // The engine's registers, and the eye: at a place given in two parts, looking along y.
    const Vec kEye = {100.0f, 200.0f, 10.0f}, kEyePart = {0.25f, 0.5f, 0.1f};
    constexpr float kNear = 0.1f, kFar = 1000.0f, kLens = 1.3f;
    Vec FromEye(float x, float y, float z) { return {kEye.x + kEyePart.x + x, kEye.y + kEyePart.y + y, kEye.z + kEyePart.z + z}; }
    Vec Beside(const Thing& thing, float x, float y, float z) { return {thing.place.x + x, thing.place.y + y, thing.place.z + z}; }
    POINT Pixel(const Vec& at, float kLens = ::kLens) {
        const float x = at.x - kEye.x - kEyePart.x, y = at.y - kEye.y - kEyePart.y, z = at.z - kEye.z - kEyePart.z;
        return {static_cast<LONG>((0.5f + 0.5f * kLens * kHeight / kWidth * x / y) * kWidth),
                static_cast<LONG>((0.5f - 0.5f * kLens * z / y) * kHeight)};
    }

    template <class T>
    T* Compile(const char* code, const char* entry, const char* profile) {
        ID3DXBuffer *made = nullptr, *errors = nullptr;
        if (FAILED(D3DXCompileShader(code, std::strlen(code), nullptr, nullptr, entry, profile, 0, &made, &errors, nullptr))) {
            std::printf("%s\n", errors != nullptr ? static_cast<const char*>(errors->GetBufferPointer()) : "no compiler");
            assert(false);
        }
        T* shader = nullptr;
        if constexpr (std::is_same_v<T, IDirect3DVertexShader9>) {
            g_device->CreateVertexShader(static_cast<const DWORD*>(made->GetBufferPointer()), &shader);
        } else {
            g_device->CreatePixelShader(static_cast<const DWORD*>(made->GetBufferPointer()), &shader);
        }
        made->Release();
        return shader;
    }

    // As the engine's: a place in the world less the eye's two parts.
    const char* const kCode3d = R"(
        row_major float4x4 view : register(c0); float4 eye : register(c45); float4 part : register(c59);
        row_major float3x4 world : register(c71); float4 colour : register(c0); sampler2D picture : register(s0);
        struct Out { float4 at : POSITION; float2 uv : TEXCOORD0; };
        Out Rigid(float4 at : POSITION, float2 uv : TEXCOORD0) {
            Out o; o.at = mul(view, float4(mul(world, float4(at.xyz, 1)) - eye.xyz - part.xyz, 1)); o.uv = uv; return o; }
        float4 Flat(float2 uv : TEXCOORD0) : COLOR {
            float2 cell = floor(uv * 8); return float4(colour.rgb * (0.75 + 0.5 * frac(dot(cell, 0.5))), colour.a); }
        float4 Leaf(float2 uv : TEXCOORD0) : COLOR {
            float2 cell = frac(uv * 6) - 0.5; return float4(colour.rgb, dot(cell, cell) < 0.16 ? 1 : 0); }
        float4 Ripple(float4 at : TEXCOORD0, float4 axes : TEXCOORD1, float4 tint : COLOR0) : COLOR { // as Bullet Time's at its crest
            float2 bend = at.x / 0.62 * axes.xy * tint.a * 0.42;
            return float4(tex2D(picture, at.zw - bend).rgb * (1 + tint.a * 0.24), saturate(tint.a * 3)); }
        float4 Flame(float2 uv : TEXCOORD0) : COLOR { float2 d = uv * 2 - 1; return colour * saturate(1.2 - dot(d, d)); }
    )";

    // The same for a body, moved by one of two bones in a palette, and only while a switch is on: what a replay must bring back.
    const char* const kSkinnedCode = R"(vs_3_0
        dcl_position v0
        dcl_texcoord v1
        dcl_position o0
        dcl_texcoord o1
        def c250, 0, 1, 1000000000, 0
        mov r0, c250.zzzy
        if b3
            slt r1.x, c250.x, v0.z
            mova a0.x, r1.x
            mad r0.xyz, v0, c200[a0.x].w, c200[a0.x]
        endif
        dp4 r1.x, r0, c71
        dp4 r1.y, r0, c72
        dp4 r1.z, r0, c73
        add r1.xyz, r1, -c45
        add r1.xyz, r1, -c59
        mov r1.w, c250.y
        dp4 o0.x, r1, c0
        dp4 o0.y, r1, c1
        dp4 o0.z, r1, c2
        dp4 o0.w, r1, c3
        mov o1, v1
    )";

    IDirect3DVertexShader9 *g_rigid, *g_skinnedShader;
    IDirect3DPixelShader9 *g_flat, *g_leaf, *g_flame, *g_ripple;
    IDirect3DVertexDeclaration9* g_layout;
    IDirect3DVertexBuffer9* g_box;
    constexpr UINT kBoxAt = 24 * 20; // where in it the box is
    IDirect3DIndexBuffer9* g_boxIndices;

    struct View {
        IDirect3DSurface9 *colour = nullptr, *depth = nullptr;
        UINT width = 0, height = 0;
    };
    View MakeView(UINT width, UINT height, D3DMULTISAMPLE_TYPE samples, D3DFORMAT format) {
        View view;
        view.width = width;
        view.height = height;
        assert(SUCCEEDED(g_device->CreateRenderTarget(width, height, format, samples, 0, FALSE, &view.colour, nullptr)));
        assert(SUCCEEDED(g_device->CreateDepthStencilSurface(width, height, D3DFMT_D24S8, samples, 0, FALSE, &view.depth, nullptr)));
        return view;
    }

    void MakeObjects() {
        g_rigid = Compile<IDirect3DVertexShader9>(kCode3d, "Rigid", "vs_3_0");
        ID3DXBuffer* skinned = nullptr;
        assert(SUCCEEDED(D3DXAssembleShader(kSkinnedCode, std::strlen(kSkinnedCode), nullptr, nullptr, 0, &skinned, nullptr)));
        g_device->CreateVertexShader(static_cast<const DWORD*>(skinned->GetBufferPointer()), &g_skinnedShader);
        skinned->Release();
        g_flat = Compile<IDirect3DPixelShader9>(kCode3d, "Flat", "ps_3_0");
        g_leaf = Compile<IDirect3DPixelShader9>(kCode3d, "Leaf", "ps_3_0");
        g_flame = Compile<IDirect3DPixelShader9>(kCode3d, "Flame", "ps_3_0");
        g_ripple = Compile<IDirect3DPixelShader9>(kCode3d, "Ripple", "ps_2_0");
        const D3DVERTEXELEMENT9 elements[] = {{0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0},
                                              {0, 12, D3DDECLTYPE_FLOAT2, 0, D3DDECLUSAGE_TEXCOORD, 0}, D3DDECL_END()};
        g_device->CreateVertexDeclaration(elements, &g_layout);
        // A box from -1 to 1, each side its own four corners.
        float corners[24][5];
        WORD indices[36];
        for (int side = 0; side < 6; side++) {
            for (int i = 0; i < 4; i++) {
                const float u = i & 1 ? 1.0f : -1.0f, v = i & 2 ? 1.0f : -1.0f;
                float* corner = corners[side * 4 + i];
                corner[side / 2] = side & 1 ? 1.0f : -1.0f;
                corner[(side / 2 + 1) % 3] = u;
                corner[(side / 2 + 2) % 3] = v;
                corner[3] = u * 0.5f + 0.5f;
                corner[4] = 0.5f - v * 0.5f;
            }
            const int quad[] = {0, 1, 2, 2, 1, 3};
            for (int i = 0; i < 6; i++) {
                indices[side * 6 + i] = static_cast<WORD>(side * 4 + quad[i]);
            }
        }
        void* to = nullptr;
        assert(SUCCEEDED(g_device->CreateVertexBuffer(2 * sizeof(corners), 0, 0, D3DPOOL_MANAGED, &g_box, nullptr)));
        g_box->Lock(0, 0, &to, 0);
        std::memcpy(static_cast<uint8_t*>(to) + kBoxAt, corners, sizeof(corners));
        // Before it what is not to be drawn, as in the buffer all of the game's particles share: another shape, to be seen from anywhere.
        for (auto& corner : corners) {
            for (int i = 0; i < 3; i++) {
                corner[i] *= 9.0f;
            }
        }
        std::memcpy(to, corners, sizeof(corners));
        g_box->Unlock();
        assert(SUCCEEDED(g_device->CreateIndexBuffer(sizeof(indices), 0, D3DFMT_INDEX16, D3DPOOL_MANAGED, &g_boxIndices, nullptr)));
        g_boxIndices->Lock(0, 0, &to, 0);
        std::memcpy(to, indices, sizeof(indices));
        g_boxIndices->Unlock();
    }

    // Neither Direct3D nor DXVK gives a stream's offset back with a state block, but the one of when that was made. Wine does.
    HRESULT(WINAPI* g_apply)(IDirect3DStateBlock9*) = nullptr;
    HRESULT WINAPI ApplyWithoutOffset(IDirect3DStateBlock9* block) {
        const HRESULT done = g_apply(block);
        IDirect3DVertexBuffer9* buffer = nullptr;
        UINT offset = 0, stride = 0;
        g_device->GetStreamSource(0, &buffer, &offset, &stride);
        g_device->SetStreamSource(0, buffer, 0, stride);
        if (buffer != nullptr) {
            buffer->Release();
        }
        return done;
    }
    void LoseOffsets() {
        IDirect3DStateBlock9* block = nullptr;
        assert(SUCCEEDED(g_device->CreateStateBlock(D3DSBT_ALL, &block)));
        void** apply = *reinterpret_cast<void***>(block) + 5;
        DWORD had = 0;
        assert(VirtualProtect(apply, sizeof(*apply), PAGE_READWRITE, &had));
        g_apply = reinterpret_cast<decltype(g_apply)>(std::exchange(*apply, reinterpret_cast<void*>(&ApplyWithoutOffset)));
        VirtualProtect(apply, sizeof(*apply), had, &had);
        block->Release();
    }

    // Everything of the device's that could be left changed.
    std::vector<DWORD> Snapshot() {
        std::vector<DWORD> all;
        const auto add = [&](const void* data, size_t size) {
            const DWORD* words = static_cast<const DWORD*>(data);
            all.insert(all.end(), words, words + size / 4);
        };
        const auto object = [&](IUnknown* made) {
            all.push_back(reinterpret_cast<DWORD>(made));
            if (made != nullptr) {
                made->Release();
            }
        };
        for (DWORD i = 7; i < 210; i++) {
            all.push_back(State(g_device, static_cast<D3DRENDERSTATETYPE>(i)));
        }
        for (DWORD i = 0; i < 20; i++) {
            const DWORD stage = i < 16 ? i : D3DVERTEXTEXTURESAMPLER0 + i - 16;
            IDirect3DBaseTexture9* texture = nullptr;
            g_device->GetTexture(stage, &texture);
            object(texture);
            for (DWORD s = 1; s < 14; s++) {
                DWORD value = 0;
                g_device->GetSamplerState(stage, static_cast<D3DSAMPLERSTATETYPE>(s), &value);
                all.push_back(value);
            }
        }
        for (DWORD i = 0; i < 4; i++) {
            IDirect3DSurface9* target = nullptr;
            g_device->GetRenderTarget(i, &target);
            object(target);
        }
        IDirect3DSurface9* depth = nullptr;
        g_device->GetDepthStencilSurface(&depth);
        object(depth);
        D3DVIEWPORT9 viewport;
        g_device->GetViewport(&viewport);
        add(&viewport, sizeof(viewport));
        RECT scissor;
        g_device->GetScissorRect(&scissor);
        add(&scissor, sizeof(scissor));
        float constants[256][4] = {};
        g_device->GetVertexShaderConstantF(0, constants[0], 256);
        add(constants, sizeof(constants));
        float pixel[224][4] = {};
        g_device->GetPixelShaderConstantF(0, pixel[0], 224);
        add(pixel, sizeof(pixel));
        BOOL bools[16] = {};
        g_device->GetVertexShaderConstantB(0, bools, 16);
        add(bools, sizeof(bools));
        for (DWORD i = 0; i < 6; i++) {
            float plane[4] = {};
            g_device->GetClipPlane(i, plane);
            add(plane, sizeof(plane));
        }
        for (UINT i = 0; i < 8; i++) {
            IDirect3DVertexBuffer9* buffer = nullptr;
            UINT offset = 0, stride = 0, frequency = 0;
            g_device->GetStreamSource(i, &buffer, &offset, &stride);
            g_device->GetStreamSourceFreq(i, &frequency);
            object(buffer);
            all.insert(all.end(), {offset, stride, frequency});
        }
        IDirect3DIndexBuffer9* indices = nullptr;
        IDirect3DVertexShader9* vertexShader = nullptr;
        IDirect3DPixelShader9* pixelShader = nullptr;
        IDirect3DVertexDeclaration9* layout = nullptr;
        g_device->GetIndices(&indices);
        g_device->GetVertexShader(&vertexShader);
        g_device->GetPixelShader(&pixelShader);
        g_device->GetVertexDeclaration(&layout);
        object(indices);
        object(vertexShader);
        object(pixelShader);
        object(layout);
        return all;
    }

    void EndPass(void (*after)() = nullptr) {
        const std::vector<DWORD> before = Snapshot();
        Heat::PassEnded(g_device);
        assert(Snapshot() == before);
        if (after != nullptr) {
            after();
        }
        g_device->EndScene();
    }

    void Begin(const View& view, float nearest, float farthest, bool clear, float from = kNear) {
        const float kLens = ::kLens * (view.width == kWidth ? g_zoom : 1.0f);
        g_device->SetRenderTarget(0, view.colour);
        g_device->SetDepthStencilSurface(view.depth);
        if (clear) {
            g_device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0xFF203050, 1.0f, 0);
        }
        const D3DVIEWPORT9 viewport = {0, 0, view.width, view.height, nearest, farthest};
        g_device->SetViewport(&viewport);
        g_device->BeginScene();
        const float a = kFar / (kFar - from), b = -from * a;
        const float wide = kLens * static_cast<float>(view.height) / static_cast<float>(view.width);
        // By rows, as the engine has them.
        const float rows[4][4] = {{wide, 0, 0, 0}, {0, 0, kLens, 0}, {0, a, 0, b}, {0, 1, 0, 0}};
        g_device->SetVertexShaderConstantF(0, rows[0], 4);
        const float projection[4][4] = {{wide, 0, 0, 0}, {0, kLens, 0, 0}, {0, 0, -a, b}, {0, 0, -1, 0}};
        g_device->SetVertexShaderConstantF(8, projection[0], 4);
        const float eye[4] = {kEye.x, kEye.y, kEye.z, 0}, part[4] = {kEyePart.x, kEyePart.y, kEyePart.z, 0};
        g_device->SetVertexShaderConstantF(45, eye, 1);
        g_device->SetVertexShaderConstantF(59, part, 1);
        for (const auto& [state, value] : {std::pair{D3DRS_CULLMODE, DWORD{D3DCULL_NONE}}, std::pair{D3DRS_ZENABLE, DWORD{TRUE}},
                                           std::pair{D3DRS_ZWRITEENABLE, DWORD{TRUE}}, std::pair{D3DRS_ZFUNC, DWORD{D3DCMP_LESSEQUAL}},
                                           std::pair{D3DRS_ALPHABLENDENABLE, DWORD{FALSE}}, std::pair{D3DRS_ALPHATESTENABLE, DWORD{FALSE}},
                                           std::pair{D3DRS_ALPHAREF, DWORD{128}}, std::pair{D3DRS_ALPHAFUNC, DWORD{D3DCMP_GREATER}}}) {
            g_device->SetRenderState(state, value);
        }
    }

    float g_dimmed = 1.0f; // of what is solid, its colour's share that the night leaves

    // One draw as the engine makes it: its permutation, its parameters, then the draw. A box from corner to corner,
    // about a place which the world matrix gives in two parts.
    void Box(uint64_t permutation, const Vec& place, const Vec& least, const Vec& most, D3DCOLORVALUE colour, IDirect3DPixelShader9* pixel,
             uint32_t triangles = 12) {
        const bool skinned = (permutation & Bit(20)) != 0;
        const Vec part = {0.125f, 0.25f, 0.5f};
        Field<uint64_t>(g_manager, 0x30) = permutation;
        Field<uint32_t>(g_provider, 0) = kTransform;
        Field<float>(g_provider, 0x34) = place.x - part.x;
        Field<float>(g_provider, 0x44) = place.y - part.y;
        Field<float>(g_provider, 0x54) = place.z - part.z;
        Field<Vec>(g_provider, 0x78) = part;
        for (int i = 0; i < 3; i++) {
            Field<float>(g_provider, 0x28 + 20 * i) = 1.0f;
        }
        const uint8_t* providers[] = {g_other, g_emitting != nullptr ? g_emitting->Material() + 0x10 : g_other, g_provider};
        if (g_queued) {
            reinterpret_cast<ParametersFn>(g_detours.at(0x41B130))(g_other, nullptr, providers, 3);
        }
        const Vec half = {(most.x - least.x) / 2, (most.y - least.y) / 2, (most.z - least.z) / 2};
        const Vec middle = {least.x + half.x, least.y + half.y, least.z + half.z};
        const float world[3][4] = {{half.x, 0, 0, place.x + middle.x}, {0, half.y, 0, place.y + middle.y}, {0, 0, half.z, place.z + middle.z}};
        g_device->SetVertexShaderConstantF(71, world[0], 3);
        const float bones[4][4] = {{0, 0, 0, 1}, {0, 0, 0, 1}, {}, {}};
        g_device->SetVertexShaderConstantF(200, bones[0], 4);
        const BOOL grown = TRUE;
        g_device->SetVertexShaderConstantB(3, &grown, 1);
        if (colour.a == 1.0f) {
            colour.r *= g_dimmed, colour.g *= g_dimmed, colour.b *= g_dimmed;
        }
        g_device->SetPixelShaderConstantF(0, &colour.r, 1);
        g_device->SetVertexShader(skinned ? g_skinnedShader : g_rigid);
        g_device->SetPixelShader(pixel);
        g_device->SetVertexDeclaration(g_layout);
        g_device->SetStreamSource(0, g_box, kBoxAt, 20);
        g_device->SetIndices(g_boxIndices);
        const std::vector<DWORD> before = Snapshot();
        if (triangles != 0) {
            reinterpret_cast<DrawIndexedFn>(g_detours.at(0x423AF0))(g_wrapper, nullptr, 0, 0, 0, 24, 0, triangles);
        } else {
            reinterpret_cast<DrawFn>(g_detours.at(0x423A70))(g_wrapper, nullptr, 2, 0, 22);
        }
        assert(Snapshot() == before);
        // What was kept must not depend on what comes after.
        const float junk[60][4] = {};
        g_device->SetVertexShaderConstantF(71, junk[0], 60);
        const BOOL shrunk = FALSE;
        g_device->SetVertexShaderConstantB(3, &shrunk, 1);
    }

    void Man(const Thing& man, uint64_t pass) {
        const Vec& at = man.place;
        Box(47 | kSkinning | pass, at, {-0.25f, -0.15f, 0.0f}, {0.25f, 0.15f, 1.45f}, {0.3f, 0.3f, 0.2f, 1}, g_flat);
        Box(53 | kSkinning | pass, at, {-0.12f, -0.12f, 1.45f}, {0.12f, 0.12f, 1.75f}, {0.4f, 0.25f, 0.2f, 1}, g_flat);
        Box(53 | kSkinning | pass, at, {-0.37f, -0.1f, 0.75f}, {-0.25f, 0.1f, 0.95f}, {0.4f, 0.25f, 0.2f, 1}, g_flat);
        // A hat, by the shader anything may have.
        Box(1 | kSkinning | pass, at, {-0.17f, -0.17f, 1.7f}, {0.17f, 0.17f, 1.8f}, {0.2f, 0.2f, 0.1f, 1}, g_flat);
    }
    // A bonnet and the cabin after it, the bonnet at the end nearer or farther along y.
    void Car(const Thing& car, float front) {
        Box(55, car.place, {-0.9f, front < 0 ? -1.7f : 1.0f, 0.3f}, {0.9f, front < 0 ? -1.0f : 1.7f, 1.2f}, {0.4f, 0.4f, 0.45f, 1}, g_flat);
        Box(55, car.place, {-0.9f, front < 0 ? -1.0f : -2.0f, 0.3f}, {0.9f, front < 0 ? 2.0f : 1.0f, 1.7f}, {0.4f, 0.4f, 0.45f, 1}, g_flat);
    }

    const Vec kTuft = {-6.2f, 9.0f, -1.6f}, kFarTuft = {34.0f, 40.0f, -1.6f};
    constexpr float kFarTall = 1.6f * 40.0f / 9.0f; // as tall in the picture
    void World(uint64_t pass) {
        const Vec origin = FromEye(0, 0, 0);
        Box(80 | pass, origin, {-500.0f, 1.0f, -1.7f}, {500.0f, 900.0f, -1.6f}, {0.35f, 0.3f, 0.2f, 1}, g_flat);
        Box(1 | pass, origin, {0.95f, 7.0f, -1.6f}, {2.0f, 7.2f, 0.6f}, {0.5f, 0.45f, 0.4f, 1}, g_flat);
        Man(g_alive, pass);
        Man(g_hidden, pass);
        Man(g_wading, pass);
        // On his back.
        Box(47 | kSkinning | pass, g_corpse.place, {-0.7f, -0.3f, 0.0f}, {0.7f, 0.3f, 0.3f}, {0.3f, 0.3f, 0.2f, 1}, g_flat);
        Box(53 | kSkinning | pass, g_corpse.place, {0.7f, -0.15f, 0.0f}, {1.0f, 0.15f, 0.3f}, {0.4f, 0.25f, 0.2f, 1}, g_flat);
        Box(53 | kSkinning | pass, g_beast.place, {-1.0f, -0.4f, 0.6f}, {1.0f, 0.4f, 1.6f}, {0.4f, 0.3f, 0.2f, 1}, g_flat);
        Box(1 | kSkinning | pass, g_bird.place, {-0.15f, -0.15f, 0.0f}, {0.15f, 0.15f, 0.3f}, {0.6f, 0.6f, 0.6f, 1}, g_flat);
        Car(g_facing, -1.0f);
        Car(g_leaving, 1.0f);
        g_device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
        g_device->SetRenderState(D3DRS_ZFUNC, pass != 0 ? D3DCMP_LESSEQUAL : D3DCMP_EQUAL);
        Box(49 | Bit(29) | pass, FromEye(kTuft.x, kTuft.y, kTuft.z), {-0.8f, 0.0f, 0.0f}, {0.8f, 0.001f, 1.6f}, {0.2f, 0.4f, 0.1f, 1}, g_leaf);
        Box(49 | Bit(29) | pass, FromEye(kFarTuft.x, kFarTuft.y, kFarTuft.z), {-0.5f * kFarTall, 0.0f, 0.0f},
            {0.5f * kFarTall, 0.001f, kFarTall}, {0.2f, 0.4f, 0.1f, 1}, g_leaf);
        g_device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        g_device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    }

    // A scope's lens, which looks a little beside itself: at the living man's face.
    const Screen::Lens kGlass = {Module::None, 670.0f, 340.0f, 126.0f, 640.0f - 187.2f, 360.0f};

    // Before the water, as near.
    Vec OverWater() { return FromEye(-0.139f, 0.5f, -0.033f - g_raised); }
    // Before that face, half a metre off.
    Vec SightPlace() {
        const Vec& face = g_alive.place;
        const float away = 0.5f / 6.0f;
        return FromEye((face.x - kEye.x - kEyePart.x) * away, 0.5f, (face.z + 1.6f - kEye.z - kEyePart.z) * away - g_raised);
    }

    // Of one of Bullet Time's rings, by its own hook on the sky's pass, a bar of the crest from `top` to `bottom`, `away` metres off:
    // it bends into view there what is seen at `from`, and its own shader lights it too.
    void Crest(const Vec& top, const Vec& bottom, const Vec& from, float strength, float away) {
        struct Vertex {
            float x, y, z, rhw;
            D3DCOLOR colour;
            float at[4], axes[4];
        };
        const POINT high = Pixel(top), low = Pixel(bottom), seen = Pixel(from);
        const float left = static_cast<float>(high.x) - 3.0f, a = kFar / (kFar - kNear), z = a - kNear * a / away;
        const float axis[2] = {static_cast<float>(high.x - seen.x) / (0.42f * strength * kWidth), static_cast<float>(high.y - seen.y) / (0.42f * strength * kHeight)};
        Vertex corners[6];
        constexpr int kCorners[6][2] = {{0, 0}, {1, 0}, {0, 1}, {0, 1}, {1, 0}, {1, 1}};
        for (int i = 0; i < 6; i++) {
            const float x = left + 6.0f * static_cast<float>(kCorners[i][0]), y = kCorners[i][1] != 0 ? static_cast<float>(low.y) + 3.0f : static_cast<float>(high.y) - 3.0f;
            corners[i] = {x, y, z, 1.0f, D3DCOLOR_ARGB(static_cast<int>(strength * 255.0f), 255, 255, 255),
                          {0.62f, 0.0f, (x + 0.5f) / kWidth, (y + 0.5f) / kHeight}, {axis[0], axis[1], 0.0f, 0.0f}};
        }
        const D3DVIEWPORT9 whole = {0, 0, kWidth, kHeight, 0.0f, 1.0f};
        g_device->SetViewport(&whole);
        g_device->SetVertexShader(nullptr);
        g_device->SetPixelShader(g_ripple);
        g_device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX2 | D3DFVF_TEXCOORDSIZE4(0) | D3DFVF_TEXCOORDSIZE4(1));
        for (const auto& [state, value] : {std::pair{D3DRS_ZWRITEENABLE, 0ul}, std::pair{D3DRS_ALPHABLENDENABLE, 1ul}, std::pair{D3DRS_SRCBLEND, 0ul + D3DBLEND_SRCALPHA},
                                           std::pair{D3DRS_DESTBLEND, 0ul + D3DBLEND_INVSRCALPHA}}) {
            g_device->SetRenderState(state, value);
        }
        for (const auto& [state, value] : {std::pair{D3DSAMP_MINFILTER, 0ul + D3DTEXF_LINEAR}, std::pair{D3DSAMP_MAGFILTER, 0ul + D3DTEXF_LINEAR}, std::pair{D3DSAMP_MIPFILTER, 0ul + D3DTEXF_NONE},
                                           std::pair{D3DSAMP_SRGBTEXTURE, 0ul}, std::pair{D3DSAMP_ADDRESSU, 0ul + D3DTADDRESS_CLAMP}, std::pair{D3DSAMP_ADDRESSV, 0ul + D3DTADDRESS_CLAMP}}) {
            g_device->SetSamplerState(0, state, value);
        }
        g_device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 2, corners, sizeof(corners[0]));
        const std::vector<DWORD> before = Snapshot();
        Heat::Ripple(g_device, corners, 2, sizeof(corners[0]));
        assert(Snapshot() == before);
    }

    const Vec kGround = FromEye(-0.9f, 6.0f, -1.6f), kInSmoke = FromEye(2.6f, 5.0f, -1.3f);
    void Rings() {
        // Between the wall and the sky.
        Crest(FromEye(1.5f, 7.0f, 1.5f), FromEye(1.5f, 7.0f, 0.0f), Beside(g_alive, 0, 0, 1.6f), 1.0f, 8.0f);
        // Nothing is bent there that differs: the ground beside the ground, and it again where smoke comes later.
        Crest(kGround, kGround, FromEye(-0.95f, 6.0f, -1.6f), 1.0f, 3.0f);
        Crest(kInSmoke, kInSmoke, FromEye(2.65f, 5.0f, -1.3f), 0.17f, 4.0f);
        // And the gun, of which the world's heat has no more than where it is.
        Crest(FromEye(2.2f, 7.0f, 1.5f), FromEye(2.2f, 7.0f, 1.5f), Beside(g_gunThing, 0.0f, -0.09f, 0.055f), 1.0f, 8.0f);
    }

    constexpr float kFlameX = 2.0f;
    // The frame's passes in the engine's order.
    Vec Watch() { return FromEye(0.21f, 0.355f, -0.265f); }
    // What is seen so far beside the middle of the gun's near end, 30 cm away, but is so far ahead.
    Vec OnGun(float x, float ahead) { return FromEye((0.25f + x) * ahead / 0.3f, ahead, -0.2f * ahead / 0.3f); }

    void Frame(const View& main, const View& reflection, const View& scope, const View& late) {
        Begin(reflection, 0.0f, 1.0f, true);
        World(0);
        EndPass();
        Begin(reflection, 0.999f, 1.0f, false);
        EndPass();
        // Each has got the memory of the other by now.
        std::swap(g_engineSmoke.Material(), g_roadDust.Material());
        for (const View* view : {&scope, &main}) {
            if (view == &main) {
                // The first person, squeezed against the eye: a gun, and the hand that holds it.
                Begin(main, 0.0f, 0.001f, true);
                Box(56 | Bit(15), g_gunThing.place, {-0.02f, -0.4f, -0.02f}, {0.02f, 0.6f, 0.02f}, {0.1f, 0.1f, 0.1f, 1}, g_flat);
                // Its rear sight, well above the barrel.
                Box(56 | Bit(15), g_gunThing.place, {-0.02f, -0.1f, 0.04f}, {0.02f, -0.08f, 0.07f}, {0.1f, 0.1f, 0.1f, 1}, g_flat);
                Box(53 | kSkinning | Bit(15), FromEye(0.25f, 0.45f, -0.25f), {-0.05f, -0.08f, -0.05f}, {0.05f, 0.08f, 0.05f}, {0.4f, 0.25f, 0.2f, 1}, g_flat);
                // The case of the watch on its wrist, by itself a ring.
                Box(1 | Bit(15), Watch(), {-0.011f, 0.0f, -0.011f}, {-0.005f, 0.01f, 0.011f}, {0.1f, 0.1f, 0.1f, 1}, g_flat, 1234);
                if (g_sight != Module::None) {
                    // Its housing, all round where it looks.
                    Box(1 | Bit(15), SightPlace(), {-0.03f, -0.07f, -0.03f}, {0.03f, 0.01f, 0.03f}, {0.1f, 0.1f, 0.1f, 1}, g_flat, SightOf(g_sight).body);
                    if (g_reloading) {
                        Box(53 | kSkinning | Bit(15), SightPlace(), {0.0f, -0.1f, -0.03f}, {0.04f, -0.09f, 0.03f}, {0.4f, 0.25f, 0.2f, 1}, g_flat);
                    }
                }
                if (g_lensUp) {
                    // Depth just behind the gun all round where the lens looks, which hides the magnified world there.
                    const LONG half = static_cast<LONG>(1.1f * kGlass.radius) + 4;
                    const LONG x = static_cast<LONG>(kGlass.lookX), y = static_cast<LONG>(kGlass.lookY), right = kWidth, bottom = kHeight;
                    const D3DRECT round[] = {{0, 0, right, y - half}, {0, y + half, right, bottom}, {0, y - half, x - half, y + half}, {x + half, y - half, right, y + half}};
                    g_device->Clear(4, round, D3DCLEAR_ZBUFFER, 0, 0.5f, 0);
                }
                EndPass();
            }
            Begin(*view, 0.0f, 1.0f, view == &scope);
            World(Bit(15));
            // Seen by the sun alone.
            g_device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            Box(53 | kSkinning | Bit(8), FromEye(-6.0f, 12.0f, 1.0f), {-1.0f, -1.0f, -1.0f}, {1.0f, 1.0f, 1.0f}, {1, 1, 1, 1}, g_flat);
            g_device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
            EndPass();
            Begin(*view, 0.0f, 1.0f, false);
            World(0);
            EndPass();
            Begin(*view, 0.999f, 1.0f, false);
            EndPass(view == &main ? &Rings : nullptr);
            Begin(*view, 0.0f, 1.0f, false);
            g_device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            g_device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            g_device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
            g_device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
            Box(83, FromEye(0, 0, 0), {-9.0f, 10.0f, -1.2f}, {-3.0f, 30.0f, -1.199f}, {0.1f, 0.2f, 0.3f, 0.6f}, g_flat);
            // A waterfall as bright as day before the sky, and the hem of it over a man; and dust, there and over his neighbour.
            g_emitting = &g_fallSpray;
            Box(57, FromEye(3.0f, 12.0f, 4.0f), {-0.5f, 0.0f, -0.6f}, {0.5f, 0.001f, 0.6f}, {0.9f, 0.9f, 0.9f, 0.9f}, g_flat);
            Box(57, FromEye(3.0f, 11.9f, 4.0f), {-0.5f, 0.0f, 0.0f}, {0.5f, 0.001f, 0.6f}, {0.9f, 0.9f, 0.9f, 0.9f}, g_flat);
            Box(57, Beside(g_wading, 0.0f, -1.0f, 1.0f), {-0.5f, 0.0f, 0.0f}, {0.5f, 0.001f, 0.2f}, {0.9f, 0.9f, 0.9f, 0.3f}, g_flat); // both its faces: half in all
            g_emitting = &g_roadDust;
            Box(57, FromEye(4.6f, 12.0f, 4.0f), {-0.5f, 0.0f, -0.6f}, {0.5f, 0.001f, 0.6f}, {0.9f, 0.9f, 0.9f, 0.9f}, g_flat);
            Box(57, Beside(g_alive, 0.0f, -1.0f, 1.0f), {-0.5f, 0.0f, 0.0f}, {0.5f, 0.001f, 0.8f}, {0.9f, 0.9f, 0.9f, 0.9f}, g_flat);
            // Of the same texture an engine's smoke, before the sky and the ground, and then a fall's spray; and smoke again on both.
            for (const auto& [system, x] : {std::pair{&g_engineSmoke, -3.2f}, {&g_fallSpray, -4.4f}, {&g_engineSmoke, -4.7f}}) {
                g_emitting = system;
                Box(57, FromEye(x, 12.0f, 4.0f), {-0.5f, 0.0f, -0.6f}, {0.5f, 0.001f, 0.6f}, {0.1f, 0.1f, 0.1f, 0.5f}, g_flat);
            }
            Box(57, FromEye(2.6f, 5.0f, -1.3f), {-0.3f, 0.0f, -0.2f}, {0.3f, 0.001f, 0.2f}, {0.1f, 0.1f, 0.1f, 0.9f}, g_flat);
            // What a round throws up, of the ground before the sky, and of the river before the river.
            g_emitting = &g_shotDust;
            Box(57, FromEye(-2.35f, 12.0f, 4.0f), {-0.2f, 0.0f, -0.6f}, {0.2f, 0.001f, 0.6f}, {0.1f, 0.1f, 0.1f, 0.9f}, g_flat);
            g_emitting = &g_shotSplash;
            Box(57, FromEye(-4.6f, 14.0f, -1.0f), {-0.15f, 0.0f, -0.15f}, {0.15f, 0.001f, 0.15f}, {0.9f, 0.9f, 0.9f, 0.9f}, g_flat);
            Box(57 | Bit(32), FromEye(2.1f, 12.0f, 4.0f), {-0.2f, 0.0f, -0.6f}, {0.2f, 0.001f, 0.6f}, {0.3f, 0.3f, 0.3f, 1}, g_flat);
            // Blood out of his chest, before the ground too; and a syringe before him, see-through and so drawn as late, and a pane that is no such thing.
            g_emitting = &g_woundBlood;
            Box(57, Beside(g_alive, 0.42f, -0.5f, 0.95f), {-0.12f, 0.0f, -0.05f}, {0.12f, 0.001f, 0.05f}, {0.3f, 0.0f, 0.0f, 0.9f}, g_flat);
            Box(1, Beside(g_alive, -0.1f, -0.5f, 0.95f), {-0.04f, 0.0f, -0.04f}, {0.04f, 0.001f, 0.04f}, {0.9f, 0.9f, 0.9f, 0.5f}, g_flat, 756);
            Box(1, Beside(g_alive, 0.1f, -0.5f, 0.95f), {-0.04f, 0.0f, -0.04f}, {0.04f, 0.001f, 0.04f}, {0.9f, 0.9f, 0.9f, 0.5f}, g_flat);
            g_emitting = &g_engineSmoke;
            // With the smoke's shader and all, what the game never shows: without colour, not as puffs are drawn, or into another picture.
            const auto unseen = [](float x, uint32_t triangles) {
                Box(57, FromEye(x, 12.0f, 4.0f), {-0.2f, 0.0f, -0.6f}, {0.2f, 0.001f, 0.6f}, {0.1f, 0.1f, 0.1f, 0.5f}, g_flat, triangles);
            };
            g_device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
            unseen(-1.8f, 12);
            g_device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
            unseen(-1.2f, 0);
            D3DVIEWPORT9 viewport;
            g_device->GetViewport(&viewport);
            D3DVIEWPORT9 sky = viewport;
            sky.MinZ = 0.999f;
            g_device->SetViewport(&sky);
            unseen(0.0f, 12);
            g_device->SetRenderTarget(0, late.colour);
            g_device->SetViewport(&viewport);
            if (view == &main) {
                unseen(-0.6f, 12);
            }
            g_device->SetRenderTarget(0, view->colour);
            g_device->SetViewport(&viewport);
            g_emitting = &g_woodFire;
            g_device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
            g_device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
            // A flame behind the wall's edge, and one that only bends the light.
            Box(57 | Bit(32), FromEye(kFlameX, 8.5f, -0.6f), {-0.5f, 0.0f, -0.6f}, {0.5f, 0.001f, 0.6f}, {2.0f, 0.9f, 0.2f, 1}, g_flame);
            Box(57 | Bit(32) | Bit(40), FromEye(-2.0f, 20.0f, 3.0f), {-1, 0, -1}, {1, 0.001f, 1}, {2.0f, 0.9f, 0.2f, 1}, g_flame);
            // As blended as that a box past the queue, with the flame's shader still in place; and the sun on a splash.
            g_queued = false;
            Box(57 | Bit(32), FromEye(1.0f, 12.0f, 4.0f), {-0.2f, 0.0f, -0.6f}, {0.2f, 0.001f, 0.6f}, {0.3f, 0.3f, 0.3f, 1}, g_flat);
            g_queued = true;
            g_emitting = &g_fallSpray;
            Box(57 | Bit(32), FromEye(1.6f, 12.0f, 4.0f), {-0.2f, 0.0f, -0.6f}, {0.2f, 0.001f, 0.6f}, {0.3f, 0.3f, 0.3f, 1}, g_flat);
            g_emitting = nullptr;
            EndPass();
            if (view == &main) {
                // The watch's dial and strap, which are blended, so that they come with the colour: from nearer the eye as well.
                Begin(main, 0.0f, 1.0f, false, 0.01f);
                g_device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
                Box(54, Watch(), {-0.005f, 0.004f, -0.011f}, {0.003f, 0.006f, 0.011f}, {0.1f, 0.1f, 0.1f, 1}, g_flat, 240);
                Box(1, Watch(), {0.003f, 0.004f, -0.011f}, {0.011f, 0.006f, 0.011f}, {0.1f, 0.1f, 0.1f, 1}, g_flat, 80);
                // A syrette before the hand, and a pane that is no such thing: both farther from the watch than what is on that.
                Box(1, FromEye(0.212f, 0.3f, -0.222f), {-0.007f, 0.0f, -0.007f}, {0.007f, 0.001f, 0.007f}, {0.9f, 0.9f, 0.9f, 0.5f}, g_flat, 264);
                Box(1, FromEye(0.2f, 0.3f, -0.2f), {-0.003f, 0.0f, -0.003f}, {0.003f, 0.001f, 0.003f}, {0.9f, 0.9f, 0.9f, 0.5f}, g_flat);
                // Before the gun's near end blood and a flame, and a flame beyond all of the gun.
                g_device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
                g_device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
                g_device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
                const auto puff = [](uint64_t permutation, const Vec& at, IDirect3DPixelShader9* pixel) {
                    Box(permutation, at, {-0.004f, 0.0f, -0.004f}, {0.004f, 0.0001f, 0.004f}, {2.0f, 0.9f, 0.2f, 0.9f}, pixel);
                };
                g_emitting = &g_woundBlood;
                puff(57, OnGun(0.01f, 0.28f), g_flat);
                g_emitting = &g_woodFire;
                g_device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
                g_device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
                puff(57 | Bit(32), OnGun(-0.01f, 0.28f), g_flame);
                puff(57 | Bit(32), OnGun(0.0f, 1.5f), g_flame);
                g_emitting = nullptr;
                g_device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
                g_device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
                // A dot that hangs in a sight's glass.
                Box(54, FromEye(0.25f, 0.34f, -0.17f), {-0.01f, 0.0f, -0.01f}, {0.01f, 0.001f, 0.01f}, {2.0f, 0.1f, 0.1f, 1}, g_flat);
                EndPass();
            }
            if (view == &main && g_sight != Module::None) {
                // The gun's colour, and its depth again with it: not squeezed any more, but from nearer the eye than the world's. Its stencil
                // is its own as well.
                Begin(main, 0.0f, 1.0f, false, 0.01f);
                g_device->Clear(0, nullptr, D3DCLEAR_STENCIL, 0, 1.0f, 0);
                g_device->SetRenderState(D3DRS_STENCILENABLE, TRUE);
                g_device->SetRenderState(D3DRS_STENCILREF, 0x80);
                g_device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
                g_device->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
                Box(1, SightPlace(), {-0.03f, -0.07f, -0.03f}, {0.03f, 0.01f, 0.03f}, {0.1f, 0.1f, 0.1f, 1}, g_flat, SightOf(g_sight).body);
                Box(56, OverWater(), {-0.02f, 0.0f, -0.02f}, {0.02f, 0.01f, 0.02f}, {0.1f, 0.1f, 0.1f, 1}, g_flat);
                // Its flash, beyond it, and where the gun is not.
                g_device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_NOTEQUAL);
                g_device->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
                g_device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
                g_device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
                g_emitting = &g_woodFire;
                Box(57 | Bit(32), Beside(g_alive, 0.27f, -0.5f, 1.75f - g_raised), {-0.07f, 0.0f, -0.07f}, {0.07f, 0.001f, 0.07f}, {2.0f, 0.9f, 0.2f, 1}, g_flame);
                g_device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
                Box(57 | Bit(32), Beside(g_alive, -0.27f, -0.5f, 1.75f - g_raised), {-0.07f, 0.0f, -0.07f}, {0.07f, 0.001f, 0.07f}, {2.0f, 0.9f, 0.2f, 1}, g_flame);
                g_emitting = nullptr;
                EndPass();
            }
        }
        // With water in sight the game ends another pass as far away and as wide, in another format, with little in it.
        Begin(late, 0.0f, 1.0f, true);
        g_device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        Box(83, FromEye(0, 0, 0), {-9.0f, 10.0f, -1.2f}, {-3.0f, 30.0f, -1.199f}, {0.1f, 0.2f, 0.3f, 1}, g_flat);
        EndPass();
        Begin(late, 0.999f, 1.0f, false);
        EndPass();
        IDirect3DSurface9* back = nullptr;
        g_device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
        g_device->StretchRect(main.colour, nullptr, back, nullptr, D3DTEXF_NONE);
        g_device->SetRenderTarget(0, back);
        g_device->SetDepthStencilSurface(nullptr);
        back->Release();
        g_device->BeginScene();
        EndPass();
    }

    // The heat, read back.
    struct Picture {
        std::vector<uint8_t> red, green;
        // How much warmer than the ground.
        float Over(const Vec& place) const {
            const POINT at = Pixel(place);
            return green[at.y * kWidth + at.x] / 255.0f;
        }
        float At(const Vec& place) const {
            const POINT at = Pixel(place);
            assert(at.x >= 0 && at.y >= 0 && at.x < static_cast<LONG>(kWidth) && at.y < static_cast<LONG>(kHeight));
            return red[at.y * kWidth + at.x] / 255.0f;
        }
    };
    Picture Read(const char* file, const Screen::Lens& lens = {}, bool gun = true, IDirect3DTexture9* light = nullptr) {
        // As screen.cpp leaves the device.
        g_device->BeginScene();
        for (const D3DRENDERSTATETYPE state : {D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_ALPHATESTENABLE}) {
            g_device->SetRenderState(state, FALSE);
        }
        g_device->SetVertexShader(nullptr);
        IDirect3DTexture9* heat = gun ? Heat::Texture(g_device, lens) : Heat::WithoutGun();
        g_device->EndScene();
        assert(heat != nullptr);
        IDirect3DSurface9 *from = nullptr, *to = nullptr;
        heat->GetSurfaceLevel(0, &from);
        if (light != nullptr) {
            IDirect3DSurface9* bright = nullptr;
            light->GetSurfaceLevel(0, &bright);
            from->Release();
            assert(SUCCEEDED(g_device->CreateRenderTarget(kWidth, kHeight, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &from, nullptr)));
            assert(SUCCEEDED(g_device->StretchRect(bright, nullptr, from, nullptr, D3DTEXF_NONE)));
            bright->Release();
        }
        D3DSURFACE_DESC shape;
        from->GetDesc(&shape);
        assert(shape.Width == kWidth && shape.Height == kHeight);
        g_device->CreateOffscreenPlainSurface(kWidth, kHeight, shape.Format, D3DPOOL_SYSTEMMEM, &to, nullptr);
        assert(SUCCEEDED(g_device->GetRenderTargetData(from, to)));
        if (file != nullptr) {
            assert(SUCCEEDED(D3DXSaveSurfaceToFileA(file, D3DXIFF_PNG, to, nullptr, nullptr)));
        }
        Picture picture;
        D3DLOCKED_RECT locked;
        to->LockRect(&locked, nullptr, D3DLOCK_READONLY);
        for (UINT y = 0; y < kHeight; y++) {
            for (UINT x = 0; x < kWidth; x++) {
                picture.red.push_back(static_cast<const uint8_t*>(locked.pBits)[y * locked.Pitch + x * 4 + 2]);
                picture.green.push_back(static_cast<const uint8_t*>(locked.pBits)[y * locked.Pitch + x * 4 + 1]);
            }
        }
        to->UnlockRect();
        to->Release();
        from->Release();
        return picture;
    }

    // Whether the thermal sight's screen is seen so far from its middle to its side, drawn against the first person's depth as screen.cpp does.
    bool ScreenSeen(float side) {
        IDirect3DTexture9* const depth = Heat::Near();
        assert(depth != nullptr);
        IDirect3DSurface9 *target = nullptr, *had = nullptr, *deep = nullptr, *own = nullptr;
        g_device->CreateRenderTarget(kWidth, kHeight, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, TRUE, &target, nullptr);
        depth->GetSurfaceLevel(0, &own);
        g_device->GetRenderTarget(0, &had);
        g_device->GetDepthStencilSurface(&deep);
        g_device->BeginScene();
        g_device->SetTexture(1, nullptr);
        g_device->SetDepthStencilSurface(nullptr);
        g_device->SetRenderTarget(0, target);
        g_device->SetDepthStencilSurface(own);
        g_device->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
        for (const auto& [state, value] : {std::pair{D3DRS_ZENABLE, 1ul}, std::pair{D3DRS_ZWRITEENABLE, 0ul}, std::pair{D3DRS_ZFUNC, 0ul + D3DCMP_LESSEQUAL},
                                           std::pair{D3DRS_ALPHABLENDENABLE, 0ul}, std::pair{D3DRS_COLORWRITEENABLE, 0xFul}, std::pair{D3DRS_LIGHTING, 0ul},
                                           std::pair{D3DRS_CULLMODE, 0ul + D3DCULL_NONE}}) {
            g_device->SetRenderState(state, value);
        }
        g_device->SetVertexShader(nullptr);
        g_device->SetPixelShader(g_flat);
        const float white[4] = {1, 1, 1, 1};
        g_device->SetPixelShaderConstantF(0, white, 1);
        g_device->SetFVF(D3DFVF_XYZRHW);
        const auto& at = g_window.corners;
        const auto& z = g_window.depth;
        const float quad[4][4] = {{at[0][0], at[0][1], z[0], 1}, {at[1][0], at[1][1], z[1], 1}, {at[3][0], at[3][1], z[3], 1}, {at[2][0], at[2][1], z[2], 1}};
        g_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
        g_device->EndScene();
        g_device->SetDepthStencilSurface(nullptr);
        g_device->SetRenderTarget(0, had);
        g_device->SetDepthStencilSurface(deep);
        D3DLOCKED_RECT locked = {};
        assert(SUCCEEDED(target->LockRect(&locked, nullptr, D3DLOCK_READONLY)));
        const auto x = static_cast<LONG>(0.5f * (at[0][0] + at[1][0]) + 0.5f * side * (at[1][0] - at[0][0])), y = static_cast<LONG>(0.5f * (at[0][1] + at[3][1]));
        const bool seen = static_cast<const uint8_t*>(locked.pBits)[y * locked.Pitch + x * 4 + 2] > 128;
        target->UnlockRect();
        for (IDirect3DSurface9* one : {target, had, deep, own}) {
            if (one != nullptr) {
                one->Release();
            }
        }
        return seen;
    }

    void Expect(const char* what, float seen, float least, float most) {
        std::printf("  %-34s %.2f  (%.2f to %.2f)\n", what, static_cast<double>(seen), static_cast<double>(least), static_cast<double>(most));
        assert(seen >= least && seen <= most);
    }

    void Wait(float seconds, bool on) {
        for (int i = 0; i < static_cast<int>(seconds * 10.0f); i++) {
            g_ticks += 100;
            Field<float>(g_weather, 0x260) += 1.44f; // as fast as the game's clock goes by day
            reinterpret_cast<MoveFn>(g_detours.at(0x6EE10))(g_facing.component, nullptr, 0.1f);
            reinterpret_cast<MoveFn>(g_detours.at(0x6EE10))(g_leaving.component, nullptr, 0.1f);
            Heat::Want(on);
        }
    }

    // Whoever comes into the world is watched from then on, however he dies.
    void CheckLives() {
        const void* soldier[0x60 / 4] = {}, *crate[0x60 / 4] = {};
        soldier[1] = At<const void*>(0x657D60);
        crate[1] = At<const void*>(0x657D30); // what they all are
        static Thing burnt, long_, box;
        const auto comes = [](Thing& thing, const void* const* table) {
            if (std::exchange(Field<const void*>(thing.component, 0), table) == nullptr) {
                thing.Put({});
            }
            reinterpret_cast<ActivateFn>(g_detours.at(0x711110))(thing.component);
        };
        const auto dead = [](const Thing& thing) { return Find(g_lives, thing.component)->dead; };
        comes(burnt, soldier);
        comes(burnt, soldier);
        comes(box, crate);
        assert(g_lives.size() == 2 && Find(g_lives, box.component) == g_lives.end());
        comes(long_, soldier);
        Field<float>(long_.counter, 0x10) = 0.0f;
        Wait(1.0f, false);
        assert(dead(burnt) < 0.0f && dead(long_) >= kLongDead);
        // By fire or a script, which no hook tells of; and saved.
        Field<float>(burnt.counter, 0x10) = -1.0f;
        Wait(10.0f, false);
        assert(dead(burnt) > 100.0f && dead(burnt) < 200.0f);
        Field<float>(burnt.counter, 0x10) = 50.0f;
        Wait(0.1f, false);
        assert(dead(burnt) < 0.0f);
        Field<void*>(burnt.proxy, 0x0C) = Field<void*>(long_.proxy, 0x0C) = nullptr;
        Heat::Want(false);
        assert(g_lives.size() == 1);
    }

    void Shoot() {
        alignas(4) uint8_t strategy[0x60] = {};
        Field<void*>(strategy, 0x40) = g_gunThing.component;
        Field<int32_t>(strategy, 0x54) = 1;
        reinterpret_cast<ShotFn>(g_detours.at(0x115680))(strategy, nullptr, nullptr);
    }

    void CheckScene(D3DMULTISAMPLE_TYPE samples, D3DFORMAT format, const char* file) {
        std::printf("scene: format %d, %d samples\n", format, samples);
        const View main = MakeView(kWidth, kHeight, samples, format);
        const View reflection = MakeView(512, 512, D3DMULTISAMPLE_NONE, D3DFMT_A8R8G8B8);
        const View scope = MakeView(kWidth / 2, kHeight / 2, samples, format);
        const View late = MakeView(kWidth, kHeight, samples, D3DFMT_X8R8G8B8);
        const View own = MakeView(kWidth / 2, kHeight / 2, D3DMULTISAMPLE_NONE, D3DFMT_A8R8G8B8);
        g_ownTarget = own.colour;
        g_ownDepth = own.depth;
        for (int i = 0; i < 30; i++) {
            Shoot();
        }
        Wait(0.1f, true);
        // Twice: the first frame does not know yet which view is the widest.
        Frame(main, reflection, scope, late);
        Frame(main, reflection, scope, late);
        const Picture picture = Read(file);
        if (format == D3DFMT_A16B16G16R16F) {
            // A flashlight adds light and no heat: a man and the wall, away from the sky, look alike in the dark and lit.
            g_dimmed = 0.01f;
            Frame(main, reflection, scope, late);
            const Picture dark = Read(nullptr);
            g_dimmed = 1.0f;
            float most = 0.0f;
            for (float up = 0.1f; up < 1.35f; up += 0.02f) {
                for (float x = -0.24f; x < 0.2f; x += 0.02f) {
                    most = (std::max)({most, std::abs(dark.At(Beside(g_alive, x, 0, up)) - picture.At(Beside(g_alive, x, 0, up))),
                                       std::abs(dark.At(FromEye(1.5f + 2 * x, 7.0f, up - 1.5f)) - picture.At(FromEye(1.5f + 2 * x, 7.0f, up - 1.5f)))});
                }
            }
            Expect("what a flashlight changes", most, 0.0f, 0.015f);
            Frame(main, reflection, scope, late);
        }
        Expect("sky", picture.At(FromEye(-1.0f, 10.0f, 4.0f)), 0.0f, 0.12f);
        Expect("the very corner", picture.red[0] / 255.0f, 0.0f, 0.12f);
        Expect("ground at noon", picture.At(FromEye(-1.2f, 6.0f, -1.6f)), 0.28f, 0.52f);
        Expect("a face", picture.At(Beside(g_alive, 0, 0, 1.6f)), 0.85f, 1.0f);
        Expect("a hand", picture.At(Beside(g_alive, -0.31f, 0, 0.85f)), 0.85f, 1.0f);
        Expect("clothing", picture.At(Beside(g_alive, 0, 0, 0.6f)), 0.6f, 0.82f);
        Expect("a hat", picture.At(Beside(g_alive, 0, 0, 1.77f)), 0.6f, 0.82f);
        Expect("half behind a wall: the wall", picture.At(Beside(g_hidden, 0.12f, 0, 1.0f)), 0.28f, 0.52f);
        Expect("half behind a wall: the man", picture.At(Beside(g_hidden, -0.18f, 0, 1.0f)), 0.6f, 0.82f);
        const float warm = picture.At(Beside(g_corpse, 0.85f, 0, 0.15f));
        Expect("the head of one dead 140 s", warm, 0.55f, 0.84f);
        const float trunk = picture.At(Beside(g_corpse, 0.4f, 0, 0.15f));
        Expect("his trunk", trunk, 0.55f, 0.75f);
        Expect("and by how much his feet are colder", trunk - picture.At(Beside(g_corpse, -0.6f, 0, 0.15f)), 0.06f, 0.3f);
        Expect("an animal", picture.At(Beside(g_beast, 0, 0, 1.1f)), 0.85f, 1.0f);
        Expect("a bird", picture.At(Beside(g_bird, 0, 0, 0.15f)), 0.6f, 0.82f);
        Expect("above the water", picture.At(Beside(g_wading, 0, 0, 0.8f)), 0.6f, 0.82f);
        Expect("behind half a fall", picture.At(Beside(g_wading, 0, 0, 1.1f)), 0.4f, 0.56f);
        Expect("a waterfall", picture.At(FromEye(3.0f, 12.0f, 3.7f)), 0.2f, 0.35f);
        Expect("where it is twice as thick", picture.At(FromEye(3.0f, 12.0f, 4.3f)), 0.24f, 0.35f);
        Expect("dust before the sky", picture.At(FromEye(4.6f, 12.0f, 4.0f)), 0.0f, 0.12f);
        // Its boxes have two faces, each of which lets half through.
        Expect("a box the engine draws past its queue", picture.At(FromEye(1.0f, 12.0f, 4.0f)), 0.0f, 0.12f);
        Expect("a splash that shines", picture.At(FromEye(1.6f, 12.0f, 4.0f)), 0.0f, 0.12f);
        Expect("dust of a shot before the sky", picture.At(FromEye(-2.35f, 12.0f, 4.0f)), 0.2f, 0.35f);
        Expect("a shot's splash before the river", picture.At(FromEye(-4.6f, 14.0f, -1.0f)), 0.45f, 0.62f);
        Expect("and what of it shines", picture.At(FromEye(2.1f, 12.0f, 4.0f)), 0.0f, 0.12f);
        Expect("smoke before the sky", picture.At(FromEye(-3.2f, 12.0f, 4.0f)), 0.33f, 0.45f);
        Expect("a box without colour", picture.At(FromEye(-1.8f, 12.0f, 4.0f)), 0.0f, 0.12f);
        Expect("a box not drawn as puffs are", picture.At(FromEye(-1.2f, 12.0f, 4.0f)), 0.0f, 0.12f);
        Expect("a box as far as the sky", picture.At(FromEye(0.0f, 12.0f, 4.0f)), 0.0f, 0.12f);
        Expect("a box in another picture", picture.At(FromEye(-0.6f, 12.0f, 4.0f)), 0.0f, 0.12f);
        Expect("smoke before the ground", picture.At(FromEye(2.6f, 5.0f, -1.3f)), 0.75f, 0.95f);
        Expect("a fall's spray", picture.At(FromEye(-4.05f, 12.0f, 4.0f)), 0.17f, 0.3f);
        Expect("smoke before the spray", picture.At(FromEye(-4.55f, 12.0f, 4.0f)), 0.45f, 0.62f);
        Expect("below the water", picture.At(Beside(g_wading, 0, -0.15f, 0.1f)), 0.2f, 0.35f);
        Expect("water", picture.At(FromEye(-5.0f, 18.0f, -1.2f)), 0.2f, 0.35f);
        Expect("a leaf", picture.At(FromEye(kTuft.x - 0.8f + 1.6f / 12.0f * 5, kTuft.y, kTuft.z + 1.6f / 12.0f * 7)), 0.27f, 0.38f);
        Expect("one far off, nearly the ground's", picture.At(FromEye(kFarTuft.x + kFarTall * (5.0f / 12.0f - 0.5f), kFarTuft.y, kFarTuft.z + kFarTall / 12.0f * 7)), 0.4f, 0.48f);
        Expect("an engine facing", picture.At(Beside(g_facing, 0, -1.7f, 1.0f)), 0.6f, 1.0f);
        Expect("the bonnet's corner", picture.At(Beside(g_facing, 0.8f, -1.7f, 0.5f)), 0.28f, 0.52f);
        // Nearer to where it smokes than the bonnet, and cold: the heat goes by what lies between and not by the picture.
        Expect("the cabin behind the bonnet", picture.At(Beside(g_facing, 0, -1.0f, 1.35f)), 0.28f, 0.52f);
        Expect("an engine behind its car", picture.At(Beside(g_leaving, 0, -2.0f, 0.9f)), 0.28f, 0.52f);
        Expect("its exhaust", picture.At(Beside(g_leaving, 0.6f, -2.0f, 0.4f)), 0.8f, 1.0f);
        Expect("a barrel after 30 rounds", picture.At(Beside(g_gunThing, 0, 0.5f, 0.02f)), 0.6f, 1.0f);
        Expect("the gun's receiver", picture.At(Beside(g_gunThing, 0, 0.0f, 0.02f)), 0.2f, 0.52f);
        Expect("the hand that holds it", picture.At(FromEye(0.25f, 0.4f, -0.25f)), 0.85f, 1.0f);
        for (const auto& [what, x] : {std::pair{"its watch's case", -0.008f}, {"and dial", -0.001f}, {"and strap", 0.007f}}) {
            Expect(what, picture.At(FromEye(0.21f + x, 0.355f, -0.265f)), 0.2f, 0.62f);
        }
        Expect("a syrette in the hand", picture.At(FromEye(0.212f, 0.3f, -0.222f)), 0.2f, 0.62f);
        Expect("the hand behind a pane", picture.At(FromEye(0.2f, 0.3f, -0.2f)), 0.85f, 1.0f);
        Expect("the gun's near end", picture.At(OnGun(0.0f, 0.3f)), 0.35f, 0.58f);
        Expect("a flame before it", picture.At(OnGun(-0.01f, 0.28f)), 0.9f, 1.0f);
        Expect("blood before it", picture.At(OnGun(0.01f, 0.28f)), 0.95f, 1.0f);
        Expect("blood before the ground", picture.At(Beside(g_alive, 0.42f, -0.5f, 0.95f)), 0.95f, 1.0f);
        Expect("and as warm for the outline", picture.Over(Beside(g_alive, 0.42f, -0.5f, 0.95f)), 0.5f, 0.7f);
        Expect("a syringe before a man", picture.At(Beside(g_alive, -0.1f, -0.5f, 0.95f)), 0.35f, 0.55f);
        Expect("the man behind a pane", picture.At(Beside(g_alive, 0.1f, -0.5f, 0.95f)), 0.6f, 0.82f);
        Expect("a bullet's ring in the sky, bending a face", picture.At(FromEye(1.5f, 7.0f, 1.5f)), 0.85f, 1.0f);
        Expect("and behind the wall", picture.At(FromEye(1.5f, 7.0f, 0.0f)), 0.28f, 0.52f);
        const auto beside = [&](const Vec& at) { return picture.At(at) - picture.At({at.x - 0.1f, at.y, at.z}); };
        Expect("a ring over even ground", beside(kGround), -0.03f, 0.03f);
        Expect("a ring in smoke", beside(kInSmoke), -0.03f, 0.03f);
        Expect("a ring in the sky beside the gun", picture.At(FromEye(2.2f, 7.0f, 1.5f)), 0.0f, 0.12f);
        Expect("a flame", picture.At(FromEye(kFlameX + 0.35f + 0.1f, 8.5f, -0.6f)), 0.6f, 1.0f);
        Expect("a flame behind the wall", picture.At(FromEye(kFlameX - 0.2f, 8.5f, -0.6f)), 0.28f, 0.52f);
        Expect("a heat haze", picture.At(FromEye(-2.0f, 20.0f, 3.0f)), 0.0f, 0.12f);
        Expect("what only the sun sees", picture.At(FromEye(-6.0f, 12.0f, 1.0f)), 0.0f, 0.12f);

        // An outline must not take a lit edge for a warm one.
        assert(std::all_of(&picture.green[0], &picture.green[0] + kWidth * 4, [](uint8_t over) { return over == 0; }));
        Expect("ground is no warmer than ground", picture.Over(FromEye(-1.2f, 6.0f, -1.6f)), 0.0f, 0.0f);
        Expect("a wall's edge neither", picture.Over(FromEye(0.96f, 7.0f, 0.0f)), 0.0f, 0.0f);
        Expect("nor water", picture.Over(FromEye(-5.0f, 18.0f, -1.2f)), 0.0f, 0.0f);
        Expect("but clothing is", picture.Over(Beside(g_alive, 0, 0, 0.6f)), 0.25f, 0.5f);
        Expect("and the hand on the gun", picture.Over(FromEye(0.25f, 0.4f, -0.25f)), 0.4f, 0.7f);
        Expect("smoke but a little", picture.Over(FromEye(2.6f, 5.0f, -1.3f)), 0.1f, 0.2f);
        Expect("the gun's receiver is not", picture.Over(Beside(g_gunThing, 0, 0.0f, 0.02f)), 0.0f, 0.1f);

        if (file != nullptr) {
            // All but down the sights the barrel's heat lies behind all of the gun, and must not light it.
            const Vec held = g_gunThing.place;
            g_gunThing.Move(FromEye(0.06f, 0.5f, -0.075f));
            Wait(0.1f, true);
            Frame(main, reflection, scope, late);
            const Picture aimed = Read((std::string(file) + ".aimed.png").c_str());
            Expect("the rear sight, aimed", aimed.At(Beside(g_gunThing, 0.0f, -0.1f, 0.055f)), 0.35f, 0.58f);
            Expect("the receiver's end, aimed", aimed.At(Beside(g_gunThing, 0.0f, -0.4f, 0.0f)), 0.35f, 0.58f);
            Expect("the barrel's top, aimed", aimed.At(Beside(g_gunThing, 0.0f, 0.55f, 0.02f)), 0.6f, 1.0f);
            g_gunThing.Move(held);

            Wait(600.0f, false);
            Wait(0.1f, true);
            Frame(main, reflection, scope, late);
            const Picture later = Read((std::string(file) + ".later.png").c_str());
            Expect("one dead 12 minutes: what is left in his trunk", later.Over(Beside(g_corpse, 0.4f, 0, 0.15f)), 0.04f, 0.12f);
            Expect("and in his feet", later.Over(Beside(g_corpse, -0.6f, 0, 0.15f)), 0.0f, 0.01f);
            Field<float>(g_weather, 0x260) = 3.0f * 3600.0f;
            Wait(0.1f, true);
            Frame(main, reflection, scope, late);
            const Picture night = Read((std::string(file) + ".night.png").c_str());
            Expect("ground at 3 in the morning", night.At(FromEye(-1.2f, 6.0f, -1.6f)), 0.12f, 0.32f);
            Expect("water, warmer than the ground", night.At(FromEye(-5.0f, 18.0f, -1.2f)), 0.3f, 0.4f);
            Expect("one dead half a day", night.At(Beside(g_corpse, 0.85f, 0, 0.15f)), 0.15f, 0.36f);
            Expect("a face at night", night.At(Beside(g_alive, 0, 0, 1.6f)), 0.85f, 1.0f);
            Expect("a waterfall at night", night.At(FromEye(3.0f, 12.0f, 3.7f)), 0.27f, 0.4f);

            // An engine that is off grows cold, but not one that smokes.
            alignas(4) uint8_t effects[0x120] = {};
            Field<void*>(effects, 0x04) = g_facing.component;
            const auto engine = [&](const char* what, float least, float most) {
                Field<float>(g_weather, 0x260) = 3.0f * 3600.0f; // or the ground is warm by then
                Wait(0.1f, true);
                Frame(main, reflection, scope, late);
                Expect(what, Read(nullptr).At(Beside(g_facing, 0, -1.7f, 1.0f)), least, most);
            };
            Field<uint8_t>(g_facing.component, 0x100) = 0;
            Wait(1500.0f, false);
            engine("an engine off for 25 minutes", 0.12f, 0.32f);
            assert(std::none_of(g_vehicles.begin(), g_vehicles.end(), [&](const Vehicle& one) { return one.entity.Is(g_facing.component); }));
            reinterpret_cast<SmokeFn>(g_detours.at(0x105D60))(effects, nullptr, 2);
            engine("the same once it smokes", 0.5f, 1.0f);
            Wait(1500.0f, false);
            engine("and 25 minutes on", 0.6f, 1.0f);
            Field<int32_t>(effects, 0x118) = -1;
            Wait(1500.0f, false);
            engine("and 25 after it was repaired", 0.12f, 0.32f);
            Field<uint8_t>(g_facing.component, 0x100) = 1;
            Wait(200.0f, true);
            Expect("the barrel, cold again", night.At(Beside(g_gunThing, 0, 0.5f, 0.02f)), 0.1f, 0.32f);
        }

        // As the gun comes up to the eye it is moved after the engine placed it, and it is seen where it was moved to.
        g_raised = 0.08f;
        Frame(main, reflection, scope, late);
        const Picture raised = Read(file != nullptr ? (std::string(file) + ".raised.png").c_str() : nullptr);
        const auto Up = [](Vec at) { return Vec{at.x, at.y, at.z + g_raised}; };
        const float bare = raised.At(FromEye(0.25f, 0.4f, -0.29f));
        Expect("the hand, raised", raised.At(Up(FromEye(0.25f, 0.4f, -0.25f))), 0.85f, 1.0f);
        Expect("the receiver, raised", raised.At(Up(Beside(g_gunThing, 0.0f, 0.0f, 0.02f))), 0.1f, 0.52f);
        Expect("where the hand was", bare, 0.1f, 0.52f);

        // A thermal sight sees past its own housing, whose depth is laid before the world is drawn, and its screen is where the gun was moved to.
        g_sight = Module::NatoSight;
        g_window = {};
        Frame(main, reflection, scope, late);
        const Picture past = Read(file != nullptr ? (std::string(file) + ".past.png").c_str() : nullptr, {}, false);
        Expect("a face, behind the sight", past.At(Beside(g_alive, 0, 0, 1.6f)), 0.85f, 1.0f);
        Expect("and the sky over it", past.At(Beside(g_alive, 0, 0, 1.95f)), 0.0f, 0.12f);
        // The gun has its depth back with its colour, before its own flash is drawn: one kept off it by the stencil, one by that depth.
        Expect("a flash behind the sight", past.At(Beside(g_alive, 0.27f, -0.5f, 1.75f)), 0.6f, 1.0f);
        Expect("and one by its depth alone", past.At(Beside(g_alive, -0.27f, -0.5f, 1.75f)), 0.6f, 1.0f);
        Expect("water behind the gun", past.At(Up(OverWater())) - past.At(FromEye(-7.0f, 18.0f, -1.2f)), -0.03f, 0.03f);
        const Picture before = Read(nullptr);
        Expect("the sight itself, over both", before.At(Beside(g_alive, 0, 0, 1.6f)), 0.1f, 0.6f);
        const Vec at = Up(SightPlace());
        const POINT corner = Pixel({at.x - Scope::kSightRadius, at.y - Scope::kSightNearer, at.z + Scope::kSightRadius});
        std::printf("  its screen's corner: %.1f %.1f, by the test's own reckoning %ld %ld\n", static_cast<double>(g_window.corners[0][0]),
                    static_cast<double>(g_window.corners[0][1]), corner.x, corner.y);
        assert(std::fabs(g_window.corners[0][0] - static_cast<float>(corner.x)) < 1.5f && std::fabs(g_window.corners[0][1] - static_cast<float>(corner.y)) < 1.5f);
        assert(g_window.corners[2][0] > g_window.corners[0][0] && g_window.corners[2][1] > g_window.corners[0][1]);
        // Kicked by a shot the gun pointed elsewhere a frame ago, and still nothing of it is in the sight's way.
        g_kicked = true;
        Frame(main, reflection, scope, late);
        Expect("the face, after a kick", Read(nullptr, {}, false).At(Beside(g_alive, 0, 0, 1.6f)), 0.85f, 1.0f);
        g_kicked = false;
        // A night vision one has the light there instead, the same world without the gun; and a thermal one none.
        assert(Heat::LightWithoutGun() == nullptr);
        g_sight = Module::NatoNight;
        Frame(main, reflection, scope, late);
        assert(Heat::LightWithoutGun() != nullptr);
        const Picture lit = Read(file != nullptr ? (std::string(file) + ".lit.png").c_str() : nullptr, {}, false, Heat::LightWithoutGun());
        // His skin is lighter than the sight's own black, and the flash beyond the gun is light too.
        Expect("the light of a face, behind the sight", lit.At(Beside(g_alive, 0, 0, 1.6f)), 0.35f, 1.0f);
        g_sight = Module::NatoSight;
        Frame(main, reflection, scope, late);
        assert(Heat::LightWithoutGun() == nullptr);
        // By the depth kept of the first person nothing is before its screen, its own housing neither; and then a hand is before half.
        assert(ScreenSeen(-0.5f) && ScreenSeen(0.5f));
        g_reloading = true;
        Frame(main, reflection, scope, late);
        Read(nullptr);
        assert(ScreenSeen(-0.5f) && !ScreenSeen(0.5f));
        g_reloading = false;
        std::puts("  a hand before the sight's screen: ok");
        g_sight = Module::None;

        // Through a scope the world is magnified, the gun and what is round the lens are not, and the lens shows no gun.
        g_zoom = 4.0f;
        g_lensUp = true;
        // From the second frame on: what is round the lens is drawn once a scope is known to be up.
        Frame(main, reflection, scope, late);
        Read(nullptr, kGlass);
        assert(g_around.depth == nullptr);
        Frame(main, reflection, scope, late);
        const Picture scoped = Read(file != nullptr ? (std::string(file) + ".scoped.png").c_str() : nullptr, kGlass);
        const auto In = [&](const Vec& at) {
            const POINT seen = Pixel(at, kLens * g_zoom);
            const float x = kGlass.x + static_cast<float>(seen.x) - kGlass.lookX, y = kGlass.y + static_cast<float>(seen.y) - kGlass.lookY;
            return scoped.red[static_cast<size_t>(y) * kWidth + static_cast<size_t>(x)] / 255.0f;
        };
        Expect("a face in the lens", In(Beside(g_alive, 0, 0, 1.6f)), 0.85f, 1.0f);
        Expect("the sky beside it", In(Beside(g_alive, 0.2f, 0, 1.7f)), 0.0f, 0.52f);
        Expect("the hand below it", scoped.At(Up(FromEye(0.25f, 0.4f, -0.25f))), 0.85f, 1.0f);
        Expect("the dead, past the lens", scoped.At(Beside(g_corpse, 0.0f, 0, 0.15f)), 0.2f, 0.84f);
        Expect("the car, past the lens", scoped.At(Beside(g_facing, 0, -2.0f, 0.9f)), 0.6f, 1.0f);
        Expect("the sky, past the lens", scoped.At(FromEye(-4.0f, 10.0f, 4.0f)), 0.0f, 0.12f);
        g_raised = 0.0f;
        g_zoom = 1.0f;
        g_lensUp = false;

        // Nothing is kept from one frame to the next.
        assert(g_draws.empty() && g_constants.empty());

        // Off, a draw reaches the engine and nothing else: the wrapper has no device to touch.
        Heat::Want(false);
        Field<void*>(g_wrapper, 0x38) = nullptr;
        Field<uint64_t>(g_manager, 0x30) = 53 | kSkinning;
        const int draws = g_engineDraws;
        reinterpret_cast<DrawFn>(g_detours.at(0x423A70))(g_wrapper, nullptr, 0, 0, 1);
        assert(g_engineDraws == draws + 1 && Heat::Texture(g_device, {}) == nullptr);
        Field<void*>(g_wrapper, 0x38) = g_device;
        assert(g_draws.empty());

        for (const View& view : {main, reflection, scope, late, own}) {
            view.colour->Release();
            view.depth->Release();
        }
    }
}

Module Scope::FittedNow() { return g_sight; }
bool Scope::SightDrawn(const float (&view)[4][4], const float (&model)[3][4], const float (&)[2], float width, float height) {
    assert(Scope::PlaceScreen(view, model, width, height, g_window));
    const POINT face = g_kicked ? POINT{40, 40} : Pixel(Beside(g_alive, 0, 0, 1.6f));
    g_window.aim[0] = static_cast<float>(face.x);
    g_window.aim[1] = static_cast<float>(face.y);
    return true;
}

int main(int argc, char** argv) {
    assert(argc >= 2);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    g_base = reinterpret_cast<uint8_t*>(LoadLibraryExA(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES));
    assert(g_base != nullptr);
    g_fakes = {{0x423AF0, reinterpret_cast<void*>(&FakeDrawIndexed)}, {0x423A70, reinterpret_cast<void*>(&FakeDraw)},
               {0x41B130, reinterpret_cast<void*>(&FakeParameters)},  {0x06EE10, reinterpret_cast<void*>(&FakeMove)},
               {0x115680, reinterpret_cast<void*>(&FakeShot)},        {0x69C9C0, reinterpret_cast<void*>(&FakeDamage)},
               {0x711FD0, reinterpret_cast<void*>(&FakeDamage)},      {0x105D60, reinterpret_cast<void*>(&FakeSmoke)},
               {0x711110, reinterpret_cast<void*>(&FakeActivate)}};
    FCSE_PluginAPI api = {};
    api.apiVersion = FCSE_API_VERSION;
    api.gameBuild = FCSE_GAME_BUILD_103_UPLAY;
    api.Log = &LogFn;
    api.ResolveFrom = &ResolveFrom;
    api.FindPattern = [](const char*, uint32_t*) -> uintptr_t { return 0; };
    api.Hook = &HookFn;
    assert(FCSE::Bind(&api));
    assert(Heat::Install());
    (void)*g_environment.get();
    (void)*g_resources.get();
    (void)g_loaded.get();
    for (const auto& kind : g_flesh) {
        (void)kind.get();
    }
    CheckAddresses();

    Jump(0x4DD4F0, reinterpret_cast<void*>(&FakeLock));
    Jump(0x29B7F0, reinterpret_cast<void*>(&FakeUnlist));
    Jump(0x228AD0, reinterpret_cast<void*>(&FakeFree));
    Jump(0x060BA0, reinterpret_cast<void*>(&FakeGraphic));
    Jump(0x51D2F0, reinterpret_cast<void*>(&FakeBone));
    Jump(0x298DB0, reinterpret_cast<void*>(&FakeLoaded));
    *At<void**>(0x1606294) = g_other;
    *At<void**>(0x1609834) = g_manager;
    *At<uint32_t*>(0x16080B4) = kTransform;
    *At<void**>(0xFE4174) = g_weather;
    PutSystem(g_engineSmoke, 3);
    PutSystem(g_fallSpray, 5);
    PutSystem(g_woundBlood, 6);
    PutSystem(g_roadDust, kDustNumber);
    PutSystem(g_woodFire, 7);
    PutSystem(g_shotDust, 1);
    PutSystem(g_shotSplash, 2);
    *At<const void**>(0xF974F8 + 0x0C) = &g_tableHeld;
    *At<uint32_t*>(0x1608104) = kEmitter;
    *At<uint32_t*>(0x16090EC) = kPass;
    Field<float>(g_weather, 0x260) = 13.0f * 3600.0f;

    g_alive.Put(FromEye(-0.6f, 6.0f, -1.6f));
    g_hidden.Put(FromEye(1.2f, 9.0f, -1.6f));
    g_wading.Put(FromEye(-6.0f, 14.0f, -1.6f));
    g_corpse.Put(FromEye(-2.6f, 4.2f, -1.6f));
    g_corpse.Bone(0, "Pelvis", {0.1f, -0.1f, 0.2f});
    g_corpse.Bone(1, "Neck", {0.65f, -0.1f, 0.2f});
    g_beast.Put(FromEye(-3.5f, 22.0f, -1.6f));
    g_bird.Put(FromEye(0.15f, 8.0f, -1.6f));
    g_facing.Put(FromEye(6.0f, 14.0f, -1.6f));
    g_facing.Bone(0, "Chassis", {});
    g_facing.Bone(1, "EngineSmoke", {0.0f, -1.1f, 1.2f});
    g_leaving.Put(FromEye(9.5f, 16.0f, -1.6f));
    g_leaving.Bone(0, "EngineSmoke", {0.0f, 1.1f, 1.2f});
    g_leaving.Bone(1, "Exhaust", {0.6f, -2.0f, 0.4f});
    g_gunThing.Put(FromEye(0.25f, 0.7f, -0.2f));
    g_gunThing.Bone(0, "FX_CASING", {});
    g_gunThing.Bone(1, "FX_FIRE", {0.0f, 0.6f, 0.0f});
    Field<uint8_t>(g_facing.component, 0x100) = Field<uint8_t>(g_leaving.component, 0x100) = 1;

    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    const HWND window = CreateWindowA("STATIC", "heat", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    D3DPRESENT_PARAMETERS present = {};
    present.Windowed = TRUE;
    present.SwapEffect = D3DSWAPEFFECT_DISCARD;
    present.BackBufferWidth = kWidth;
    present.BackBufferHeight = kHeight;
    present.BackBufferFormat = D3DFMT_X8R8G8B8;
    present.hDeviceWindow = window;
    assert(d3d != nullptr && SUCCEEDED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &present, &g_device)));
    Field<void*>(g_wrapper, 0x38) = g_device;
    MakeObjects();
    LoseOffsets();

    // One dies of two hits, a while before the thermal goes on.
    Heat::Want(false);
    for (int i = 0; i < 2; i++) {
        assert(g_lives.empty());
        reinterpret_cast<DamageFn>(g_detours.at(0x69C9C0))(g_corpse.component, nullptr, nullptr);
    }
    assert(g_lives.size() == 1);
    Wait(140.0f, false);
    CheckLives();
    // Set back a little, as a script may, the clock cools nobody.
    const float cooled = g_lives[0].dead;
    Field<float>(g_weather, 0x260) = 13.0f * 3600.0f;
    Heat::Want(false);
    assert(g_lives[0].dead == cooled);

    const std::string file = argc > 2 ? argv[2] : "heat.png";
    CheckScene(D3DMULTISAMPLE_NONE, D3DFMT_A8R8G8B8, nullptr);
    // Nothing of the module's outlives the device's reset, which fails if anything in video memory does.
    const auto reset = [&] {
        IDirect3DSurface9* back = nullptr;
        g_device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
        g_device->SetRenderTarget(0, back);
        back->Release();
        Heat::Reset();
        const HRESULT result = g_device->Reset(&present);
        std::printf("reset: %08lx\n", result);
        assert(SUCCEEDED(result));
    };
    reset();
    // As the game draws with its best settings.
    CheckScene(D3DMULTISAMPLE_4_SAMPLES, D3DFMT_A16B16G16R16F, file.c_str());
    reset();

    // An entity that is gone is let go of, and the last one to refer to its proxy frees it.
    Field<void*>(g_corpse.proxy, 0x0C) = nullptr;
    Field<int32_t>(g_corpse.proxy, 0x08) -= 1;
    Heat::Want(false);
    assert(g_lives.empty() && g_freed == 1);
    assert(Field<int32_t>(g_gunThing.proxy, 0x08) == 1);
    std::printf("heat: all is well\n");
    return 0;
}
