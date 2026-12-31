// The goggles on the player's head, on fakes of the entity they are bound to: tests/run.sh.
#include "../src/worn.cpp"

#undef NDEBUG
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <cstring>

namespace {
    struct Slot {
        const char* archetype = nullptr;
        bool visible = false;
        uint32_t bone = 0;
        float place[3] = {};
        float ahead[3] = {};
        uint8_t entity[4] = {};
        bool loaded = false;
    };
    Slot g_slots[14];
    uint8_t g_playerEntity[4], g_pawn[0x20], g_data[0x600], g_graphic[0x40], g_model[0x40], g_helper[0x20], g_geometry[0x20];
    uint8_t* g_pawnNow = g_pawn;
    uint8_t* g_models[2] = {nullptr, g_model};
    size_t Index(const Attachment* attachment) {
        const Attachment* const all[] = {&g_band, &g_optic, &g_control[0], &g_own[0], &g_ownControl[0], &g_heldBand, &g_heldOptic, &g_control[1], &g_own[1], &g_ownControl[1], &g_control[2], &g_ownControl[2], &g_control[3], &g_ownControl[3]};
        return static_cast<size_t>(std::find(std::begin(all), std::end(all), attachment) - std::begin(all));
    }
    Slot& Of(const uint8_t* entity) {
        return *std::find_if(std::begin(g_slots), std::end(g_slots), [&](const Slot& slot) { return slot.entity == entity; });
    }
    bool g_near = true;
    // The player's camera, as his terminal has it; the engine's own functions stood in for by their addresses.
    uint8_t g_terminal[0x10], g_implementation[0x100], g_proxy[0x10], g_camera[0x120];
    uint8_t* __cdecl Terminal() { return g_terminal; }
    uint8_t* __fastcall Camera(void* cameras, void*) { return cameras == g_implementation + 0xB8 ? g_camera : nullptr; }
    void __fastcall Lock(void*) {}
    uint8_t* __fastcall Component(void*, void*, const uint32_t*) { return nullptr; }
    uintptr_t Resolve(FCSE_GameBuild, uint32_t at) {
        return at == 0x831870   ? reinterpret_cast<uintptr_t>(&Terminal)
               : at == 0x57C1B0 ? reinterpret_cast<uintptr_t>(&Camera)
               : at == 0x4DD4F0 ? reinterpret_cast<uintptr_t>(&Lock)
               : at == 0x4E2CC0 ? reinterpret_cast<uintptr_t>(&Component)
                                : 0;
    }
    void View(bool own) { Field<uint8_t>(g_data, Player::kEffectiveFlags) = own ? Player::kFirstPerson : 0; }
}

// The attachment, which tests/scope.cpp runs on the game's image, stood in for.
Attachment::Attachment() = default;
bool Attachment::Install() { return true; }
void Attachment::Forget() { g_slots[Index(this)] = {}; }
const uint8_t* Attachment::Binding() const { return nullptr; }
bool Attachment::Near(uint8_t*) { return g_near; }
uint8_t* Attachment::Entity() const { return g_slots[Index(this)].loaded ? g_slots[Index(this)].entity : nullptr; }
void Attachment::SetVisible(uint8_t* entity, bool visible) { Of(entity).visible = visible; }
void Attachment::DrawAs(uint8_t*, uint8_t* entity) { Of(entity).visible = true; }
uint8_t* Attachment::Show(uint8_t* parent, const char* archetype, uint32_t bone, const float (&matrix)[16], bool onGun) {
    assert(!onGun);
    Slot& slot = g_slots[Index(this)];
    if (parent == nullptr || archetype == nullptr) {
        slot = {};
        return nullptr;
    }
    assert(bone == (Index(this) < 3 || Index(this) == 7 || Index(this) == 10 || Index(this) == 12 ? FCSE::Crc32("Head") : FCSE::Crc32("Camera")));
    slot.loaded = slot.archetype == archetype; // the frame after it is asked for
    slot.visible &= slot.loaded;
    slot.archetype = archetype;
    std::copy_n(matrix + 12, 3, slot.place);
    std::copy_n(matrix + 4, 3, slot.ahead);
    return Entity();
}

int main(int, char** arguments) {
    static FCSE_PluginAPI api = {};
    api.apiVersion = FCSE_API_VERSION;
    api.Log = [](const char*) {};
    api.ResolveFrom = &Resolve;
    api.FindPattern = [](const char*, uint32_t*) -> uintptr_t { return 0; };
    assert(FCSE::Bind(&api));
    Field<void*>(g_terminal, 4) = g_implementation;
    Field<void*>(g_implementation, 8) = g_proxy;
    Field<void*>(g_proxy, 0x0C) = g_playerEntity;
    // The game's own camera hands on what the test's has, by its second base, 4 bytes in: fld [edi+104h], fstp [esi+28h].
    const auto* game = reinterpret_cast<const uint8_t*>(LoadLibraryExA(arguments[1], nullptr, DONT_RESOLVE_DLL_REFERENCES));
    const uint8_t handsOn[] = {0xD9, 0x87, static_cast<uint8_t>(kFieldOfView - 4), 0x01, 0, 0, 0xD9, 0x5E, 0x28};
    assert(game != nullptr && kFieldOfView == 0x108 && std::memcmp(game + 0x694334, handsOn, sizeof(handsOn)) == 0);
    Field<void*>(g_pawn, Player::kData) = g_data;
    Field<void*>(g_data, Player::kGraphic) = g_graphic;
    Field<void*>(g_graphic, kModelList) = g_models;
    Field<uint32_t>(g_graphic, kModelCount) = 2;
    Field<void*>(g_model, kHelper) = g_helper;
    Controls controls;
    const auto update = [&](Device device, float lowered) {
        controls.wearing = device;
        controls.lowered = lowered;
        UpdateOn(g_playerEntity, g_pawnNow, controls);
    };

    // Looking through his own eyes nothing is made.
    View(true);
    update(Device::Gen1, 1.0f);
    assert(g_slots[0].archetype == nullptr);
    // Seen from outside, but not before his body is loaded.
    View(false);
    update(Device::Gen1, 1.0f);
    assert(g_slots[0].archetype == nullptr);
    Field<void*>(g_helper, kGeometry) = g_geometry;
    Field<uint32_t>(g_geometry, kPath) = FCSE::Crc32("graphics\\actors\\buddy_quarbani\\quarbani.xbg");
    update(Device::Gen1, 1.0f);
    update(Device::Gen1, 1.0f);
    assert(std::string(g_slots[0].archetype) == "NightVision.Worn_pnv57e_band" && g_slots[0].visible && g_slots[1].visible);
    const float quarbani = g_slots[0].place[1] * g_slots[0].place[1] + g_slots[0].place[0] * g_slots[0].place[0];
    assert(quarbani > 1e-5f); // his brow is not where the models have it
    // Raised, the housing has moved and the harness has not.
    const float was = g_slots[1].place[0], band = g_slots[0].place[0];
    update(Device::Gen1, 0.0f);
    assert(std::fabs(g_slots[1].place[0] - was) > 0.02f && g_slots[0].place[0] == band);
    // Through his own eyes again: hidden, not unmade. Then his body goes, and then they come off.
    View(true);
    update(Device::Gen1, 0.0f);
    assert(g_slots[0].loaded && !g_slots[0].visible && !g_slots[1].visible);
    g_pawnNow = nullptr;
    update(Device::Gen1, 0.0f);
    assert(g_slots[0].archetype == nullptr);
    g_pawnNow = g_pawn;
    View(false);
    update(Device::Fusion, 1.0f);
    assert(std::string(g_slots[1].archetype) == "NightVision.Worn_psq20_optic");
    // Its knob is on it, and goes round with his hand.
    update(Device::Fusion, 1.0f);
    assert(std::string(g_slots[2].archetype) == "NightVision.Worn_psq20_switch" && g_slots[2].visible && !g_slots[3].visible && Worn::Working() == 0.0f);
    const float still = g_slots[2].ahead[0];
    controls.across = 1.0f;
    controls.press = 0.5f;
    update(Device::Fusion, 1.0f);
    assert(std::fabs(g_slots[2].ahead[0] - still) > 0.1f && !g_slots[4].visible);
    // To himself it is there beside the picture, only while his hand is over at it.
    View(true);
    update(Device::Fusion, 1.0f);
    assert(!g_slots[2].visible && g_slots[3].visible && g_slots[4].visible && Worn::Working() == 1.0f);
    controls.across = 0.0f;
    update(Device::Fusion, 1.0f);
    assert(g_slots[3].loaded && !g_slots[3].visible && !g_slots[4].visible);
    controls.across = 1.0f;
    update(Device::Gen3, 1.0f);
    assert(std::string(g_slots[3].archetype) == "NightVision.Worn_pvs7_mount" && std::string(g_slots[4].archetype) == "NightVision.Worn_pvs7_switch");
    assert(Worn::Working() == 1.0f);
    // One knob is all there is on that. On the others the brightness has its own: on the same piece of housing, where both are seen, or not.
    assert(g_slots[7].archetype == nullptr && g_slots[8].archetype == nullptr && g_slots[9].archetype == nullptr);
    controls.across = 1.0f;
    for (const auto& [device, name, apart] : {std::tuple{Device::Fusion, "psq20", false}, std::tuple{Device::ThermalHigh, "thermal320", false}, std::tuple{Device::ThermalLow, "thermal160", true}}) {
        for (const int part : {kModes, kUp}) {
            controls.part = part;
            controls.press = 0.0f;
            update(device, 1.0f);
            update(device, 1.0f);
            const std::string start = std::string("NightVision.Worn_") + name;
            assert(g_slots[4].archetype == start + "_switch" && g_slots[9].archetype == start + "_dial" && g_slots[3].visible == (part == kModes || !apart));
            assert(g_slots[4].visible == (part == kModes || !apart) && g_slots[9].visible == (part == kUp || !apart));
            assert(apart ? g_slots[8].archetype == start + "_rest" && g_slots[8].visible == (part == kUp) : g_slots[8].archetype == nullptr);
        }
        // Worked, only the one the hand is at moves.
        const Slot was[] = {g_slots[4], g_slots[9]};
        controls.press = 0.5f;
        update(device, 1.0f);
        assert(std::equal(std::begin(was[0].place), std::end(was[0].place), g_slots[4].place) && std::equal(std::begin(was[0].ahead), std::end(was[0].ahead), g_slots[4].ahead));
        assert(!std::equal(std::begin(was[1].place), std::end(was[1].place), g_slots[9].place) || !std::equal(std::begin(was[1].ahead), std::end(was[1].ahead), g_slots[9].ahead));
    }
    // The Renegade has two keys for it, and to darken it the other goes in.
    controls.part = kDown;
    controls.press = 0.0f;
    update(Device::ThermalHigh, 1.0f);
    update(Device::ThermalHigh, 1.0f);
    assert(g_slots[11].archetype == std::string("NightVision.Worn_thermal320_dim") && g_slots[11].visible && g_slots[9].visible);
    const float dim = g_slots[11].place[0], bright = g_slots[9].place[0];
    controls.press = 0.5f;
    update(Device::ThermalHigh, 1.0f);
    assert(g_slots[11].place[0] != dim && g_slots[9].place[0] == bright);
    // And both thermals one for the mode before, which goes in alone, on the piece their other is on.
    for (const auto& [device, name] : {std::pair{Device::ThermalHigh, "NightVision.Worn_thermal320_prev"}, std::pair{Device::ThermalLow, "NightVision.Worn_thermal160_prev"}}) {
        controls.part = kBack;
        controls.press = 0.0f;
        update(device, 1.0f);
        update(device, 1.0f);
        assert(g_slots[13].archetype == std::string(name) && g_slots[13].visible && g_slots[4].visible && g_slots[3].visible);
        const float was[] = {g_slots[13].place[0], g_slots[13].place[2], g_slots[4].place[0], g_slots[4].place[2]};
        controls.press = 0.5f;
        update(device, 1.0f);
        assert((g_slots[13].place[0] != was[0] || g_slots[13].place[2] != was[1]) && g_slots[4].place[0] == was[2] && g_slots[4].place[2] == was[3]);
    }
    // The PSQ-20's housing is where it was, whichever of its two knobs he is at.
    controls.press = 0.0f;
    controls.part = kModes;
    update(Device::Fusion, 1.0f);
    update(Device::Fusion, 1.0f);
    const Slot mount = g_slots[3];
    controls.part = kUp;
    update(Device::Fusion, 1.0f);
    assert(std::equal(std::begin(mount.place), std::end(mount.place), g_slots[3].place, [](float a, float b) { return std::fabs(a - b) < 0.001f; }) &&
           std::equal(std::begin(mount.ahead), std::end(mount.ahead), g_slots[3].ahead));
    // At a mounted gun, with 92 degrees there and 100 on foot, on whatever screen.
    controls.part = kModes;
    assert(Worn::Wide() == 0.0f);
    g_near = false;
    Field<float>(g_camera, 0x70) = 1.7453f;
    Field<float>(g_camera, 0x108) = 1.6057f;
    update(Device::Fusion, 1.0f);
    assert(std::fabs(Worn::Wide() - 1.3495f) < 0.001f && g_slots[3].visible);
    // Another camera has something else there.
    Field<float>(g_camera, 0x108) = 40.0f;
    update(Device::Fusion, 1.0f);
    assert(Worn::Wide() == 0.0f);
    g_near = true;
    controls.across = controls.press = 0.0f;
    update(Device::Gen3, 1.0f);
    // Off to the bag: made as his hand sets out, seen in it on the way and no longer in the bag, where they are changed.
    controls.across = 0.0f;
    controls.down = true;
    controls.chosen = Device::Gen2;
    update(Device::Gen3, 1.0f);
    update(Device::Gen3, 1.0f);
    assert(g_slots[5].loaded && g_slots[6].loaded && !g_slots[5].visible && !g_slots[6].visible);
    const float above = g_slots[6].place[2];
    controls.stow = 0.8f;
    update(Device::Gen3, 0.0f);
    assert(std::string(g_slots[6].archetype) == "NightVision.Worn_pvs7_optic" && g_slots[5].visible && g_slots[6].visible && g_slots[6].place[2] < above - 0.2f);
    controls.stow = 1.2f;
    update(Device::Gen2, 0.0f);
    assert(std::string(g_slots[6].archetype) == "NightVision.Worn_pvs5_optic" && !g_slots[5].visible && !g_slots[6].visible);
    controls.stow = 0.4f;
    update(Device::Gen2, 0.0f);
    assert(std::string(g_slots[6].archetype) == "NightVision.Worn_pvs5_optic" && g_slots[5].visible && g_slots[6].visible);
    // Others see the very same on him: from his head, and gone in the bag.
    View(false);
    controls.stow = 0.0f;
    update(Device::Gen2, 0.0f);
    update(Device::Gen2, 0.0f);
    const float onHead = g_slots[0].place[0];
    assert(g_slots[0].visible && g_slots[1].visible && g_slots[5].archetype == nullptr);
    controls.stow = 0.9f;
    update(Device::Gen2, 0.0f);
    assert(g_slots[0].visible && g_slots[1].visible && g_slots[0].place[0] < onHead - 0.3f); // the bone's own x runs up
    controls.stow = 1.1f;
    update(Device::Gen2, 0.0f);
    assert(!g_slots[0].visible && !g_slots[1].visible);
    controls.stow = 0.0f;
    controls.wearing = Device::Gen2;
    View(true);
    update(Device::Gen2, 1.0f);
    assert(g_slots[5].archetype == nullptr && g_slots[6].archetype == nullptr);
    update(kNone, 0.0f);
    assert(g_slots[0].archetype == nullptr && g_slots[1].archetype == nullptr);
    std::puts("worn: ok");
}
