// The goggles on the player's head, on fakes of the entity they are bound to: tests/run.sh.
#include "../src/worn.cpp"

#undef NDEBUG
#include <cassert>
#include <cstdio>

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
    Slot g_slots[7];
    uint8_t g_playerEntity[4], g_pawn[0x20], g_data[0x600], g_graphic[0x40], g_model[0x40], g_helper[0x20], g_geometry[0x20];
    uint8_t* g_pawnNow = g_pawn;
    uint8_t* g_models[2] = {nullptr, g_model};
    size_t Index(const Attachment* attachment) {
        const Attachment* const all[] = {&g_band, &g_optic, &g_control, &g_own, &g_ownControl, &g_heldBand, &g_heldOptic};
        return static_cast<size_t>(std::find(std::begin(all), std::end(all), attachment) - std::begin(all));
    }
    Slot& Of(const uint8_t* entity) {
        return *std::find_if(std::begin(g_slots), std::end(g_slots), [&](const Slot& slot) { return slot.entity == entity; });
    }
    void View(bool own) { Field<uint8_t>(g_data, Player::kEffectiveFlags) = own ? Player::kFirstPerson : 0; }
}

// The attachment, which tests/scope.cpp runs on the game's image, stood in for.
Attachment::Attachment() = default;
bool Attachment::Install() { return true; }
void Attachment::Forget() { g_slots[Index(this)] = {}; }
const uint8_t* Attachment::Binding() const { return nullptr; }
uint8_t* Attachment::Entity() const { return g_slots[Index(this)].loaded ? g_slots[Index(this)].entity : nullptr; }
void Attachment::SetVisible(uint8_t* entity, bool visible) { Of(entity).visible = visible; }
void Attachment::DrawAs(uint8_t*, uint8_t* entity) { Of(entity).visible = true; }
uint8_t* Attachment::Show(uint8_t* parent, const char* archetype, uint32_t bone, const float (&matrix)[16]) {
    Slot& slot = g_slots[Index(this)];
    if (parent == nullptr || archetype == nullptr) {
        slot = {};
        return nullptr;
    }
    assert(bone == (Index(this) < 3 ? FCSE::Crc32("Head") : FCSE::Crc32("Camera")));
    slot.loaded = slot.archetype == archetype; // the frame after it is asked for
    slot.visible &= slot.loaded;
    slot.archetype = archetype;
    std::copy_n(matrix + 12, 3, slot.place);
    std::copy_n(matrix + 4, 3, slot.ahead);
    return Entity();
}

int main() {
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
