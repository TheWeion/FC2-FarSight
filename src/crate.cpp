// All ten armouries are one room, set down at ten places with the same things in it, so one spot on its floor does for all.
// Neither the crate nor what lies in it is ever saved: what waits is in the ledger, and they are made again from that.
#include "crate.h"

#include "attachment.h"
#include "engine.h"

#include <cmath>
#include <cstring>
#include <iterator>

namespace {
    using namespace NightVision;

    // CWorldDescriptor's instance, made on first use, and CWorldDescriptorImpl::GetName: "world1" or "world2".
    FCSE::Relocation<const uint8_t*(__cdecl*)()> g_descriptor{FCSE::Uplay(0x002A1480)};
    FCSE::Relocation<const char*(__fastcall*)(const uint8_t*)> g_worldName{FCSE::Uplay(0x002A28C0)};
    constexpr ptrdiff_t kPlace = 0x60;

    struct Vec {
        float x, y, z;
    };
    // An armoury: its world's number, and the place and turn in degrees of the AK-47 on its wall, which the rest goes by.
    struct Room {
        char world;
        Vec place;
        float turn;
    };
    constexpr Room kRooms[] = {
        {'1', {1282.10f, 3105.80f, 29.71f}, 94.0f},
        {'1', {2974.54f, 3838.15f, 21.61f}, -154.0f},
        {'1', {2633.14f, 2105.43f, 19.37f}, -178.0f},
        {'1', {3687.86f, 2127.16f, 56.48f}, -59.0f},
        {'1', {1247.97f, 1249.98f, 21.86f}, 145.0f},
        {'2', {1190.50f, 3842.73f, 21.40f}, 178.0f},
        {'2', {3299.57f, 3719.97f, 32.50f}, -11.0f},
        {'2', {2927.43f, 2803.02f, 21.56f}, -16.0f},
        {'2', {1248.21f, 1760.12f, 45.61f}, 133.0f},
        {'2', {3308.23f, 1540.58f, 19.54f}, 82.0f}};
    // From that rifle: the floor between the door and the crate of the game's own extra weapons, turned to the room.
    constexpr Vec kSpot = {3.7f, 2.2f, -0.96f};
    constexpr float kFacing = 180.0f;
    // In the crate, by Device: two rows on the straw.
    constexpr float kColumn = 0.33f, kRow = 0.165f, kStraw = 0.68f;
    // Made well before the door is in sight, and left standing, empty or not, until the player is gone.
    constexpr float kComes = 60.0f, kGoes = 80.0f;

    constexpr const char* kCrate = "NightVision.Crate";
    // By Device: the archetypes tools/make_layer.py writes.
    constexpr const char* kPairs[] = {
        "OA_MissionPickups.MissionPickups.NightVision_pnv57e_bought",     "OA_MissionPickups.MissionPickups.NightVision_pvs5_bought",
        "OA_MissionPickups.MissionPickups.NightVision_pvs7_bought",       "OA_MissionPickups.MissionPickups.NightVision_pvs15_bought",
        "OA_MissionPickups.MissionPickups.NightVision_thermal160_bought", "OA_MissionPickups.MissionPickups.NightVision_thermal320_bought",
        "OA_MissionPickups.MissionPickups.NightVision_psq20_bought"};
    static_assert(std::size(kPairs) == kDevices);

    bool g_ready = false;
    const Room* g_room = nullptr;
    uint32_t g_laid = 0;
    Attachment g_crate;
    Attachment g_pairs[kDevices];

    float Radians(float degrees) { return degrees * 3.14159265f / 180.0f; }

    Vec Beside(const Vec& at, float turn, const Vec& by) {
        const float c = std::cos(turn), s = std::sin(turn);
        return {at.x + c * by.x - s * by.y, at.y + s * by.x + c * by.y, at.z + by.z};
    }

    void Put(Attachment& thing, const char* archetype, const Vec& at, float turn) {
        const float c = std::cos(turn), s = std::sin(turn);
        thing.Put(archetype, {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, at.x, at.y, at.z, 1});
    }

    Vec Spot(const Room& room) { return Beside(room.place, Radians(room.turn), kSpot); }

    float Distance(const Vec& a, const Vec& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

    const Room* RoomNear(const Vec& player) {
        const uint8_t* descriptor = g_descriptor();
        const char* world = descriptor != nullptr ? g_worldName(descriptor) : nullptr;
        for (const Room& room : kRooms) {
            const char name[] = {'w', 'o', 'r', 'l', 'd', room.world, '\0'};
            if (Distance(player, Spot(room)) < kComes && world != nullptr && std::strcmp(world, name) == 0) {
                return &room;
            }
        }
        return nullptr;
    }

    void Clear() {
        g_crate.Put(nullptr, {});
        for (Attachment& pair : g_pairs) {
            pair.Put(nullptr, {});
        }
        g_room = nullptr;
        g_laid = 0;
    }
}

bool NightVision::Crate::Install() {
    g_ready = g_descriptor && g_worldName && Attachment::Install();
    if (!g_ready) {
        FCSE::Logf("crate: nothing can be put in the armoury in this build, so what is bought is handed over at once");
    }
    return g_ready;
}

void NightVision::Crate::Update(const uint8_t* player, uint32_t waiting) {
    if (!g_ready || player == nullptr) {
        return;
    }
    const Vec at = Field<Vec>(player, kPlace);
    if (g_room != nullptr && Distance(at, Spot(*g_room)) > kGoes) {
        Clear();
    }
    if (g_room == nullptr && waiting != 0) {
        g_room = RoomNear(at);
        if (g_room != nullptr) {
            const Vec spot = Spot(*g_room);
            FCSE::Logf("crate: bought goggles wait in the armoury at %.1f, %.1f, %.1f", static_cast<double>(spot.x),
                       static_cast<double>(spot.y), static_cast<double>(spot.z));
        }
    }
    if (g_room == nullptr) {
        return;
    }
    const float turn = Radians(g_room->turn + kFacing);
    const Vec spot = Spot(*g_room);
    Put(g_crate, kCrate, spot, turn);
    for (size_t i = 0; i < kDevices; i++) {
        const uint32_t bit = 1u << i;
        if ((waiting & bit) != 0) {
            const float column = static_cast<float>(i % 4) - 1.5f, row = i < 4 ? -1.0f : 1.0f;
            Put(g_pairs[i], kPairs[i], Beside(spot, turn, {column * kColumn, row * kRow, kStraw}), turn);
        } else if ((g_laid & bit) != 0) {
            // Picked up, and the game takes away what is picked up.
            g_pairs[i].Forget();
        }
    }
    g_laid = waiting;
}

void NightVision::Crate::Unload() {
    g_crate.Forget();
    for (Attachment& pair : g_pairs) {
        pair.Forget();
    }
    g_room = nullptr;
    g_laid = 0;
}
