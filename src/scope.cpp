#include "scope.h"

#include "engine.h"
#include "gear.h"
#include "scope_frame.h"
#include "scope_model.h"
#include "scope_rules.h"
#include "sound.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <vector>

namespace {
    using namespace NightVision;

    // The module on a gun, by its number, on the gun's own entity or its pickup's, so that a save has it.
    constexpr const char* kSaved = "NightVision.ScopeModule";
    // What fitting sounds like, by the device the module is nearest to.
    constexpr Device kLike[] = {Device::Gen3, Device::Gen3, Device::ThermalHigh};
    constexpr int kKey = '4';

    // The local player's terminal; its implementation, which holds the proxy of the player's entity; and the
    // entity in a proxy.
    using GetTerminalFn = uint8_t*(__cdecl*)();
    FCSE::Relocation<GetTerminalFn> g_getTerminal{FCSE::Uplay(0x00831870)};
    constexpr ptrdiff_t kImplementation = 0x04;
    constexpr ptrdiff_t kPlayerProxy = 0x08;
    constexpr ptrdiff_t kProxyEntity = 0x0C;
    // An entity's component of a class, once its job is done, and the class CPawn, the fourth its own names.
    using WaitFn = void(__fastcall*)(uint8_t* entity);
    using ComponentFn = uint8_t*(__fastcall*)(uint8_t* entity, void* unused, const uint32_t* type);
    using HierarchyFn = const uint8_t*(__cdecl*)();
    FCSE::Relocation<WaitFn> g_wait{FCSE::Uplay(0x004DD4F0)};
    FCSE::Relocation<ComponentFn> g_component{FCSE::Uplay(0x004E2CC0)};
    FCSE::Relocation<HierarchyFn> g_pawnClasses{FCSE::Uplay(0x00040A80)};
    constexpr ptrdiff_t kPawnClass = 0x08 + 3 * 4;
    // The pawn's data, the inventory view in it and the view's inventory: the list of its items, of which one that
    // is a weapon gives it. And the weapon in the view's hands.
    using WeaponInHandFn = uint8_t*(__fastcall*)(uint8_t* view, void* unused);
    using ItemWeaponFn = uint8_t*(__fastcall*)(uint8_t* item);
    FCSE::Relocation<WeaponInHandFn> g_weaponInHand{FCSE::Uplay(0x00127DA0)};
    constexpr ptrdiff_t kPawnData = 0x10;
    constexpr ptrdiff_t kInventoryView = 0x4F0;
    constexpr ptrdiff_t kInventory = 0x04;
    constexpr ptrdiff_t kItems = 0x04;
    constexpr size_t kItemWeaponSlot = 0x14 / sizeof(uint32_t);
    // Whether a weapon's sights are a scope's, which Weapon Customization keeps to the sight it is on.
    constexpr ptrdiff_t kHasScope = 0x85;

    // CPickupWeapon::Pick, by the picker's proxy, and the inventory's drop, which gives the pickup it made.
    using PickFn = bool(__fastcall*)(uint8_t* pickup, void* unused, uint8_t* picker, uint32_t addOnly);
    using DropFn = uint8_t*(__fastcall*)(uint8_t* inventory, void* unused, uint8_t* weapon, int32_t flag);
    FCSE::Relocation<PickFn> g_pick{FCSE::Uplay(0x00099E90)};
    FCSE::Relocation<DropFn> g_drop{FCSE::Uplay(0x0012DB20)};
    PickFn g_originalPick = nullptr;
    DropFn g_originalDrop = nullptr;

    bool g_on = false;
    // Weapon Customization's selector, as it tells Aiming Overhaul.
    std::atomic<bool> g_open{false};
    bool g_keyWas = true;
    std::atomic<const char*> g_prompt{nullptr};

    const FCSE_EntityDataAPI& Data() { return *FCSE::ApiPointer()->EntityData; }

    // Both load whenever they do, so it is asked from the first frame on, when every plugin is in.
    bool Both() {
        static const bool both = GetModuleHandleA("AimingOverhaul.dll") != nullptr &&
                                 GetModuleHandleA("WeaponCustomization.dll") != nullptr;
        return both;
    }

    uint8_t* Player() {
        uint8_t* at = g_getTerminal ? g_getTerminal() : nullptr;
        for (const ptrdiff_t offset : {kImplementation, kPlayerProxy, kProxyEntity}) {
            at = at != nullptr ? Field<uint8_t*>(at, offset) : nullptr;
        }
        return at;
    }

    uint8_t* View() {
        uint8_t* player = Player();
        if (player == nullptr || !g_wait || !g_component || !g_pawnClasses) {
            return nullptr;
        }
        g_wait(player);
        uint8_t* pawn = g_component(player, nullptr, &Field<uint32_t>(g_pawnClasses(), kPawnClass));
        uint8_t* data = pawn != nullptr ? Field<uint8_t*>(pawn, kPawnData) : nullptr;
        return data != nullptr ? data + kInventoryView : nullptr;
    }

    int32_t Saved(uint8_t* component) {
        int32_t saved = 0;
        Data().GetInt(Data().EntityOf(component), kSaved, &saved);
        return saved;
    }

    void Save(uint8_t* component, int32_t module) { Data().SetInt(Data().EntityOf(component), kSaved, module); }

    // The magnifying scope a weapon is on now, by what Aiming Overhaul goes by itself: its ocular, a holographic
    // sight's window having none.
    struct Ocular {
        float x = 0, y = 0, z = 0, radius = 0;
    };
    bool OnScope(uint8_t* weapon, void* entity, Ocular& ocular) {
        int32_t holo = 0;
        Data().GetInt(entity, "AimingOverhaul.Holo", &holo);
        return Field<uint8_t>(weapon, kHasScope) != 0 && holo == 0 &&
               Data().GetFloat(entity, "AimingOverhaul.ScopeOcularRadius", &ocular.radius) && ocular.radius > 0.0f &&
               Data().GetFloat(entity, "AimingOverhaul.ScopeOcularX", &ocular.x) &&
               Data().GetFloat(entity, "AimingOverhaul.ScopeOcularY", &ocular.y) &&
               Data().GetFloat(entity, "AimingOverhaul.ScopeOcularZ", &ocular.z);
    }

    void OnInspect(const char*, const void* data, size_t size, void*) {
        g_open = size >= 1 && *static_cast<const uint8_t*>(data) != 0;
    }

    // Whether the key went down while the selector is open; one held as it opens is no choice.
    bool KeyPressed() {
        DWORD process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        const bool down = (GetAsyncKeyState(kKey) & 0x8000) != 0;
        const bool pressed = g_open && down && !g_keyWas && process == GetCurrentProcessId();
        g_keyWas = down || !g_open;
        return pressed;
    }

    void Show(uint8_t* gun, Module module, const Ocular& ocular) {
        // Clear of the front of the scope, on its axis.
        const float length = Scope::Length(ocular.radius);
        Scope::SetFitted(module);
        Scope::ShowModel(gun, length > 0.0f ? module : Module::None, {ocular.x, ocular.y + length, ocular.z});
    }

    std::vector<uint8_t*> Weapons() {
        std::vector<uint8_t*> weapons;
        uint8_t* view = View();
        const uint8_t* inventory = view != nullptr ? Field<const uint8_t*>(view, kInventory) : nullptr;
        const uint8_t* list = inventory != nullptr ? Field<const uint8_t*>(inventory, kItems) : nullptr;
        for (uint32_t i = 0; list != nullptr && i < Field<uint32_t>(list, 4); i++) {
            uint8_t* item = Field<uint8_t**>(list, 0)[i];
            uint8_t* weapon = item != nullptr ? Field<ItemWeaponFn*>(item, 0)[kItemWeaponSlot](item) : nullptr;
            if (weapon != nullptr) {
                weapons.push_back(weapon);
            }
        }
        return weapons;
    }

    // The engine makes a gun anew from its pickup, and the pickup from the gun, so the module is handed on.
    bool __fastcall PickDetour(uint8_t* pickup, void* unused, uint8_t* picker, uint32_t addOnly) {
        const bool players = picker != nullptr && Field<uint8_t*>(picker, kProxyEntity) == Player();
        const int32_t saved = players && Both() ? Saved(pickup) : 0;
        if (saved == 0) {
            return g_originalPick(pickup, unused, picker, addOnly);
        }
        const std::vector<uint8_t*> before = Weapons();
        const bool picked = g_originalPick(pickup, unused, picker, addOnly);
        for (uint8_t* weapon : Weapons()) {
            if (std::find(before.begin(), before.end(), weapon) == before.end()) {
                Save(weapon, saved);
            }
        }
        return picked;
    }

    uint8_t* __fastcall DropDetour(uint8_t* inventory, void* unused, uint8_t* weapon, int32_t flag) {
        uint8_t* view = Both() && weapon != nullptr ? View() : nullptr;
        const bool players = view != nullptr && inventory == Field<uint8_t*>(view, kInventory);
        const int32_t saved = players ? Saved(weapon) : 0;
        if (saved != 0) {
            // Off before its gun is gone; the next frame puts it on the gun that is then in hand.
            Show(nullptr, Module::None, {});
        }
        uint8_t* pickup = g_originalDrop(inventory, unused, weapon, flag);
        if (pickup != nullptr && saved != 0) {
            Save(pickup, saved);
        }
        return pickup;
    }

    const char* PromptFor(Module module) {
        switch (module) {
        case Module::NightVision: return "4  Scope module: night vision";
        case Module::Thermal: return "4  Scope module: thermal";
        default: return "4  Scope module: none";
        }
    }
}

bool NightVision::Scope::Install() {
    const FCSE_PluginAPI* api = FCSE::ApiPointer();
    if (!g_weaponInHand || !InstallFrame() || !api->Listen("AimingOverhaul.Inspect", &OnInspect, nullptr)) {
        FCSE::Logf("scope: the gun in hand or the frame was not found, so there are no scope modules");
        return false;
    }
    g_on = true;
    InstallModel();
    if (!Hook(g_pick, &PickDetour, &g_originalPick) || !Hook(g_drop, &DropDetour, &g_originalDrop)) {
        FCSE::Logf("scope: a gun picked up or dropped cannot be followed, so it can lose its scope module");
    }
    return true;
}

void NightVision::Scope::Tick() {
    if (!g_on || !Both()) {
        return;
    }
    const bool pressed = KeyPressed();
    uint8_t* view = View();
    uint8_t* weapon = view != nullptr ? g_weaponInHand(view, nullptr) : nullptr;
    auto* gun = weapon != nullptr ? static_cast<uint8_t*>(Data().EntityOf(weapon)) : nullptr;
    const bool nightVision = Gear::Owns(Module::NightVision);
    const bool thermal = Gear::Owns(Module::Thermal);
    Ocular ocular;
    if (gun == nullptr || (!nightVision && !thermal) || !OnScope(weapon, gun, ocular)) {
        g_prompt = nullptr;
        Show(nullptr, Module::None, {});
        return;
    }
    Module module = Fitted(Saved(weapon), nightVision, thermal);
    if (pressed) {
        module = Step(module, nightVision, thermal);
        Save(weapon, static_cast<int32_t>(module));
        Sound::Play(Sound::Cue::Fit, kLike[static_cast<size_t>(module)]);
    }
    g_prompt = g_open ? PromptFor(module) : nullptr;
    Show(gun, module, ocular);
}

void NightVision::Scope::Unload() {
    g_open = false;
    g_prompt = nullptr;
    SetFitted(Module::None);
    ForgetModel();
}

NightVision::Screen::Lens NightVision::Scope::Lens() { return LastLens(); }

const char* NightVision::Scope::Prompt() { return g_prompt; }
