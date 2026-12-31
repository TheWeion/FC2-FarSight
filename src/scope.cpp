#include "scope.h"

#include "attachment.h"
#include "engine.h"
#include "gear.h"
#include "player.h"
#include "scope_frame.h"
#include "scope_model.h"
#include "scope_rules.h"
#include "sound.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <iterator>
#include <string>
#include <vector>

namespace {
    using namespace NightVision;

    // On a gun's own entity or its pickup's, so that a save has them: the module on its scope, by its number, and what is where its
    // holographic sight was, by Scope::SightOn.
    constexpr const char* kSaved[] = {"NightVision.ScopeModule", "NightVision.ThermalSight"};
    using Fitting = std::array<int32_t, 2>;
    // What fitting sounds like, by the device the module or sight is nearest to.
    constexpr Device kLike[] = {Device::Gen3, Device::Gen3, Device::ThermalHigh, Device::ThermalHigh, Device::ThermalLow, Device::Gen3, Device::Gen3Dual};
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
    // is a weapon gives it. And the weapon in the view's hands. Ammunition and gadgets have no such entry in their
    // tables, so an item is asked for its classes first: how many, and their ids. A weapon item's is made on first use.
    using WeaponInHandFn = uint8_t*(__fastcall*)(uint8_t* view, void* unused);
    using ItemWeaponFn = uint8_t*(__fastcall*)(uint8_t* item);
    FCSE::Relocation<WeaponInHandFn> g_weaponInHand{FCSE::Uplay(0x00127DA0)};
    constexpr ptrdiff_t kPawnData = 0x10;
    constexpr ptrdiff_t kInventoryView = 0x4F0;
    constexpr ptrdiff_t kInventory = 0x04;
    constexpr ptrdiff_t kItems = 0x04;
    using ItemClassesFn = const uint8_t*(__fastcall*)(uint8_t* item);
    FCSE::Relocation<void(__cdecl*)()> g_makeWeaponItemClass{FCSE::Uplay(0x00126210)};
    FCSE::Relocation<const uint32_t*> g_weaponItemClass{FCSE::Uplay(0x00FE46EC)};
    constexpr size_t kItemClassesSlot = 0x04 / sizeof(uint32_t), kItemWeaponSlot = 0x14 / sizeof(uint32_t);
    constexpr ptrdiff_t kClassCount = 0x04, kClassIds = 0x08;
    // Whether a weapon's sights are a scope's, which Weapon Customization keeps to the sight it is on.
    constexpr ptrdiff_t kHasScope = 0x85;

    // A gun's graphic component: the models it draws, each with the hash of its name first but one, and showing or hiding one.
    using ShowPartFn = bool(__fastcall*)(uint8_t* graphic, void* unused, uint32_t index, bool visible);
    FCSE::Relocation<ShowPartFn> g_showPart{FCSE::Uplay(0x0051A440)};
    constexpr ptrdiff_t kParts = 0x30;
    constexpr ptrdiff_t kPartCount = 0x34;
    constexpr ptrdiff_t kPartName = 0x04;
    // An entity's name, its archetype's: the text, which is inside when it is short, and its length.
    constexpr ptrdiff_t kNameText = 0x14, kNameLength = 0x24;
    // What is left of a weapon's reliability, and in its state the most there can be.
    using ReliabilityFn = float(__fastcall*)(uint8_t* weapon, void* unused);
    FCSE::Relocation<ReliabilityFn> g_reliability{FCSE::Uplay(0x0012E9F0)};
    constexpr ptrdiff_t kWeaponState = 0x24;
    constexpr ptrdiff_t kMostReliability = 0x10;
    // How clean or rusty an entity's parts are is in its materials' own component, which it is given on first use: how many it has.
    // Setting them all by the share left is a pickup's, which goes by nothing of itself but its entity's proxy.
    using MakeMaterialsFn = uint8_t*(__fastcall*)(uint8_t* entity);
    using SetRustFn = void(__fastcall*)(const void* pickup, void* unused, float left);
    FCSE::Relocation<MakeMaterialsFn> g_makeMaterials{FCSE::Uplay(0x00098710)};
    FCSE::Relocation<SetRustFn> g_setRust{FCSE::Uplay(0x00098CD0)};
    constexpr ptrdiff_t kMaterialCount = 0x24;
    constexpr ptrdiff_t kProxy = 0x2C;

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
    std::atomic<bool> g_wears{true};
    Scope::Mount g_mount;
    // The gun whose holographic sight has been put away for one of ours.
    uint8_t* g_replaced = nullptr;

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

    Fitting Saved(uint8_t* component) {
        Fitting saved = {};
        for (size_t i = 0; i < saved.size(); i++) {
            Data().GetInt(Data().EntityOf(component), kSaved[i], &saved[i]);
        }
        return saved;
    }

    void Save(uint8_t* component, const Fitting& saved) {
        for (size_t i = 0; i < saved.size(); i++) {
            Data().SetInt(Data().EntityOf(component), kSaved[i], saved[i]);
        }
    }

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

    // The thermal sight for a gun's side, that being on its holographic one now; None for any other.
    Module SideOf(void* gun) {
        int32_t holo = 0;
        char dot[128] = {};
        return Data().GetInt(gun, "AimingOverhaul.Holo", &holo) && holo != 0 &&
                       Data().GetString(gun, "AimingOverhaul.ScopeReticle", dot, sizeof dot)
                   ? Scope::SightFor(dot)
                   : Module::None;
    }

    // The engine leaves alone what is as it is to be. Weapon Customization has this call too, and keeps its own parts off all but the
    // player's gun by their names, which the engine does not ask for here: so a `copy` of them goes without one meanwhile.
    void ShowPart(uint8_t* entity, uint32_t name, bool visible, bool copy = false) {
        uint8_t* graphic = Player::Component(entity, FCSE::Crc32("CGraphicComponent"));
        for (uint32_t i = 0; graphic != nullptr && i < Field<uint32_t>(graphic, kPartCount); i++) {
            uint8_t* part = Field<uint8_t**>(graphic, kParts)[i];
            if (part != nullptr && Field<uint32_t>(part, kPartName) == name) {
                Field<uint32_t>(part, kPartName) = copy ? 0 : name;
                g_showPart(graphic, nullptr, i, visible);
                Field<uint32_t>(part, kPartName) = name;
            }
        }
    }

    // Puts a gun's holographic sight away, or back: `away` once a frame, as Weapon Customization shows it anew whenever the gun
    // changes. The middle of its window goes to `at`.
    bool Replace(uint8_t* gun, bool away, float (&at)[3]) {
        constexpr const char* kWindow[] = {"WeaponCustomization.HoloWindow.X", "WeaponCustomization.HoloWindow.Y", "WeaponCustomization.HoloWindow.Z"};
        for (size_t i = 0; i < std::size(kWindow); i++) {
            if (!Data().GetFloat(gun, kWindow[i], &at[i])) {
                return false;
            }
        }
        ShowPart(gun, Scope::kTheirDot, !away);
        g_replaced = away ? gun : nullptr;
        return true;
    }

    Scope::Foot FootOf(const uint8_t* gun) {
        const uint32_t length = Field<uint32_t>(gun, kNameLength);
        return length < 16 ? Scope::FootOn({}) : Scope::FootOn({Field<const char*>(gun, kNameText), length});
    }

    // The share of a gun's reliability that is left.
    float LeftOf(uint8_t* weapon) {
        const uint8_t* state = Field<const uint8_t*>(weapon, kWeaponState);
        const float most = state != nullptr ? Field<float>(state, kMostReliability) : 0.0f;
        return g_reliability && most > 0.0f ? g_reliability(weapon, nullptr) / most : 1.0f;
    }

    // Gives a copy of a gun's parts the gun's rust. The engine sees to the gun's own alone, and what nobody tells is all rust.
    void RustAs(uint8_t* copy, float left, bool fast) {
        static struct {
            uint8_t* done = nullptr;
            float was = 0.0f;
        } copies[2];
        auto& [done, was] = copies[fast];
        if (copy == nullptr) {
            done = nullptr;
        } else if ((copy != done || left != was) && g_makeMaterials && g_setRust) {
            uint8_t* materials = Player::Component(copy, FCSE::Crc32("CCustomMaterialComponent"));
            materials = materials != nullptr ? materials : g_makeMaterials(copy);
            const void* const pickup[] = {nullptr, nullptr, Field<const void*>(copy, kProxy)};
            g_setRust(pickup, nullptr, left);
            // It has none until the copy's model is in.
            done = materials != nullptr && Field<uint32_t>(materials, kMaterialCount) != 0 ? copy : nullptr;
            was = left;
        }
    }

    // What there is now on the gun, on the foot that fits that, or none.
    void Put(const Scope::Mount& mount, int wear, int foot) {
        g_mount = mount;
        g_mount.cover = FootOf(mount.gun).cover;
        if (!Scope::SpaceOf(mount.gun, g_mount.cover, g_mount.space)) {
            g_mount = {};
        }
        uint8_t* model = Scope::ShowModel(g_mount);
        for (int i = 0; model != nullptr && i < static_cast<int>(std::size(Scope::kBodyParts)); i++) {
            ShowPart(model, Scope::kBodyParts[i], i == wear);
            for (int kind = 0; kind < static_cast<int>(std::size(Scope::kFootParts)); kind++) {
                ShowPart(model, Scope::kFootParts[kind][i], i == wear && kind == foot);
            }
        }
    }

    // Where the scope on the gun is to Aiming Overhaul, which has the eye go with it: so far back from where Weapon Customization, as it
    // sets the gun up, has it.
    void SetBack(void* gun, float back, Ocular& ocular) {
        float own = 0.0f;
        if (Data().GetFloat(gun, "WeaponCustomization.ScopeOcularY", &own) && std::fabs(own - back - ocular.y) > 1e-4f) {
            ocular.y = own - back;
            Data().SetFloat(gun, "AimingOverhaul.ScopeOcularY", ocular.y);
            FCSE::ApiPointer()->Send("AimingOverhaul.GunChanged", nullptr, 0);
        }
    }

    // Weapon Customization has its optics fast to the gun, where the M249's cover would open through them and a module has no rail: while
    // that is open, or they are to be farther back, the cover has them. `part` is the one on the gun now, 0 where that is ours or none.
    // Aiming Overhaul has a scope's picture where that is with the cover shut, and a jam throws the cover open while he still looks through
    // it. So for as long as he does, a second one that is fast to the gun has its place.
    // Whether the cover can have them yet.
    bool CarryTheirs(uint8_t* weapon, uint8_t* gun, uint32_t part, float back = 0.0f) {
        const bool cover = gun != nullptr && FootOf(gun).cover;
        uint8_t* const copies[] = {Scope::ShowTheirs(cover ? gun : nullptr, back, false), Scope::ShowTheirs(cover && back > 0.0f ? gun : nullptr, back, true)};
        const float left = cover ? LeftOf(weapon) : 0.0f;
        RustAs(copies[0], left, false);
        RustAs(copies[1], left, true);
        float shut[16], now[16];
        if (copies[0] == nullptr || !Scope::SpaceOf(gun, false, shut) || !Scope::SpaceOf(gun, true, now)) {
            return false;
        }
        const bool there = part != 0 && (back > 0.0f || !std::equal(shut, shut + 16, now, [](float a, float b) { return std::fabs(a - b) < 1e-3f; }));
        if (part != 0) {
            ShowPart(gun, part, !there);
        }
        const bool fast = copies[1] != nullptr && Scope::LastLens().radius > 0.0f;
        for (uint8_t* copy : copies) {
            if (copy == nullptr) {
                continue;
            }
            for (const uint32_t one : {Scope::kTheirDot, Scope::kTheirScope}) {
                ShowPart(copy, one, one == part, true);
            }
            if (there && copy == copies[fast]) {
                Attachment::DrawAs(gun, copy);
            } else {
                Attachment::SetVisible(copy, false);
            }
        }
        return true;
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

    void TakeOff() {
        g_mount = {};
        Scope::SetFitted(Module::None);
        Scope::ShowModel(g_mount);
        Scope::ShowSwitches(g_mount, {});
    }

    void Show(uint8_t* gun, Module module, const Ocular& ocular) {
        // Clear of the front of the scope, on its axis.
        const float length = Scope::Length(ocular.radius);
        Put({length > 0.0f ? module : Module::None, gun, {ocular.x, ocular.y + length, ocular.z}}, 0, FootOf(gun).kind);
        Scope::SetFitted(module);
    }

    bool IsWeapon(uint8_t* item) {
        const uint8_t* classes = Field<ItemClassesFn*>(item, 0)[kItemClassesSlot](item);
        const uint32_t* ids = &Field<uint32_t>(classes, kClassIds);
        const uint32_t* end = ids + Field<uint32_t>(classes, kClassCount);
        return std::find(ids, end, *g_weaponItemClass.get()) != end;
    }

    std::vector<uint8_t*> Weapons() {
        std::vector<uint8_t*> weapons;
        if (!g_makeWeaponItemClass || !g_weaponItemClass) {
            return weapons;
        }
        g_makeWeaponItemClass();
        uint8_t* view = View();
        const uint8_t* inventory = view != nullptr ? Field<const uint8_t*>(view, kInventory) : nullptr;
        const uint8_t* list = inventory != nullptr ? Field<const uint8_t*>(inventory, kItems) : nullptr;
        for (uint32_t i = 0; list != nullptr && i < Field<uint32_t>(list, 4); i++) {
            uint8_t* item = Field<uint8_t**>(list, 0)[i];
            uint8_t* weapon = item != nullptr && IsWeapon(item) ? Field<ItemWeaponFn*>(item, 0)[kItemWeaponSlot](item) : nullptr;
            if (weapon != nullptr) {
                weapons.push_back(weapon);
            }
        }
        return weapons;
    }

    // The engine makes a gun anew from its pickup, and the pickup from the gun, so what is fitted is handed on.
    bool __fastcall PickDetour(uint8_t* pickup, void* unused, uint8_t* picker, uint32_t addOnly) {
        const bool players = picker != nullptr && Field<uint8_t*>(picker, kProxyEntity) == Player();
        const Fitting saved = players && Both() ? Saved(pickup) : Fitting{};
        if (saved == Fitting{}) {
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
        const Fitting saved = players ? Saved(weapon) : Fitting{};
        if (players) {
            // Off before its gun is gone; the next frame puts it on the gun that is then in hand.
            TakeOff();
            CarryTheirs(nullptr, nullptr, 0);
        }
        uint8_t* pickup = g_originalDrop(inventory, unused, weapon, flag);
        if (pickup != nullptr && saved != Fitting{}) {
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

    // The holographic sight or one of ours in its place, `side` the thermal one for this gun.
    void TickSight(uint8_t* weapon, uint8_t* gun, Module side, bool pressed) {
        Fitting saved = Saved(weapon);
        const bool thermal = Gear::Owns(side), night = Gear::Owns(Scope::SightOn(side, 2));
        Module sight = Scope::SightOn(side, saved[1]);
        const bool on = Gear::Owns(sight);
        if (pressed && (thermal || night)) {
            saved[1] = Scope::StepSight(on ? saved[1] : 0, thermal, night);
            Save(weapon, saved);
            Sound::Play(Sound::Cue::Fit, kLike[static_cast<size_t>(saved[1] != 0 ? Scope::SightOn(side, saved[1]) : sight)]);
            sight = Scope::SightOn(side, saved[1]);
        }
        sight = Gear::Owns(sight) ? sight : Module::None;
        const bool away = sight != Module::None;
        float at[3] = {};
        if ((!away && gun != g_replaced) || !Replace(gun, away, at) || !away) {
            TakeOff();
        } else {
            const Scope::Foot foot = FootOf(gun);
            const int wear = g_wears ? Scope::WearOf(LeftOf(weapon)) : 0;
            Put({sight, gun, {at[0], at[1] + foot.on, at[2]}}, wear, foot.kind);
            Scope::SetFitted(sight);
            Scope::SetWorn(wear);
        }
        g_prompt = !g_open || !(thermal || night) ? nullptr : away ? SightOf(sight).prompt : "4  Sight: red dot";
    }
}

bool NightVision::Scope::Install() {
    const FCSE_PluginAPI* api = FCSE::ApiPointer();
    if (!g_weaponInHand || !g_showPart || !InstallFrame() || !api->Listen("AimingOverhaul.Inspect", &OnInspect, nullptr)) {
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
    if (const Module sight = gun != nullptr ? SideOf(gun) : Module::None; sight != Module::None) {
        TickSight(weapon, gun, sight, pressed);
        CarryTheirs(weapon, gun, g_mount.gun == nullptr ? kTheirDot : 0);
        return;
    }
    Ocular ocular;
    const bool scoped = gun != nullptr && OnScope(weapon, gun, ocular);
    const bool owned = scoped && (nightVision || thermal);
    Fitting saved = owned ? Saved(weapon) : Fitting{};
    Module module = Fitted(saved[0], nightVision, thermal);
    if (owned && pressed) {
        module = Step(module, nightVision, thermal);
        saved[0] = static_cast<int32_t>(module);
        Save(weapon, saved);
        Sound::Play(Sound::Cue::Fit, kLike[static_cast<size_t>(module)]);
    }
    g_prompt = owned && g_open ? PromptFor(module) : nullptr;
    const float back = scoped ? FootOf(gun).back : 0.0f;
    const bool carried = CarryTheirs(weapon, gun, scoped ? kTheirScope : 0, back);
    if (back > 0.0f) {
        SetBack(gun, carried ? back : 0.0f, ocular);
    }
    if (owned) {
        Show(gun, module, ocular);
    } else {
        TakeOff();
    }
}

void NightVision::Scope::Unload() {
    g_open = false;
    g_prompt = nullptr;
    g_replaced = nullptr;
    g_mount = {};
    SetFitted(Module::None);
    ForgetModel();
}

const NightVision::Scope::Mount& NightVision::Scope::OnGun() { return g_mount; }

void NightVision::Scope::ShowControl(const Turning& worked) { ShowSwitches(g_mount, worked); }

NightVision::Screen::Lens NightVision::Scope::Lens() { return LastLens(); }

bool NightVision::Scope::NeedsHeat() { return IsSight(FittedNow()) || (FittedNow() == Module::Thermal && LastLens().radius > 0.0f); }

bool NightVision::Scope::Ready() { return g_on && Both() && ::Player() != nullptr && ModelsThere(); }

bool NightVision::Scope::Selecting() { return g_open; }

void NightVision::Scope::SetWears(bool on) { g_wears = on; }

const char* NightVision::Scope::Prompt() { return g_prompt; }
