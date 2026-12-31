// The scope modules. Built for this machine it tests what needs no game; built for Windows and given the
// Steam build's Dunia.dll it also runs src/scope*.cpp on the game's real image, the engine's own functions faked.
#include "scope_rules.h"

#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

using namespace NightVision;

namespace {
    // The draw Aiming Overhaul makes for a lens `x`, `y` off the middle and `radius` across, in screen heights.
    void Glass(float width, float height, float x, float y, float radius, Scope::Corner (&quad)[4], float (&constants)[16]) {
        const float half = radius * height + 2.0f;
        const float at[2] = {0.5f * width + x * height, 0.5f * height + y * height};
        for (int i = 0; i < 4; i++) {
            const float px = at[0] + (i & 1 ? half : -half);
            const float py = at[1] + (i & 2 ? half : -half);
            quad[i] = {px - 0.5f, py - 0.5f, 0, 1, px / width, py / height};
        }
        // It looks a tenth of the width right of the middle and a twentieth of the height above.
        const float told[16] = {0.12f, 0.016f, 0.5f, 0, width / height, x, y, radius, 1, 1, 1, 0, 0.1f, -0.05f, 0, 0};
        for (int i = 0; i < 16; i++) {
            constants[i] = told[i];
        }
    }
    // And for a reticle, in pixels.
    void Reticle(float x, float y, float half, Scope::MarkCorner (&corners)[6]) {
        constexpr float kCorners[6][2] = {{-1, 1}, {1, 1}, {1, -1}, {1, -1}, {-1, -1}, {-1, 1}};
        for (int i = 0; i < 6; i++) {
            const auto& [right, up] = kCorners[i];
            corners[i] = {x + right * half - 0.5f, y - up * half - 0.5f, 0, 1, (right + 1) / 2, (1 - up) / 2, right, -up};
        }
    }

    // And for a holographic sight's dot.
    void Dot(float x, float y, float half, Scope::MarkCorner (&corners)[6]) {
        Reticle(x, y, half, corners);
        for (Scope::MarkCorner& corner : corners) {
            corner.s = corner.x + 0.5f;
            corner.t = corner.y + 0.5f;
        }
    }
    bool Near(float a, float b) { return std::fabs(a - b) < 0.1f; }

    void TestRules() {
        using enum Module;
        // Round what is owned, and a module lost shows nothing but is not in the way of the other.
        assert(Scope::Step(None, true, true) == NightVision && Scope::Step(NightVision, true, true) == Thermal);
        assert(Scope::Step(Thermal, true, true) == None);
        assert(Scope::Step(None, false, true) == Thermal && Scope::Step(Thermal, false, true) == None);
        assert(Scope::Step(None, true, false) == NightVision && Scope::Step(NightVision, true, false) == None);
        assert(Scope::Step(None, false, false) == None);
        assert(Scope::Fitted(1, true, false) == NightVision && Scope::Fitted(1, false, true) == None);
        assert(Scope::Fitted(2, true, true) == Thermal && Scope::Fitted(2, true, false) == None);
        assert(Scope::Fitted(0, true, true) == None && Scope::Fitted(7, true, true) == None && Scope::Fitted(-1, true, true) == None);

        for (const auto& [width, height] : {std::pair{1920.0f, 1080.0f}, std::pair{3840.0f, 1600.0f}}) {
            Scope::Corner quad[4];
            float constants[16];
            Scope::Circle lens;
            // At rest: 35% of the height, in the middle.
            Glass(width, height, 0, 0, 0.175f, quad, constants);
            assert(Scope::ReadLens(quad, constants, lens));
            assert(Near(lens.x, width / 2) && Near(lens.y, height / 2) && Near(lens.radius, 0.175f * height));
            assert(Near(lens.lookX, 0.6f * width) && Near(lens.lookY, 0.45f * height));
            // Trailing a turn, partly off the screen.
            Glass(width, height, -0.6f, 0.4f, 0.2f, quad, constants);
            assert(Scope::ReadLens(quad, constants, lens));
            assert(Near(lens.x, width / 2 - 0.6f * height) && Near(lens.y, 0.9f * height) && Near(lens.radius, 0.2f * height));
            // The same square under another shader's constants, and a square the constants do not say.
            constants[7] = 0.0121f;
            assert(!Scope::ReadLens(quad, constants, lens));
            Glass(width, height, 0, 0, 0.175f, quad, constants);
            constants[5] = 0.1f;
            assert(!Scope::ReadLens(quad, constants, lens));
            // The whole screen, as every other mod's pass draws it.
            const Scope::Corner whole[4] = {{-0.5f, -0.5f, 0, 1, 0, 0}, {width - 0.5f, -0.5f, 0, 1, 1, 0},
                                            {-0.5f, height - 0.5f, 0, 1, 0, 1}, {width - 0.5f, height - 0.5f, 0, 1, 1, 1}};
            const float none[16] = {};
            assert(!Scope::ReadLens(whole, none, lens));
            Scope::MarkCorner reticle[6];
            Reticle(0.5f * width + 3.3f, 0.5f * height, 0.175f * height, reticle);
            assert(Scope::IsReticle(reticle));
            // A picture over the whole screen, one laid out another way, and part of an image.
            for (Scope::MarkCorner& corner : reticle) {
                corner.x = corner.u * width;
                corner.y = corner.v * height;
            }
            assert(!Scope::IsReticle(reticle));
            Reticle(100, 100, 50, reticle);
            std::swap(reticle[0], reticle[4]);
            assert(!Scope::IsReticle(reticle));
            Reticle(100, 100, 50, reticle);
            reticle[2].v = 0.5f;
            assert(!Scope::IsReticle(reticle));
        }
        // A holographic sight's dot is no scope's reticle.
        Scope::MarkCorner dot[6];
        Reticle(960, 540, 189, dot);
        assert(!Scope::IsDot(dot));
        Dot(1000, 520, 6, dot);
        assert(Scope::IsReticle(dot) && Scope::IsDot(dot));
        // The thermal sight's screen, half a metre before the eye: the camera's right, up and ahead are x, z and y.
        const float view[4][4] = {{1, 0, 0, 0}, {0, 0, 2, 0}, {0, 1, 0, 0}, {0, 1, 0, 0}};
        float model[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0.5f + Scope::kSightNearer}, {0, 0, 1, 0.1f}};
        Scope::Window window;
        assert(Scope::PlaceScreen(view, model, 2000, 1000, window));
        const float half = 1000 * Scope::kSightRadius / 0.5f;
        for (int i = 0; i < 4; i++) {
            assert(Near(window.corners[i][0], 1000 + (i == 1 || i == 2 ? half : -half)) && Near(window.corners[i][1], 300 + (i > 1 ? half : -half)));
        }
        assert(Near(window.Size(), 2 * half));
        // Aslant it is as large, from its front or behind the eye it is not seen.
        std::swap(model[0][0], model[1][0]);
        model[0][0] = 0.6f, model[0][1] = 0.8f, model[1][0] = -0.8f, model[1][1] = 0.6f;
        assert(Scope::PlaceScreen(view, model, 2000, 1000, window) && std::fabs(window.Size() / (2 * half) - 1) < 0.15f);
        model[0][0] = -1, model[0][1] = 0, model[1][0] = 0, model[1][1] = -1;
        assert(!Scope::PlaceScreen(view, model, 2000, 1000, window));
        model[0][0] = 1, model[1][1] = 1, model[1][3] = 0;
        assert(!Scope::PlaceScreen(view, model, 2000, 1000, window));
        // A sight's draw is known by its triangles: all of its nearest level's corners are counted in the file.
        struct Made {
            Module sight;
            const char *name, *entry;
        };
        for (const auto& [sight, name, entry] : {Made{NatoSight, "sight_nato", "ThermalSightNato"}, Made{SovietSight, "sight_soviet", "ThermalSightSoviet"},
                                                 Made{NatoNight, "sight_pvs17", "NightSightNato"}, Made{SovietNight, "sight_malysh", "NightSightSoviet"},
                                                 Made{NightVision, "module_nv", "ScopeModuleNV"}, Made{Thermal, "module_thermal", "ScopeModuleThermal"}}) {
            const bool worn = IsSight(sight); // a module is ever as new
            std::ifstream file(std::string("layer/mods/graphics/objects/nightvision/") + name + "/" + name + ".xbg", std::ios::binary);
            const std::string bytes((std::istreambuf_iterator<char>(file)), {});
            const uint32_t corners = worn ? 3 * (SightOf(sight).body + SightOf(sight).glass) : 0;
            assert(!worn || bytes.find(std::string(reinterpret_cast<const char*>(&corners), 4)) != std::string::npos);
            // Every state of it is in the file by its name, and with NATO's every foot; and each has its own entry in the game's
            // library, as no part of an entry can be hidden without the rest.
            for (const std::string& state : worn ? std::vector<std::string>{"", "1", "2", "3"} : std::vector<std::string>{""}) {
                assert(bytes.find("BODY" + state + "_LOD0") != std::string::npos);
                // A module has two more, for the guns without a rail.
                const auto fits = [&](const std::string& foot) { return worn ? !IsSoviet(sight) && foot != "WOOD" && foot != "TUBE" : true; };
                for (const std::string foot : {"RAIL", "LOW", "HIGH", "WOOD", "TUBE"}) {
                    assert((bytes.find(foot + state + "_LOD0") != std::string::npos) == fits(foot));
                }
                for (const std::string world : {"world1", "world2"}) {
                    std::ifstream library("layer-modules/mods/worlds/" + world + "/generated/entitylibrary.fcb/NightVision/" +
                                          entry + ".xml");
                    const std::string entries((std::istreambuf_iterator<char>(library)), {});
                    const auto listed = [&](const std::string& part) {
                        return entries.find("\"hidMeshName\" type=\"String\">" + part + "<") != std::string::npos &&
                               entries.find("\"text_hidNodeNameLOD0\" type=\"String\">" + part + "_LOD0<") != std::string::npos;
                    };
                    assert(listed("BODY" + state));
                    for (const std::string foot : {"RAIL", "LOW", "HIGH", "WOOD", "TUBE"}) {
                        assert(listed(foot + state) == fits(foot));
                    }
                    assert(entries.find("\"hidMeshName\" type=\"String\"><") == std::string::npos);
                }
            }
        }
        assert(Scope::SightFor("aiming-overhaul\\reticles\\red-dot.png") == NatoSight &&
               Scope::SightFor("weapon-customization\\reticles\\green-dot.png") == SovietSight && Scope::SightFor("mil-dot.png") == None);

        assert(Scope::WearOf(1.0f) == 0 && Scope::WearOf(0.6f) == 1 && Scope::WearOf(0.3f) == 2 && Scope::WearOf(0.0f) == 3);
        // Onto the gun's own rail where it has one: the M16's lies lower and it goes farther on, and the M249's is on its cover.
        const Scope::Foot rifle = Scope::FootOn("weapons.Primary.M16"), saw = Scope::FootOn("weapons.Special.M249_Saw");
        assert(rifle.kind == 1 && rifle.on > 0 && !rifle.cover && saw.kind == 2 && saw.cover && Scope::FootOn("weapons.Primary.MP5_SD3").kind == 0);
        // Round the wood and the gas tube where there is none, and only the M249's scope has to make room.
        assert(rifle.back == 0 && saw.back > 0 && Scope::FootOn("weapons.Special.M1903_Merc").kind == 3 && Scope::FootOn("weapons.Primary.Dragunov.AI").kind == 4 &&
               Scope::FootOn("weapons.Primary.FNFAL").kind == 0 && Scope::FootOn({}).kind == 0);
        // Raised, or at the hip a degree off, a sight looks where the shots go; held low, along the gun, by the world's own scale; and
        // held aside no farther than where all that it shows is still in the picture.
        const auto points = [&](float right, float up) {
            const float held[3][4] = {{1, std::sin(right) * std::cos(up), 0, 0}, {0, std::cos(right) * std::cos(up), 0, 0.5f}, {0, std::sin(up), 1, 0}};
            Scope::PointWithGun(view, held, {1.0f, 2.0f}, 2000, 1000, window);
        };
        points(0.02f, -0.02f);
        assert(window.astray == 0);
        points(0.0f, -0.2f);
        assert(window.astray == 1 && Near(window.gun[0], 1000) && Near(window.gun[1], 500 + 1000 * std::tan(0.2f)));
        points(0.1f, 0.0f);
        assert(window.astray > 0.5f && window.astray < 1 && Near(window.gun[0], 1000 + 1000 * std::tan(0.1f)));
        for (const float aside : {0.9f, 2.5f}) {
            points(aside, 0.0f);
            assert(window.astray == 1 && Near(window.gun[0], 2000 - window.Size() * 2 / 3));
        }
        // Round what is owned of a side's two sights and the red dot.
        assert(Scope::SightOn(NatoSight, 0) == None && Scope::SightOn(NatoSight, 1) == NatoSight && Scope::SightOn(NatoSight, 2) == NatoNight &&
               Scope::SightOn(SovietSight, 1) == SovietSight && Scope::SightOn(SovietSight, 2) == SovietNight);
        assert(Scope::StepSight(0, true, true) == 1 && Scope::StepSight(1, true, true) == 2 && Scope::StepSight(2, true, true) == 0);
        assert(Scope::StepSight(1, true, false) == 0 && Scope::StepSight(0, false, true) == 2 && Scope::StepSight(2, false, true) == 0);
        assert(Scope::Length(0.0121f) > 0 && Scope::Length(0.0184f) > Scope::Length(0.0156f) && Scope::Length(0.03f) == 0);
        std::puts("scope rules: ok");
    }
}

#ifndef _WIN32
int main() { TestRules(); }
#else
#include "arm_pose.h"
#include "attachment.h"
#include "engine.h"
#include "gear.h"
#include "heat.h"
#include "scope.h"
#include "scope_frame.h"
#include "scope_model.h"
#include "sound.h"

#include <d3d9.h>
#include <windows.h>

#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {
    uint8_t* g_base = nullptr;
    constexpr size_t kCode = 0xDFF000;
    std::map<uintptr_t, void*> g_originals;
    FCSE_MessageFn g_inspect = nullptr;
    int g_owned = 0, g_fits = 0;
    bool g_key = false;

    void Jump(void* at, void* to) {
        auto* from = static_cast<uint8_t*>(at);
        DWORD was;
        VirtualProtect(from, 5, PAGE_EXECUTE_READWRITE, &was);
        from[0] = 0xE9;
        const int32_t offset = static_cast<int32_t>(static_cast<uint8_t*>(to) - from - 5);
        std::memcpy(from + 1, &offset, 4);
    }
    template <class Fn>
    void Fake(uint32_t rva, Fn* fn) { Jump(g_base + rva, reinterpret_cast<void*>(fn)); }

    uintptr_t ResolveFrom(FCSE_GameBuild, uint32_t rva) { return reinterpret_cast<uintptr_t>(g_base + rva); }
    uintptr_t FindPattern(const char* pattern, uint32_t*) {
        std::vector<int> bytes;
        for (const char* p = pattern; *p != '\0'; p += p[2] == ' ' ? 3 : 2) {
            bytes.push_back(p[0] == '?' ? -1 : std::stoi(std::string(p, 2), nullptr, 16));
        }
        uintptr_t found = 0;
        for (size_t at = 0x1000; at + bytes.size() < kCode; at++) {
            size_t i = 0;
            while (i < bytes.size() && (bytes[i] < 0 || g_base[at + i] == bytes[i])) {
                i++;
            }
            if (i == bytes.size()) {
                assert(found == 0);
                found = reinterpret_cast<uintptr_t>(g_base + at);
            }
        }
        return found;
    }
    bool HookFn(void* target, void* detour, void** original) {
        const auto fake = g_originals.find(reinterpret_cast<uintptr_t>(target));
        assert(fake != g_originals.end());
        *original = fake->second;
        Jump(target, detour);
        return true;
    }
    void LogFn(const char* line) { std::printf("  log: %s\n", line); }
    bool ListenFn(const char* channel, FCSE_MessageFn fn, void*) {
        assert(std::strcmp(channel, "AimingOverhaul.Inspect") == 0);
        g_inspect = fn;
        return true;
    }

    // Entities, each with its values, its flags, what it is bound to and what is bound to it.
    struct Thing {
        alignas(16) uint8_t entity[0x100] = {};
        uint8_t proxy[0x10] = {};
        alignas(16) uint8_t binding[0xE0] = {};
        uint8_t* children[4] = {};
        alignas(4) uint8_t graphic[0x1C0] = {};
        uint8_t component[0x100] = {}; // a CWeapon or a CPickupWeapon
        uint8_t* item[2] = {};
        std::map<std::string, float> values;
        uint32_t bone = 0;
        float matrix[16] = {}; // on that
        Thing() {
            Field<void*>(proxy, 0xC) = entity;
            Field<int32_t>(proxy, 8) = 1;
            Field<void*>(entity, 0x78) = binding;
            Field<void*>(entity, 0x2C) = proxy;
            Field<void*>(binding, 0x2C) = children;
            Field<void*>(binding, 8) = proxy;
            Field<void*>(component, 8) = proxy;
            Field<uint32_t>(entity, 0x70) = 0x100;
        }
        uint32_t& Count() { return Field<uint32_t>(binding, 0x30); }
    };
    // What is spawned: a brightness key beside the rest has its own.
    Thing g_player, g_rifle, g_other, g_pickup, g_model, g_up, g_down, g_theirs, g_fast;
    std::vector<Thing*> g_all = {&g_player, &g_rifle, &g_other, &g_pickup, &g_model, &g_up, &g_down, &g_theirs, &g_fast};
    Thing& Of(const void* entity) {
        for (Thing* thing : g_all) {
            if (thing->entity == entity) {
                return *thing;
            }
        }
        assert(false);
        return g_player;
    }

    void* EntityOf(void* component) { return Field<void*>(Field<void*>(component, 8), 0xC); }
    template <class T>
    bool Get(void* entity, const char* key, T* value) {
        const auto& values = Of(entity).values;
        const auto found = values.find(key);
        if (found != values.end()) {
            *value = static_cast<T>(found->second);
        }
        return found != values.end();
    }
    bool SetIntFn(void* entity, const char* key, int32_t value) {
        Of(entity).values[key] = static_cast<float>(value);
        return true;
    }

    bool SetFloatFn(void* entity, const char* key, float value) {
        Of(entity).values[key] = value;
        return true;
    }
    // Aiming Overhaul, told that the gun's data is another.
    int g_changed = 0;
    uint32_t SendFn(const char* channel, const void*, size_t) {
        assert(std::strcmp(channel, "AimingOverhaul.GunChanged") == 0);
        g_changed++;
        return 1;
    }
    const char* g_dot = "";
    bool GetStringFn(void*, const char* key, char* buffer, size_t capacity) {
        assert(std::strcmp(key, "AimingOverhaul.ScopeReticle") == 0);
        std::snprintf(buffer, capacity, "%s", g_dot);
        return true;
    }
    // The rifle's parts, a scope and its holographic sight, and whether each is drawn; and the same two as an M249's cover carries them.
    uint8_t g_parts[2][0x34];
    uint8_t* g_partList[2] = {g_parts[0], g_parts[1]};
    bool g_shown[2] = {true, true}, g_carried[2] = {}, g_carriedFast[2] = {};
    // And a sight's: itself and its three feet in each of its states.
    uint8_t g_sightParts[16][0x34];
    uint8_t* g_sightPartList[16];
    bool g_sightShown[16];
    bool __fastcall FakeShowPart(uint8_t* graphic, void*, uint32_t index, bool visible) {
        assert(index < (graphic == g_model.graphic ? 16u : 2u) && (graphic == g_rifle.graphic || graphic == g_model.graphic || graphic == g_theirs.graphic || graphic == g_fast.graphic));
        // Weapon Customization has this call, and draws its parts on nothing but the player's own gun, whoever asks.
        const uint32_t name = Field<uint32_t>(Field<uint8_t**>(graphic, 0x30)[index], 0x04);
        const bool theirs = name == FCSE::Crc32("HOLO_LOD0") || name == FCSE::Crc32("SCOPE_AR16_LOD0");
        (graphic == g_rifle.graphic ? g_shown : graphic == g_theirs.graphic ? g_carried : graphic == g_fast.graphic ? g_carriedFast : g_sightShown)[index] = visible && (graphic == g_rifle.graphic || !theirs);
        return true;
    }
    float g_left = 1000.0f;
    uint8_t g_state[0x14];
    float __fastcall FakeReliability(uint8_t* weapon, void*) {
        assert(weapon == g_rifle.component);
        return g_left;
    }
    // Which one of the states is shown, and on which foot.
    int Shown(int& foot) {
        int state = -1;
        for (int i = 0; i < 4; i++) {
            assert(!g_sightShown[i] || state < 0);
            state = g_sightShown[i] ? i : state;
        }
        assert(state >= 0 && std::count(g_sightShown + 4, g_sightShown + 16, true) == 1);
        foot = static_cast<int>(std::find(g_sightShown + 4, g_sightShown + 16, true) - g_sightShown) / 4 - 1;
        assert(g_sightShown[4 + 4 * foot + state]);
        return state;
    }

    // The player: a terminal, the pawn found by its class, its inventory and the gun in hand.
    uint8_t g_terminal[0x10], g_implementation[0x10], g_pawn[0x20], g_data[0x600], g_inventory[0x10], g_items[0x10], g_classes[0x20];
    uint8_t g_entitySystem[0x10];
    std::vector<uint8_t*> g_itemList;
    uint8_t* g_inHand = nullptr;
    uint8_t* __cdecl FakeTerminal() { return g_terminal; }
    const uint8_t* __cdecl FakeClasses() { return g_classes; }
    void __fastcall FakeWait(uint8_t* entity) { Of(entity); }
    // The materials of what the M249's cover carries, and of the same fast to the gun, made when asked for, and what rust they were last given and how often.
    uint8_t g_materials[0x2C];
    bool g_made[2] = {};
    float g_rust = -1.0f;
    int g_rusted = 0;
    uint8_t* __fastcall FakeMakeMaterials(uint8_t* entity) {
        assert((entity == g_theirs.entity || entity == g_fast.entity) && !std::exchange(g_made[entity == g_fast.entity], true));
        return g_materials;
    }
    void __fastcall FakeSetRust(const void* pickup, void*, float left) {
        const bool fast = Field<const void*>(pickup, 8) == g_fast.proxy;
        assert((fast || Field<const void*>(pickup, 8) == g_theirs.proxy) && g_made[fast]);
        g_rust = Field<uint32_t>(g_materials, 0x24) != 0 ? left : g_rust;
        g_rusted++;
    }
    uint8_t* __fastcall FakeComponent(uint8_t* entity, void*, const uint32_t* type) {
        if (*type == FCSE::Crc32("CCustomMaterialComponent")) {
            return (entity == g_theirs.entity && g_made[0]) || (entity == g_fast.entity && g_made[1]) ? g_materials : nullptr;
        }
        if (*type == 0xCAFE) {
            return entity == g_player.entity ? g_pawn : nullptr;
        }
        assert(*type == FCSE::Crc32("CGraphicComponent"));
        return Of(entity).graphic;
    }
    uint8_t* __fastcall FakeInHand(uint8_t* view, void*) {
        assert(view == g_data + 0x4F0);
        return g_inHand;
    }
    uint8_t* __fastcall ItemWeapon(uint8_t* item) { return Field<uint8_t*>(item, 4); }
    // An item tells its classes. Ammunition's has no more to its table than five, and what comes after them is anything.
    constexpr uint32_t kWeaponItem = 0xBEEF;
    uint32_t g_weaponClasses[] = {0, 2, 1, kWeaponItem}, g_ammoClasses[] = {0, 2, 1, 2};
    uint8_t* __fastcall WeaponClasses(uint8_t*) { return reinterpret_cast<uint8_t*>(g_weaponClasses); }
    uint8_t* __fastcall AmmoClasses(uint8_t*) { return reinterpret_cast<uint8_t*>(g_ammoClasses); }
    uint8_t* __fastcall NotAFunction(uint8_t*) { assert(!"ammunition was asked for its weapon"); return nullptr; }
    void __cdecl FakeWeaponItem() { Field<uint32_t>(g_base, 0xFE46EC) = kWeaponItem; }
    void* g_itemTable[6] = {nullptr, reinterpret_cast<void*>(&WeaponClasses), nullptr, nullptr, nullptr, reinterpret_cast<void*>(&ItemWeapon)};
    void* g_ammoTable[6] = {nullptr, reinterpret_cast<void*>(&AmmoClasses), nullptr, nullptr, nullptr, reinterpret_cast<void*>(&NotAFunction)};
    void* g_ammo[] = {g_ammoTable};
    void Give(Thing& gun) {
        gun.item[0] = reinterpret_cast<uint8_t*>(g_itemTable);
        gun.item[1] = gun.component;
        g_itemList.push_back(reinterpret_cast<uint8_t*>(gun.item));
        Field<void*>(g_items, 0) = g_itemList.data();
        Field<uint32_t>(g_items, 4) = static_cast<uint32_t>(g_itemList.size());
    }
    bool __fastcall FakePick(uint8_t*, void*, uint8_t*, uint32_t) {
        Give(g_other);
        return true;
    }
    uint8_t* __fastcall FakeDrop(uint8_t*, void*, uint8_t*, int32_t) {
        assert(g_rifle.Count() == 0); // the module is off before its gun goes
        return g_pickup.component;
    }

    // The module's entity.
    std::string g_spawned;
    int g_removed = 0;
    bool g_loaded = true;
    void __fastcall FakeSpawn(void* system, void*, uint8_t** proxy, const uint8_t* name, const uint32_t* layer) {
        assert(system == g_entitySystem && *layer == 9 && Field<uint32_t>(name, 0x18) >= 16);
        g_spawned.assign(Field<const char*>(name, 4), Field<uint32_t>(name, 0x14));
        Thing& made = g_spawned.ends_with("_up") ? g_up : g_spawned.ends_with("_down") ? g_down : g_spawned.ends_with("Optics") ? (Field<void*>(g_theirs.proxy, 0xC) != nullptr && (Field<uint32_t>(g_theirs.entity, 0x70) & 0x400) != 0 ? g_fast : g_theirs) : g_model;
        made.Count() = 0;
        Field<uint32_t>(made.entity, 0x70) = 0x100;
        Field<int32_t>(made.proxy, 8) = 2; // the engine's own and ours
        Field<void*>(made.proxy, 0xC) = g_loaded ? made.entity : nullptr;
        *proxy = made.proxy;
    }
    Thing& Made(uint32_t low) {
        assert(low >= 77 && low < 82);
        return low == 77 ? g_model : low == 78 ? g_up : low == 79 ? g_down : low == 80 ? g_theirs : g_fast;
    }
    void __cdecl FakeLayer(uint32_t* layer) { *layer = 9; }
    void __fastcall FakeRemove(void* system, void*, uint32_t low, uint32_t) {
        assert(system == g_entitySystem && (Field<uint32_t>(Made(low).entity, 0x70) & 0x400) == 0);
        ++g_removed;
    }
    void __fastcall FakeBind(uint8_t* gun, void*, uint8_t* proxy, const uint32_t* bone, uint32_t, uint32_t) {
        Thing& made = Of(Field<void*>(proxy, 0xC));
        assert(proxy == made.proxy);
        made.bone = *bone;
        Thing& parent = Of(gun);
        assert(parent.Count() < 3);
        std::copy_backward(parent.children, parent.children + 3, parent.children + 4);
        parent.children[0] = proxy;
        ++parent.Count();
        Field<void*>(made.binding, 0x18) = parent.proxy;
        Field<uint32_t>(made.entity, 0x70) |= 0x400;
        --Field<int32_t>(proxy, 8);
    }
    void __fastcall FakeUnbind(uint8_t* gun, void*, uint32_t low, uint32_t) {
        Thing& parent = Of(gun);
        uint8_t** const end = parent.children + parent.Count();
        parent.Count() = static_cast<uint32_t>(std::remove(parent.children, end, Made(low).proxy) - parent.children);
        Field<uint32_t>(Made(low).entity, 0x70) &= ~0x400u;
    }
    float g_matrix[16];
    void __fastcall FakeSetMatrix(uint8_t* entity, void*, const float* matrix, void*) {
        assert(Of(entity).entity == entity && reinterpret_cast<uintptr_t>(matrix) % 16 == 0);
        std::memcpy(g_matrix, matrix, sizeof(g_matrix));
        std::memcpy(Of(entity).matrix, matrix, sizeof(g_matrix));
    }
    void __fastcall FakeSetVisible(uint8_t* entity, void*, uint32_t visible) {
        Field<uint32_t>(entity, 0x70) = (Field<uint32_t>(entity, 0x70) & ~0x100u) | (visible != 0 ? 0x100 : 0);
    }
    void __fastcall FakeDestroy(uint8_t*) { assert(false); }
    void __cdecl FakeFree(void*) { assert(false); }
    // Its root, and an M249's cover.
    alignas(16) uint32_t g_bones[2][0x28] = {{0xB0B0}, {FCSE::Crc32("CASING")}};
    alignas(4) uint8_t g_skeleton[0x40];
    uint8_t* __fastcall FakeSkeleton(uint8_t*) { return g_skeleton; }
    void __fastcall FakeSetNear(uint8_t* graphic, void*, uint32_t mask, uint32_t on) { Field<uint32_t>(graphic, 0x12C) = on ? mask : 0; }
    void* g_graphicTable[0xA0 / 4];
    // The engine's own, which gives an entity its place and then what hangs from it theirs, by its real arithmetic.
    void __fastcall FakePlace(uint8_t* entity, void*, const float* matrix, void*) {
        std::memcpy(entity + 0x30, matrix, 64);
        using PlaceAllFn = void(__fastcall*)(uint8_t* binding, void*, uint32_t all);
        reinterpret_cast<PlaceAllFn>(g_base + 0x553500)(Of(entity).binding, nullptr, 1);
    }
    void __fastcall FakeSetRest(uint8_t* graphic, void*, const float* rest) { std::memcpy(graphic + 0x1B0, rest, 12); }
    std::vector<uint8_t*> g_noted;
    void __fastcall FakeBuildFrom(void*, void*, uint8_t* proxy, int, const void*, uint32_t) {
        Thing& thing = Of(Field<void*>(proxy, 0xC));
        g_noted.assign(thing.children, thing.children + thing.Count());
    }

    // The device: the constants bound, and its draw, the slot of which the plugin hooks.
    float g_constants[16];
    HRESULT STDMETHODCALLTYPE FakeGetConstants(IDirect3DDevice9*, UINT from, float* to, UINT count) {
        assert(from == 0 && count == 4);
        std::memcpy(to, g_constants, sizeof(g_constants));
        return D3D_OK;
    }
    // The target the device has now, and where the last draw went.
    IUnknown *g_target = nullptr, *g_drawnTo = nullptr;
    DWORD g_writes = 7;
    ULONG STDMETHODCALLTYPE FakeRelease(IUnknown*) { return 1; }
    void* g_surfaceTable[3] = {nullptr, nullptr, reinterpret_cast<void*>(&FakeRelease)};
    void** g_frame = g_surfaceTable;
    void** g_apart = g_surfaceTable;
    HRESULT STDMETHODCALLTYPE FakeSetTarget(IDirect3DDevice9*, DWORD, IUnknown* target) { g_target = target; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE FakeGetTarget(IDirect3DDevice9*, DWORD, IUnknown** target) { *target = g_target; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE FakeViewport(IDirect3DDevice9*, void*) { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE FakeSetState(IDirect3DDevice9*, D3DRENDERSTATETYPE, DWORD value) { g_writes = value; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE FakeGetState(IDirect3DDevice9*, D3DRENDERSTATETYPE, DWORD* value) { *value = g_writes; return D3D_OK; }
    int g_draws = 0;
    HRESULT STDMETHODCALLTYPE FakeDraw(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, const void*, UINT) {
        ++g_draws;
        g_drawnTo = g_target;
        assert(g_target != reinterpret_cast<IUnknown*>(&g_apart) || g_writes == 0xF);
        return D3D_OK;
    }
    __attribute__((noinline)) HRESULT STDMETHODCALLTYPE DrawEntry(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, const void*, UINT) {
        __asm__ volatile("nop; nop; nop; nop; nop; nop; nop; nop");
        return E_FAIL;
    }
    int g_presented = 0;
    void __fastcall FakePresent(void*, void*, void*) { ++g_presented; }

    SHORT WINAPI FakeKey(int key) { return key == '4' && g_key ? static_cast<SHORT>(0x8000) : 0; }
    DWORD WINAPI FakeProcess(HWND, DWORD* process) {
        *process = GetCurrentProcessId();
        return 1;
    }

    void Inspect(bool open) {
        const uint8_t state = open;
        g_inspect("WeaponCustomization", &state, 1, nullptr);
        Scope::Tick();
    }
    void Press() {
        g_key = true;
        Scope::Tick();
        Scope::Tick(); // held: once
        g_key = false;
        Scope::Tick();
    }
    int SavedOn(Thing& thing) {
        const auto found = thing.values.find("NightVision.ScopeModule");
        return found != thing.values.end() ? static_cast<int>(found->second) : -1;
    }
    void MakeScoped(Thing& gun) {
        gun.component[0x85] = 1;
        gun.values = {{"AimingOverhaul.ScopeOcularX", 0.01f}, {"AimingOverhaul.ScopeOcularY", -0.05f},
                      {"AimingOverhaul.ScopeOcularZ", 0.13f}, {"AimingOverhaul.ScopeOcularRadius", 0.0184f}};
    }
    // Stands in for a mod: any library under its file's name, in another case.
    void LoadAs(const char* library, const char* name) {
        char system[MAX_PATH], folder[MAX_PATH];
        GetSystemDirectoryA(system, MAX_PATH);
        GetTempPathA(MAX_PATH, folder);
        const std::string copy = std::string(folder) + name;
        CopyFileA((std::string(system) + library).c_str(), copy.c_str(), FALSE);
        assert(LoadLibraryExA(copy.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES) != nullptr && GetModuleHandleA(name) != nullptr);
    }
}

// What Bullet Time draws.
static bool g_keeps = false;
static int g_asked = 0, g_rings = 0;
bool Screen::KeepSlowMotion(IDirect3DDevice9*, const float (&)[4][6]) {
    ++g_asked;
    return g_keeps;
}
void Heat::Ripple(IDirect3DDevice9*, const void*, unsigned triangles, unsigned stride) {
    assert(triangles == 4 && stride == 52);
    ++g_rings;
}

bool Gear::Owns(Module module) { return (g_owned >> static_cast<int>(module) & 1) != 0; }
void Sound::Play(Cue cue, Device device) {
    assert(cue == Cue::Fit && device < kNone);
    ++g_fits;
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    TestRules();
    assert(argc == 2);
    g_base = reinterpret_cast<uint8_t*>(LoadLibraryExA(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES));
    assert(g_base != nullptr);

    // Each function called or hooked starts where a function does: after padding, a return or a tail jump.
    for (const uint32_t rva : {0x831870, 0x4DD4F0, 0x4E2CC0, 0x40A80, 0x127DA0, 0x99E90, 0x12DB20, 0x4EAA80, 0x4EA390,
                               0x580A60, 0x51A440, 0x4E11B0, 0x4E01D0, 0x4DF440, 0x4DDB20, 0x29B7F0, 0x228AD0, 0x598C30, 0x519110, 0x552BB0, 0x553500}) {
        const uint8_t before = g_base[rva - 1];
        assert(before == 0xCC || before == 0xC3 || before == 0xE0);
    }
    // How many bytes each takes off the stack: the calls and detours have to agree.
    const auto returns = [](uint32_t rva, uint8_t bytes) {
        for (uint32_t at = rva; at < rva + 0x800; at++) {
            if (g_base[at] == 0xC2 && g_base[at + 2] == 0 && (g_base[at + 3] == 0xCC || g_base[at + 3] == 0x8B)) {
                return g_base[at + 1] == bytes;
            }
        }
        return false;
    };
    assert(returns(0x4EAA80, 0xC) && returns(0x51A440, 8) && returns(0x4EA390, 8) && returns(0x4E01D0, 8) && returns(0x519110, 4) &&
           returns(0x552BB0, 4));

    const uintptr_t present = FindPattern(
        "?? ?? ?? ?? ?? ?? 53 55 56 8B F1 8B 46 78 8B 48 14 8B 41 1C 8B 10 57 50 8B 42 08 FF D0", nullptr);
    assert(present == reinterpret_cast<uintptr_t>(g_base + 0x424150));
    g_originals = {{present, reinterpret_cast<void*>(&FakePresent)},
                   {reinterpret_cast<uintptr_t>(g_base + 0x99E90), reinterpret_cast<void*>(&FakePick)},
                   {reinterpret_cast<uintptr_t>(g_base + 0x12DB20), reinterpret_cast<void*>(&FakeDrop)},
                   {reinterpret_cast<uintptr_t>(g_base + 0x598C30), reinterpret_cast<void*>(&FakeBuildFrom)},
                   {reinterpret_cast<uintptr_t>(g_base + 0x519110), reinterpret_cast<void*>(&FakeSetRest)},
                   {reinterpret_cast<uintptr_t>(&DrawEntry), reinterpret_cast<void*>(&FakeDraw)}};
    Fake(0x831870, &FakeTerminal);
    Fake(0x4DD4F0, &FakeWait);
    Fake(0x4E2CC0, &FakeComponent);
    Fake(0x40A80, &FakeClasses);
    Fake(0x127DA0, &FakeInHand);
    Fake(0x126210, &FakeWeaponItem);
    g_itemList.push_back(reinterpret_cast<uint8_t*>(g_ammo));
    Fake(0x4EAA80, &FakeSpawn);
    Fake(0x4EA390, &FakeRemove);
    Fake(0x51A440, &FakeShowPart);
    Fake(0x12E9F0, &FakeReliability);
    Fake(0x98710, &FakeMakeMaterials);
    Fake(0x98CD0, &FakeSetRust);
    Fake(0x580A60, &FakeLayer);
    Fake(0x4E11B0, &FakeBind);
    Fake(0x4E01D0, &FakeUnbind);
    Fake(0x4DF440, &FakeSetMatrix);
    Fake(0x4DDB20, &FakeSetVisible);
    Fake(0x4DF850, &FakePlace);
    Fake(0x29B7F0, &FakeDestroy);
    Fake(0x228AD0, &FakeFree);
    const HMODULE user = GetModuleHandleA("user32.dll");
    Jump(reinterpret_cast<void*>(GetProcAddress(user, "GetAsyncKeyState")), reinterpret_cast<void*>(&FakeKey));
    Jump(reinterpret_cast<void*>(GetProcAddress(user, "GetWindowThreadProcessId")), reinterpret_cast<void*>(&FakeProcess));
    DWORD was;
    VirtualProtect(g_base + 0x1644E80, 4, PAGE_READWRITE, &was);
    Field<void*>(g_base, 0x1644E80) = g_entitySystem;
    VirtualProtect(g_base + 0xFE46EC, 4, PAGE_READWRITE, &was);
    Field<void*>(g_terminal, 4) = g_implementation;
    Field<void*>(g_implementation, 8) = g_player.proxy;
    Field<uint32_t>(g_classes, 0x14) = 0xCAFE;
    Field<void*>(g_pawn, 0x10) = g_data;
    Field<void*>(g_data, 0x4F4) = g_inventory;
    Field<void*>(g_inventory, 4) = g_items;
    Field<void*>(g_skeleton, 0x20) = g_bones;
    Field<int32_t>(g_skeleton, 0x2C) = 2;
    g_graphicTable[0x78 / 4] = reinterpret_cast<void*>(&FakeSkeleton);
    g_graphicTable[0x98 / 4] = reinterpret_cast<void*>(&FakeSetNear);
    for (Thing* thing : g_all) {
        Field<void*>(thing->graphic, 0) = g_graphicTable;
    }
    Field<uint32_t>(g_model.entity, 8) = 77;
    Field<uint32_t>(g_up.entity, 8) = 78;
    Field<uint32_t>(g_down.entity, 8) = 79;
    Field<uint32_t>(g_theirs.entity, 8) = 80;
    Field<uint32_t>(g_fast.entity, 8) = 81;
    Field<uint32_t>(g_rifle.graphic, 0x12C) = 1;

    static const FCSE_EntityDataAPI data = {&EntityOf, &Get<int32_t>, &Get<float>, &GetStringFn, &SetIntFn, &SetFloatFn, nullptr, nullptr, nullptr};
    FCSE_PluginAPI api = {};
    api.apiVersion = FCSE_API_VERSION;
    api.Log = &LogFn;
    api.ResolveFrom = &ResolveFrom;
    api.FindPattern = &FindPattern;
    api.gameBuild = FCSE_GAME_BUILD_103_UPLAY;
    api.Hook = &HookFn;
    api.EntityData = &data;
    api.Listen = &ListenFn;
    api.Send = &SendFn;
    assert(FCSE::Bind(&api) && Scope::Install());
    std::puts("scope install: ok");

    LoadAs("\\version.dll", "aimingoverhaul.DLL");
    LoadAs("\\msimg32.dll", "WEAPONCUSTOMIZATION.dll");
    LoadAs("\\hid.dll", "bulletTime.dll");
    MakeScoped(g_rifle);
    Give(g_rifle);
    g_inHand = g_rifle.component;

    // Nothing bought: no prompt, and the key does nothing.
    Inspect(true);
    Press();
    assert(Scope::Prompt() == nullptr && SavedOn(g_rifle) == -1 && g_fits == 0);

    // Both bought. The key only counts in the selector, and steps round.
    g_owned = 0b110;
    Inspect(false);
    Press();
    assert(SavedOn(g_rifle) == -1 && Scope::Prompt() == nullptr);
    g_key = true; // held as it opens
    Inspect(true);
    Scope::Tick();
    assert(SavedOn(g_rifle) == -1 && std::strstr(Scope::Prompt(), "none") != nullptr);
    g_key = false;
    Scope::Tick();
    Press();
    assert(SavedOn(g_rifle) == 1 && std::strstr(Scope::Prompt(), "night vision") != nullptr);
    assert(g_spawned == "NightVision.ScopeModuleNV" && g_rifle.Count() == 1);
    assert(std::fabs(g_matrix[12] - 0.01f) < 1e-6f && std::fabs(g_matrix[13] - 0.2772f) < 1e-4f && std::fabs(g_matrix[14] - 0.13f) < 0.1f);
    assert(Field<uint32_t>(g_model.graphic, 0x12C) == 1);
    Press();
    assert(SavedOn(g_rifle) == 2 && g_spawned == "NightVision.ScopeModuleThermal" && g_removed == 1 && g_fits == 2);
    assert(Field<int32_t>(g_model.proxy, 8) == 2 && g_rifle.Count() == 1);
    std::puts("scope fitting: ok");

    // Hidden with the gun, and left out of a save, whose other children keep their order.
    Field<uint32_t>(g_rifle.entity, 0x70) &= ~0x100u;
    Scope::Tick();
    assert((Field<uint32_t>(g_model.entity, 0x70) & 0x100) == 0);
    Field<uint32_t>(g_rifle.entity, 0x70) |= 0x100;
    g_rifle.children[1] = g_other.proxy;
    g_rifle.Count() = 2;
    using BuildFn = void(__fastcall*)(void*, void*, uint8_t*, int, const void*, uint32_t);
    reinterpret_cast<BuildFn>(g_base + 0x598C30)(nullptr, nullptr, g_rifle.proxy, 0, nullptr, 0);
    assert(g_noted.size() == 1 && g_noted[0] == g_other.proxy);
    assert(g_rifle.Count() == 2 && g_rifle.children[0] == g_model.proxy && g_rifle.children[1] == g_other.proxy);
    std::puts("scope save: ok");

    // The lens, from the draw to this frame's picture and then to the game thread's last one.
    void* table[119] = {};
    table[83] = reinterpret_cast<void*>(&DrawEntry);
    table[110] = reinterpret_cast<void*>(&FakeGetConstants);
    table[37] = reinterpret_cast<void*>(&FakeSetTarget);
    table[38] = reinterpret_cast<void*>(&FakeGetTarget);
    table[47] = table[48] = reinterpret_cast<void*>(&FakeViewport);
    table[57] = reinterpret_cast<void*>(&FakeSetState);
    table[58] = reinterpret_cast<void*>(&FakeGetState);
    void** device = table;
    uint8_t engineDevice[0x40] = {};
    Field<void*>(engineDevice, 0x38) = &device;
    const auto Present = [&] { reinterpret_cast<void(__fastcall*)(void*, void*, void*)>(g_base + 0x424150)(engineDevice, nullptr, nullptr); };
    Present();
    Scope::Corner quad[4];
    Glass(3840, 1600, 0.05f, -0.02f, 0.175f, quad, g_constants);
    auto* direct3D = reinterpret_cast<IDirect3DDevice9*>(&device);
    direct3D->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
    assert(g_draws == 1);
    const Screen::Lens lens = Scope::FrameLens();
    assert(lens.module == Module::Thermal && Near(lens.x, 2000) && Near(lens.y, 768) && Near(lens.radius, 280) && Near(lens.lookX, 2304));
    assert(Scope::Lens().radius == 0);
    Present();
    assert(Scope::FrameLens().radius == 0 && Near(Scope::Lens().radius, 280));
    // Lowered: the glass is not drawn.
    Present();
    assert(Scope::Lens().radius == 0 && g_presented == 3);
    direct3D->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));

    // The reticle goes to the frame, or where it is asked to go, and leaves the device as it was.
    Scope::MarkCorner reticle[6];
    Reticle(2000, 768, 280, reticle);
    const auto frame = reinterpret_cast<IUnknown*>(&g_frame), apart = reinterpret_cast<IUnknown*>(&g_apart);
    g_target = frame;
    const auto Mark = [&] { direct3D->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 2, reticle, sizeof(reticle[0])); };
    Mark();
    assert(g_drawnTo == frame && !Scope::CatchReticle(reinterpret_cast<IDirect3DSurface9*>(apart)));
    direct3D->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
    assert(g_drawnTo == frame);
    Mark();
    assert(g_drawnTo == apart && g_target == frame && g_writes == 7);
    assert(Scope::CatchReticle(nullptr) && !Scope::CatchReticle(nullptr));
    Mark();
    assert(g_drawnTo == frame);

    // Bullet Time's own draws are told by where they are called from: its gauge and tint may be kept back, its rings go on the heat too.
    auto* const theirs = reinterpret_cast<uint8_t*>(GetModuleHandleA("BulletTime.dll")) + 0x1000;
    uint8_t call[] = {0xFF, 0x74, 0x24, 0x14, 0xFF, 0x74, 0x24, 0x14, 0xFF, 0x74, 0x24, 0x14, 0xFF, 0x74, 0x24, 0x14, 0xFF, 0x74, 0x24, 0x14,
                      0xB8, 0, 0, 0, 0, 0xFF, 0xD0, 0xC2, 0x14, 0}; // the same five arguments, then the draw
    Field<void*>(call, 21) = reinterpret_cast<void*>(&DrawEntry);
    VirtualProtect(theirs, sizeof(call), PAGE_EXECUTE_READWRITE, &was);
    std::memcpy(theirs, call, sizeof(call));
    const auto Theirs = reinterpret_cast<decltype(&FakeDraw)>(theirs);
    const float rings[12][13] = {};
    int drawn = g_draws;
    assert(SUCCEEDED(Theirs(direct3D, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]))) && g_asked == 1 && g_draws == drawn + 1);
    g_keeps = true;
    assert(SUCCEEDED(Theirs(direct3D, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]))) && g_asked == 2 && g_draws == drawn + 1);
    assert(SUCCEEDED(Theirs(direct3D, D3DPT_TRIANGLELIST, 4, rings, sizeof(rings[0]))) && g_rings == 1 && g_draws == drawn + 2);
    direct3D->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 4, rings, sizeof(rings[0]));
    direct3D->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
    assert(g_asked == 2 && g_rings == 1 && g_draws == drawn + 4);

    // On its irons or a holographic sight the gun has no module's picture, and the scope back brings it back.
    g_rifle.component[0x85] = 0;
    Scope::Tick();
    assert(Scope::FrameLens().module == Module::None && Scope::Prompt() == nullptr && g_removed == 2);
    // Thermal goggles have to know of a lens that has no module, too.
    assert(Near(Scope::FrameLens().radius, 280));
    Press();
    assert(SavedOn(g_rifle) == 2);
    g_rifle.component[0x85] = 1;
    Scope::Tick();
    assert(Scope::FrameLens().module == Module::Thermal);
    // Sold or locked again: nothing, though the gun remembers.
    g_owned = 0b010;
    Scope::Tick();
    assert(Scope::FrameLens().module == Module::None && SavedOn(g_rifle) == 2);
    g_owned = 0b110;
    Scope::Tick();
    std::puts("scope lens: ok");

    // On its holographic sight the rifle takes the thermal one of its side: the other is put away.
    g_rifle.component[0x85] = 0;
    g_rifle.Count() = 0;
    g_rifle.values["WeaponCustomization.HoloWindow.X"] = 0.0044f;
    g_rifle.values["WeaponCustomization.HoloWindow.Y"] = 0.1599f;
    g_rifle.values["WeaponCustomization.HoloWindow.Z"] = 0.1796f;
    g_rifle.values["AimingOverhaul.Holo"] = 1;
    g_dot = "aiming-overhaul\\reticles\\red-dot.png";
    Field<void*>(g_rifle.graphic, 0x30) = g_partList;
    Field<uint32_t>(g_rifle.graphic, 0x34) = 2;
    Field<uint32_t>(g_parts[0], 4) = FCSE::Crc32("SCOPE_AR16_LOD0");
    Field<uint32_t>(g_parts[1], 4) = FCSE::Crc32("HOLO_LOD0");
    Field<void*>(g_theirs.graphic, 0x30) = g_partList;
    Field<uint32_t>(g_theirs.graphic, 0x34) = 2;
    Field<void*>(g_fast.graphic, 0x30) = g_partList;
    Field<uint32_t>(g_fast.graphic, 0x34) = 2;
    Field<void*>(g_model.graphic, 0x30) = g_sightPartList;
    Field<uint32_t>(g_model.graphic, 0x34) = 16;
    for (int i = 0; i < 16; i++) {
        g_sightPartList[i] = g_sightParts[i];
        Field<uint32_t>(g_sightParts[i], 4) = i < 4 ? Scope::kBodyParts[i] : Scope::kFootParts[i / 4 - 1][i % 4];
        g_sightShown[i] = true; // as the engine makes them
    }
    Field<void*>(g_rifle.component, 0x24) = g_state;
    Field<float>(g_state, 0x10) = 1000.0f;
    Field<const char*>(g_rifle.entity, 0x14) = "weapons.Primary.M16";
    Field<uint32_t>(g_rifle.entity, 0x24) = 19;
    const auto SightOf = [&] { return static_cast<int>(g_rifle.values["NightVision.ThermalSight"]); };
    Press();
    assert(SightOf() == 0 && Scope::Prompt() == nullptr && g_shown[1] && !Scope::NeedsHeat()); // not bought
    g_owned = 0b1110;
    Scope::Tick();
    assert(std::strstr(Scope::Prompt(), "red dot") != nullptr);
    Press();
    assert(SightOf() == 1 && std::strstr(Scope::Prompt(), "PAS-23") != nullptr && Scope::NeedsHeat());
    assert(g_spawned == "NightVision.ThermalSightNato" && g_rifle.Count() == 1 && Near(g_matrix[13] * 100, 18.49f) && Near(g_matrix[14] * 100, 17.96f));
    assert(g_shown[0] && !g_shown[1]);
    const Scope::Mount& mount = Scope::OnGun();
    assert(mount.module == Module::NatoSight && mount.gun == g_rifle.entity && std::equal(mount.at, mount.at + 3, g_matrix + 12));
    // It looks as its gun does, and brings a rail to one without.
    int foot = 0;
    assert(Shown(foot) == 0 && foot == 1);
    for (const auto& [left, state] : {std::pair{620.0f, 1}, {300.0f, 2}, {10.0f, 3}}) {
        g_left = left;
        Scope::Tick();
        assert(Shown(foot) == state && foot == 1);
    }
    Field<const char*>(g_rifle.entity, 0x14) = "weapons.Primary.G3KA4";
    Scope::SetWears(false);
    Scope::Tick();
    assert(Shown(foot) == 0 && foot == 0 && Near(g_matrix[13] * 100, 15.99f));
    Scope::SetWears(true);
    Scope::Tick();
    assert(Shown(foot) == 3 && foot == 0);
    // Walked along far from the world's origin it stays where it is on the gun, as both are drawn. Without what the plugin adds the
    // floats of the world shake it.
    {
        Field<uint32_t>(g_base, 0xFDF194) = 1;
        Field<uint32_t>(g_base, 0xFDF1AC) = FCSE::Crc32("CGraphicComponent");
        const float still[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        std::memcpy(reinterpret_cast<uint8_t*>(g_bones) + 0x50, still, 64);
        for (Thing* thing : {&g_player, &g_rifle, &g_model}) {
            std::memcpy(thing->binding + 0x80, still, 64);
            Field<void*>(thing->binding, 0xC0) = g_skeleton;
        }
        g_player.children[0] = g_rifle.proxy;
        g_player.Count() = 1;
        Field<uint8_t>(g_player.binding, 0xC5) = 1;
        const float on[3] = {0.0044f, 0.1599f, 0.1796f};
        std::memcpy(g_model.binding + 0xB0, on, 12);
        double most = 0, without = 0;
        for (int step = 0; step < 400; step++) {
            const float turn = 0.01f * static_cast<float>(step);
            const float held[16] = {std::cos(turn), std::sin(turn), 0, 0, -std::sin(turn), std::cos(turn), 0, 0, 0, 0, 1, 0, 0.21f, 0.34f, 1.52f, 1};
            std::memcpy(g_rifle.binding + 0x80, held, 64);
            alignas(16) float body[16];
            std::memcpy(body, still, 64);
            body[12] = 4321.37f + 0.0137f * static_cast<float>(step);
            body[13] = 3105.2f;
            body[14] = 29.3f;
            FakePlace(g_player.entity, nullptr, body, nullptr);
            for (int k = 0; k < 3; k++) {
                const auto place = [k](Thing& thing) { return static_cast<double>(Field<float>(thing.entity, 0x60 + 4 * k)); };
                const auto rest = [k](Thing& thing) { return static_cast<double>(Field<float>(thing.graphic, 0x1B0 + 4 * k)); };
                const double off = place(g_model) - place(g_rifle) - rest(g_rifle) - (held[k] * on[0] + held[4 + k] * on[1] + held[8 + k] * on[2]);
                most = (std::max)(most, std::fabs(off + rest(g_model)));
                without = (std::max)(without, std::fabs(off));
            }
        }
        std::printf("  on the gun, far out: off by %.4f mm at most, and by %.4f mm without what is added\n", 1000 * most, 1000 * without);
        assert(without > 0.0002 && most < 0.00002);
    }
    // Weapon Customization sets the gun up again: put right.
    g_shown[1] = true;
    Scope::Tick();
    assert(!g_shown[1]);
    // Its screen is seen until the frame is over. The dot is not drawn, and says where the gun points, from then on.
    Scope::MarkCorner dot[6];
    Dot(1900, 760, 6, dot);
    const float view[4][4] = {{1, 0, 0, 0}, {0, 0, 2, 0}, {0, 1, 0, 0}, {0, 1, 0, 0}};
    const float model[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0.5f}, {0, 0, 1, 0}};
    const auto DrawDot = [&] {
        const int before = g_draws;
        assert(SUCCEEDED(direct3D->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 2, dot, sizeof(dot[0]))));
        return g_draws - before;
    };
    Module sight = Module::None;
    assert(Scope::FrameWindow(sight) == nullptr);
    const float scale[2] = {1, 2};
    assert(Scope::SightDrawn(view, model, scale, 3840, 1600));
    const Scope::Window* window = Scope::FrameWindow(sight);
    assert(window != nullptr && sight == Module::NatoSight && window->corners[2][0] > 1920);
    assert(Near(window->aim[0], 1920) && Near(window->aim[1], 800)); // no dot at the hip
    assert(DrawDot() == 0 && Scope::FrameWindow(sight) == window && Near(window->aim[0], 1900) && Near(window->aim[1], 760));
    Present();
    assert(Scope::FrameWindow(sight) == nullptr);
    Scope::SightDrawn(view, model, scale, 3840, 1600);
    assert(Scope::FrameWindow(sight) == window && Near(window->aim[0], 1900) && Near(window->aim[1], 760));
    Present();
    Scope::SightDrawn(view, model, scale, 3840, 1600);
    assert(Scope::FrameWindow(sight) == window && Near(window->aim[0], 1920));
    // Held low, it looks there.
    const float low[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0.5f}, {0, -0.2f, 1, 0}};
    Scope::SightDrawn(view, low, scale, 3840, 1600);
    assert(Scope::FrameWindow(sight) == window && Near(window->aim[0], 1920) && Near(window->aim[1], 800 + 0.2f * 1600));
    Present();
    // Off again: all as it was. A red dot is drawn as ever, but gives off no heat.
    Press();
    assert(SightOf() == 0 && g_shown[1] && !Scope::NeedsHeat());
    assert(std::strstr(Scope::Prompt(), "red dot") != nullptr && g_rifle.Count() == 0);
    assert(DrawDot() == 1 && Scope::FrameWindow(sight) == nullptr);
    Scope::CatchReticle(reinterpret_cast<IDirect3DSurface9*>(apart));
    assert(DrawDot() == 0 && !Scope::CatchReticle(nullptr));
    // A Soviet gun's is the other one, which is not bought.
    g_dot = "weapon-customization\\reticles\\green-dot.png";
    Scope::Tick();
    assert(Scope::Prompt() == nullptr);
    g_owned = 0b11110;
    Press();
    assert(g_spawned == "NightVision.ThermalSightSoviet" && std::strstr(Scope::Prompt(), "Katran-2") != nullptr);
    // With a night vision one too the key goes on to that, and only then back to the dot.
    g_owned = 0b1011110;
    Press();
    assert(SightOf() == 2 && g_spawned == "NightVision.NightSightSoviet" && std::strstr(Scope::Prompt(), "1PN93-1") != nullptr);
    assert(Scope::OnGun().module == Module::SovietNight && Scope::NeedsHeat() && !g_shown[1]);
    Press();
    assert(SightOf() == 0 && g_shown[1] && std::strstr(Scope::Prompt(), "red dot") != nullptr);
    Press();
    assert(SightOf() == 1);
    // Back on its scope the gun shows the module it had.
    g_rifle.values["AimingOverhaul.Holo"] = 0;
    g_rifle.component[0x85] = 1;
    Scope::Tick();
    assert(g_spawned == "NightVision.ScopeModuleThermal" && !Scope::NeedsHeat());
    std::puts("sights: ok");

    // The M249's rail is on its cover, and so what is on that goes with it, Weapon Customization's own dot too while it is open and its scope ever.
    {
        const auto posed = [](int bone) { return reinterpret_cast<float*>(g_bones[bone]) + 0x50 / 4; };
        const float shut[16] = {0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0.163633f, 0.144239f, 1};
        const float turned[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1}; // about the hinge, right through the gun
        float open[16];
        ArmPose::Times(turned, shut, open);
        std::copy_n(shut, 16, posed(1));
        g_rifle.component[0x85] = 0;
        Scope::Tick(); // off the gun that it was
        g_rifle.component[0x85] = 1;
        Field<const char*>(g_rifle.entity, 0x14) = "weapons.Special.M249_Saw";
        Field<uint32_t>(g_rifle.entity, 0x24) = 24;
        // Weapon Customization has set it up, and what it gives it is both mods'.
        const float ocular = g_rifle.values["AimingOverhaul.ScopeOcularY"];
        g_rifle.values["WeaponCustomization.ScopeOcularY"] = ocular;
        g_rifle.values["AimingOverhaul.ScopeOcularRadius"] = 0.0121f;
        g_rifle.Count() = 0;
        g_changed = 0;
        const auto seen = [](Thing& thing) { return (Field<uint32_t>(thing.entity, 0x70) & 0x100) != 0; };
        // Where on the gun a thing on the cover is while that is shut.
        const auto on = [&](Thing& thing, const float (&at)[3]) {
            float all[16];
            ArmPose::Times(thing.matrix, shut, all);
            const float want[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, at[0], at[1], at[2], 1};
            return thing.bone == FCSE::Crc32("CASING") && std::equal(all, all + 16, want, [](float a, float b) { return std::fabs(a - b) < 1e-5f; });
        };
        Scope::Tick();
        Scope::Tick();
        const Scope::Mount& mount = Scope::OnGun();
        assert(mount.cover && mount.module == Module::Thermal && on(g_model, mount.at) && on(g_theirs, {0, -0.06f, 0}) && Near(mount.space[0], 1) && Near(mount.space[14] * 100, 0));
        // The scope has gone back on the cover for the module to have the rail, and Aiming Overhaul is told, once.
        assert(Near(mount.at[1] * 100, (ocular - 0.06f + 0.0925f) * 100) && Near(g_rifle.values["AimingOverhaul.ScopeOcularY"] * 100, (ocular - 0.06f) * 100) && g_changed == 1);
        assert(Shown(foot) == 0 && foot == 2 && !g_shown[0] && seen(g_theirs) && g_carried[0] && !g_carried[1] && g_rifle.Count() == 3 && !seen(g_fast));
        // It has the gun's rust as soon as its model is in, and again only as the gun gets worse.
        assert(g_rust < 0);
        Field<uint32_t>(g_materials, 0x24) = 2;
        g_left = 900.0f;
        Scope::Tick();
        const int rusted = g_rusted;
        Scope::Tick();
        assert(Near(g_rust * 100, 90) && g_rusted == rusted);
        g_left = 750.0f;
        Scope::Tick();
        assert(Near(g_rust * 100, 75) && g_rusted == rusted + 2);
        // Set up anew, it goes back again.
        g_rifle.values["AimingOverhaul.ScopeOcularY"] = ocular;
        g_shown[0] = true;
        Scope::Tick();
        assert(Near(mount.at[1] * 100, (ocular - 0.06f + 0.0925f) * 100) && g_changed == 2 && !g_shown[0]);
        // It is there without a module too, shut and open.
        const float fitted = g_rifle.values["NightVision.ScopeModule"];
        g_rifle.values["NightVision.ScopeModule"] = 0;
        Scope::Tick();
        assert(mount.module == Module::None && Near(g_rifle.values["AimingOverhaul.ScopeOcularY"] * 100, (ocular - 0.06f) * 100) && on(g_theirs, {0, -0.06f, 0}));
        assert(!g_shown[0] && seen(g_theirs) && g_carried[0]);
        std::copy_n(open, 16, posed(1));
        g_rifle.values["NightVision.ScopeModule"] = fitted;
        Scope::Tick();
        assert(!g_shown[0] && seen(g_theirs) && g_carried[0] && !g_carried[1] && Near(mount.space[0], open[4]) && !Near(mount.space[14], 0) && g_changed == 2);
        // While he looks through it, it stays where the lens is, as he does when the gun jams and its cover flies open; and as soon as he does not,
        // the cover has it.
        direct3D->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
        Present();
        Scope::Tick();
        const float back[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -0.06f, 0, 1};
        assert(seen(g_fast) && !seen(g_theirs) && g_carriedFast[0] && !g_carriedFast[1] && !g_shown[0]);
        assert(g_fast.bone == 0xB0B0 && std::equal(back, back + 16, g_fast.matrix, [](float a, float b) { return std::fabs(a - b) < 1e-5f; }));
        Present();
        Scope::Tick();
        assert(!seen(g_fast) && seen(g_theirs));
        std::copy_n(shut, 16, posed(1));
        // Its holographic sight likewise, but not one that ours stands in for.
        g_rifle.values["AimingOverhaul.Holo"] = 1;
        g_rifle.values["NightVision.ThermalSight"] = 0;
        std::copy_n(open, 16, posed(1));
        Scope::Tick();
        assert(!g_shown[1] && seen(g_theirs) && g_carried[1] && !g_carried[0]);
        g_rifle.values["NightVision.ThermalSight"] = 1;
        Scope::Tick();
        assert(!g_shown[1] && !seen(g_theirs) && on(g_model, mount.at) && mount.module == Module::SovietSight);
        g_rifle.values["AimingOverhaul.Holo"] = 0;
        std::copy_n(shut, 16, posed(1));
        Scope::Tick();
        Scope::Tick();
        assert(g_rifle.Count() == 3 && seen(g_theirs) && !seen(g_fast) && g_carried[0] && g_changed == 2);
    }
    std::puts("on a cover: ok");

    // Dropped with its module, and picked up again as another gun.
    using DropFn = uint8_t*(__fastcall*)(uint8_t*, void*, uint8_t*, int32_t);
    reinterpret_cast<DropFn>(g_base + 0x12DB20)(g_inventory, nullptr, g_rifle.component, 0);
    assert(SavedOn(g_pickup) == 2 && g_pickup.values["NightVision.ThermalSight"] == 1);
    MakeScoped(g_other);
    using PickFn = bool(__fastcall*)(uint8_t*, void*, uint8_t*, uint32_t);
    const PickFn pick = reinterpret_cast<PickFn>(g_base + 0x99E90);
    assert(pick(g_pickup.component, nullptr, g_player.proxy, 0) && SavedOn(g_other) == 2);
    // The world goes, and everything in it.
    g_inHand = g_other.component;
    Scope::Tick();
    Scope::Unload();
    assert(Scope::FrameLens().module == Module::None && Scope::Prompt() == nullptr);
    assert(Scope::OnGun().gun == nullptr);
    std::puts("scope drop: ok");

    // Its button or knob, a model of its own that both worlds know, in its place on the same root and moved as it is worked.
    g_rifle.Count() = 0;
    constexpr const char* kOnGun[] = {"", "ScopeModuleNV", "ScopeModuleThermal", "ThermalSightNato", "ThermalSightSoviet", "NightSightNato", "NightSightSoviet"};
    for (const Module module : {Module::NightVision, Module::Thermal, Module::NatoSight, Module::SovietSight, Module::NatoNight, Module::SovietNight}) {
        // One of each is spawned after the other, so the last is what is looked at.
        const int parts = IsTube(module) ? 1 : 3;
        for (int part = 0; part < parts; part++) {
            const std::string stem = std::array{"_switch", "_up", "_down"}[part], name = kOnGun[static_cast<int>(module)] + stem;
            for (const std::string world : {"world1", "world2"}) {
                std::ifstream library("layer-modules/mods/worlds/" + world + "/generated/entitylibrary.fcb/NightVision/" + name + ".xml");
                const std::string entry((std::istreambuf_iterator<char>(library)), {});
                const size_t to = entry.find(stem + ".xbg"), from = entry.rfind("graphics\\objects\\nightvision\\", to);
                assert(from != std::string::npos && to != std::string::npos);
                std::string path = "layer/mods/" + entry.substr(from, to - from) + stem + ".xbg";
                std::replace(path.begin(), path.end(), '\\', '/');
                assert(std::ifstream(path).good());
            }
        }
        const Scope::Mount mount = {module, g_rifle.entity, {0.01f, 0.2f, 0.1f}};
        Turning worked;
        Scope::ShowSwitches(mount, worked);
        assert(g_spawned == std::string("NightVision.") + kOnGun[static_cast<int>(module)] + (parts > 1 ? "_down" : "_switch") && g_rifle.Count() == static_cast<uint32_t>(parts));
        assert(Near(g_matrix[0] * 100, 100) && Near(g_matrix[12] * 1000, 10) && Near(g_matrix[13] * 1000, 200) && Near(g_matrix[14] * 1000, 100));
        // A key goes straight in, by 2 mm; a knob turns where it is.
        worked.part = parts - 1;
        worked.press = 0.5f;
        Scope::ShowSwitches(mount, worked);
        assert(ControlOf(module, worked.part).knob ? g_matrix[5] < 0.95f && Near(g_matrix[0] * 100, 100) : Near(g_matrix[14] * 1000, 98) && Near(g_matrix[5] * 100, 100));
        Scope::ShowSwitches({}, {});
        assert(g_rifle.Count() == 0);
    }
    std::puts("its button or knob: ok");

    // Set down in the world, as the armoury's crate is: bound to nothing, moved only when it is to be, taken away by its id.
    static Attachment crate;
    const int removed = g_removed;
    const float place[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 1282, 3105, 29, 1};
    assert(crate.Put("NightVision.Crate", place) == g_model.entity && g_spawned == "NightVision.Crate");
    assert(g_matrix[1] == 1 && g_matrix[12] == 1282 && g_matrix[14] == 29 && (Field<uint32_t>(g_model.entity, 0x70) & 0x400) == 0);
    std::memset(g_matrix, 0, sizeof(g_matrix));
    g_spawned.clear();
    assert(crate.Put("NightVision.Crate", place) == g_model.entity && g_spawned.empty() && g_matrix[12] == 0);
    Field<void*>(g_model.binding, 0x18) = nullptr;
    assert(crate.Put(nullptr, place) == nullptr && g_removed == removed + 1 && crate.Entity() == nullptr);
    assert(crate.Put(nullptr, place) == nullptr && g_removed == removed + 1);
    // Picked up: the game has taken it away itself.
    crate.Put("NightVision.Crate", place);
    Field<void*>(g_model.proxy, 0xC) = nullptr;
    crate.Forget();
    assert(crate.Entity() == nullptr && g_removed == removed + 1 && Field<int32_t>(g_model.proxy, 8) == 1);
    std::puts("crate on the game's image: ok");
}
#endif
