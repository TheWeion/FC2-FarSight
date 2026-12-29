// The goggles on the player's head, on fakes of the entity they are bound to: tests/run.sh.
#include "../src/worn.cpp"

#undef NDEBUG
#include <cassert>
#include <cstdio>

namespace {
    struct Slot {
        const char* archetype = nullptr;
        bool visible = false;
        float place[3] = {};
        uint8_t entity[4] = {};
        bool loaded = false;
    };
    Slot g_slots[2];
    uint8_t g_playerEntity[4], g_pawn[0x20], g_data[0x600], g_graphic[0x40], g_model[0x40], g_helper[0x20], g_geometry[0x20];
    uint8_t* g_pawnNow = g_pawn;
    uint8_t* g_models[2] = {nullptr, g_model};
    size_t Index(const Attachment* attachment) { return attachment == &g_optic; }
    void View(bool own) { Field<uint8_t>(g_data, Player::kEffectiveFlags) = own ? Player::kFirstPerson : 0; }
}

// The attachment, which tests/scope.cpp runs on the game's image, stood in for.
Attachment::Attachment() = default;
bool Attachment::Install() { return true; }
void Attachment::Forget() { g_slots[Index(this)] = {}; }
uint8_t* Attachment::Entity() const { return g_slots[Index(this)].loaded ? g_slots[Index(this)].entity : nullptr; }
void Attachment::SetVisible(uint8_t* entity, bool visible) { g_slots[entity == g_slots[1].entity].visible = visible; }
uint8_t* Attachment::Show(uint8_t* parent, const char* archetype, uint32_t bone, const float (&matrix)[16]) {
    Slot& slot = g_slots[Index(this)];
    if (parent == nullptr || archetype == nullptr) {
        slot = {};
        return nullptr;
    }
    assert(bone == FCSE::Crc32("Head"));
    slot.loaded = slot.archetype == archetype; // the frame after it is asked for
    slot.archetype = archetype;
    std::copy_n(matrix + 12, 3, slot.place);
    return Entity();
}

int main() {
    Field<void*>(g_pawn, Player::kData) = g_data;
    Field<void*>(g_data, Player::kGraphic) = g_graphic;
    Field<void*>(g_graphic, kModelList) = g_models;
    Field<uint32_t>(g_graphic, kModelCount) = 2;
    Field<void*>(g_model, kHelper) = g_helper;
    const auto update = [&](Device device, float lowered) { UpdateOn(g_playerEntity, g_pawnNow, device, lowered); };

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
    update(kNone, 0.0f);
    assert(g_slots[0].archetype == nullptr && g_slots[1].archetype == nullptr);
    std::puts("worn: ok");
}
