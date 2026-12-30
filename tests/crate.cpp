// The crate in the armoury, on fakes of the entities it is made of: tests/run.sh.
#include "../src/crate.cpp"

#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <map>
#include <string>

namespace {
    struct Made {
        std::string archetype;
        Vec place;
        float turn; // degrees
    };
    std::map<const Attachment*, Made> g_made;
    int g_removed = 0, g_forgotten = 0;
    const char* g_world = "world1";
    uint8_t g_player[0x100] = {};

    const uint8_t* __cdecl Descriptor() { return g_player; }
    const char* __fastcall WorldName(const uint8_t*) { return g_world; }
    void Go(const Vec& at) { Field<Vec>(g_player, 0x60) = at; }
    float Turn(float degrees) { return std::remainder(degrees, 360.0f); }
}

// The attachment, which tests/scope.cpp runs on the game's image, stood in for.
Attachment::Attachment() = default;
bool Attachment::Install() { return true; }
void Attachment::Forget() { g_forgotten += static_cast<int>(g_made.erase(this)); }
uint8_t* Attachment::Put(const char* archetype, const float (&matrix)[16]) {
    if (archetype == nullptr) {
        g_removed += static_cast<int>(g_made.erase(this));
        return nullptr;
    }
    g_made[this] = {archetype, {matrix[12], matrix[13], matrix[14]}, std::atan2(matrix[1], matrix[0]) * 180.0f / 3.14159265f};
    return g_player;
}

int main() {
    FCSE_PluginAPI api = {};
    api.apiVersion = FCSE_API_VERSION;
    api.Log = [](const char* line) { std::printf("  log: %s\n", line); };
    api.FindPattern = [](const char*, uint32_t*) -> uintptr_t { return 0; }; // none is looked for
    api.ResolveFrom = [](FCSE_GameBuild, uint32_t rva) {
        assert(rva == 0x2A1480 || rva == 0x2A28C0);
        return rva == 0x2A1480 ? reinterpret_cast<uintptr_t>(&Descriptor) : reinterpret_cast<uintptr_t>(&WorldName);
    };
    assert(FCSE::Bind(&api) && Crate::Install());
    const uint32_t gen3 = Bit(Device::Gen3), fusion = Bit(Device::Fusion);
    // Every armoury has it on its own floor, beside the crate the game itself puts there and clear of that.
    for (const Room& room : kRooms) {
        g_world = room.world == '1' ? "world1" : "world2";
        Go({room.place.x + 50.0f, room.place.y, room.place.z});
        Crate::Update(g_player, 0);
        assert(g_made.empty());
        Crate::Update(g_player, 0x7F);
        assert(g_made.size() == 8);
        const Made& crate = g_made.at(&g_crate);
        assert(crate.archetype == "NightVision.Crate" && std::fabs(crate.place.z - room.place.z + 0.96f) < 0.001f);
        const float turn = Radians(room.turn);
        const Vec theirs = Beside(room.place, turn, {3.62f, 6.28f, -0.96f});
        assert(Distance(crate.place, theirs) > 3.0f && Distance(crate.place, theirs) < 5.0f);
        assert(std::fabs(Turn(crate.turn - room.turn - 180.0f)) < 0.01f);
        for (const Attachment& pair : g_pairs) {
            const Made& made = g_made.at(&pair);
            // On the straw, inside the boards.
            const float dx = made.place.x - crate.place.x, dy = made.place.y - crate.place.y, c = std::cos(turn), s = std::sin(turn);
            assert(std::fabs(c * dx + s * dy) < 0.55f && std::fabs(c * dy - s * dx) < 0.2f && std::fabs(made.place.z - crate.place.z - 0.68f) < 0.001f);
            for (const Attachment& other : g_pairs) {
                assert(&other == &pair || Distance(made.place, g_made.at(&other).place) > 0.3f);
            }
        }
        // The other world has nothing there.
        Crate::Unload();
        assert(g_made.empty());
        g_world = room.world == '1' ? "world2" : "world1";
        Crate::Update(g_player, 0x7F);
        assert(g_made.empty());
    }

    // One picked up is let go of, not taken away again; the crate stays, empty, until the player is well gone.
    g_world = "world1";
    const Vec home = kRooms[0].place;
    Go(home);
    g_removed = g_forgotten = 0;
    Crate::Update(g_player, gen3 | fusion);
    assert(g_made.size() == 3 && g_made.at(&g_pairs[6]).archetype == "OA_MissionPickups.MissionPickups.NightVision_psq20_bought");
    Crate::Update(g_player, fusion);
    assert(g_made.size() == 2 && g_forgotten == 1 && g_removed == 0);
    Crate::Update(g_player, 0);
    Go({home.x + 70.0f, home.y, home.z});
    Crate::Update(g_player, 0);
    assert(g_made.size() == 1 && g_forgotten == 2 && g_removed == 0);
    Go({home.x + 95.0f, home.y, home.z});
    Crate::Update(g_player, 0);
    assert(g_made.empty() && g_removed == 1);
    Go(home);
    Crate::Update(g_player, 0);
    assert(g_made.empty());
    // Bought while he stands there.
    Crate::Update(g_player, gen3);
    assert(g_made.size() == 2);
    Crate::Update(nullptr, 0);
    assert(g_made.size() == 2);
    std::puts("crate: ok");
}
