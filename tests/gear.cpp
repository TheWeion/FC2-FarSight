// The settling of what is carried, in every order the game and Inventory Overhaul can do it; and under wine,
// gear.exe <Dunia.dll>, gear.cpp on the game's real image with the engine's functions faked. tests/run.sh
#include "ledger.h"

#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <random>
#include <set>

using namespace NightVision;

namespace {
    // A game, with everything a save holds in it.
    struct Game final : Ledger::World {
        struct Saved {
            std::set<Device> wallet;
            std::array<int, kDevices> ground{};
            std::string ledger, items;
        } now;
        bool canPlace = true, canUnbuy = true, keeps = false;

        bool Bought(Device device) override { return now.wallet.count(device) != 0; }
        bool Unbuy(Device device) override { return canUnbuy && (now.wallet.erase(device), true); }
        bool Place(Device device) override {
            now.ground[static_cast<size_t>(device)] += canPlace;
            return canPlace;
        }
        bool Keeps() override { return keeps; }

        // As gear.cpp does it: everything is read from the save's own text and written back.
        template <class Fn>
        bool Settle(Fn&& change) {
            Ledger ledger = Ledger::Parse(now.ledger);
            const bool done = change(ledger);
            ledger.Settle(now.items, *this);
            now.ledger = ledger.Text();
            return done;
        }
        void Tick() {
            Settle([](Ledger&) { return true; });
        }
        bool Drop(Device device) {
            return Settle([&](Ledger& ledger) { return ledger.Drop(device, *this); });
        }
        void PickUp(Device device) {
            now.ground[static_cast<size_t>(device)]--;
            Settle([&](Ledger& ledger) { return ledger.Take(device), true; });
        }
        void Collect(Device device) {
            Settle([&](Ledger& ledger) { return ledger.Collect(device), true; });
        }
        bool Waits(Device device) const { return (Ledger::Parse(now.ledger).Waiting() & Bit(device)) != 0; }
        int Carried(Device device) const { return Ledger::Parse(now.ledger).pairs[static_cast<size_t>(device)].carried; }
        int Row(Device device) const { return Items::Count(now.items, SpecOf(device).item); }
        // Inventory Overhaul's X, and its Give.
        void Row(Device device, int step) { Items::Set(now.items, SpecOf(device).item, Row(device) + step); }
    };

    void Text() {
        std::string text = "gun weapons.Primary.AK47 0.5 30\nitem Oil_can 2 0\nitem NightVision.PVS-7 1 77\nitem x 1";
        assert(Items::Count(text, "NightVision.PVS-7") == 1 && Items::Count(text, "NightVision.PVS") == 0);
        Items::Set(text, "NightVision.PVS-7", 2);
        assert(text == "gun weapons.Primary.AK47 0.5 30\nitem Oil_can 2 0\nitem NightVision.PVS-7 2 0\nitem x 1\n");
        Items::Set(text, "NightVision.PVS-7", 0);
        assert(text == "gun weapons.Primary.AK47 0.5 30\nitem Oil_can 2 0\nitem x 1\n");
        assert(Items::Count("item NightVision.PVS-7 -3 0\nitem NightVision.PVS-7", "NightVision.PVS-7") == 0);
        // One too long for Inventory Overhaul to read back is not made longer.
        std::string full = "item " + std::string(Items::kMost - 10, 'a') + " 1\n";
        const std::string was = full;
        Items::Set(full, "NightVision.PVS-7", 1);
        assert(full == was);
        assert(Ledger::Parse("") == Ledger() && Ledger::Parse(Ledger().Text()) == Ledger());
    }

    void Story() {
        const Device pvs7 = Device::Gen3;
        Game game;
        game.now.wallet = {pvs7};
        game.Tick();
        game.Tick();
        assert(game.Carried(pvs7) == 1 && game.Row(pvs7) == 1 && game.Bought(pvs7));
        // Dropped with our key: on the ground, off the list, on sale again.
        assert(game.Drop(pvs7) && !game.Drop(pvs7));
        assert(game.Carried(pvs7) == 0 && game.Row(pvs7) == 0 && !game.Bought(pvs7) && game.now.ground[2] == 1);
        // Another bought, then the first picked up: two, and the shop's record goes with the last.
        game.now.wallet = {pvs7};
        game.Tick();
        game.PickUp(pvs7);
        assert(game.Carried(pvs7) == 2 && game.Row(pvs7) == 2);
        game.Row(pvs7, -1);
        game.Tick();
        assert(game.Carried(pvs7) == 1 && game.Bought(pvs7) && game.now.ground[2] == 1);
        // Both mods drop it in one frame: one pair, one on the ground.
        game.Row(pvs7, -1);
        assert(game.Drop(pvs7));
        assert(game.Carried(pvs7) == 0 && game.now.ground[2] == 2 && !game.Bought(pvs7));
        // Nowhere to put it: Inventory Overhaul's row comes back.
        game.PickUp(pvs7);
        game.canPlace = false;
        game.Row(pvs7, -1);
        game.Tick();
        assert(game.Carried(pvs7) == 1 && game.Row(pvs7) == 1 && !game.Drop(pvs7));
        // The shop's record will not go: not credited again, and gone as soon as it can be.
        game = {};
        game.now.wallet = {pvs7};
        game.Tick();
        game.canUnbuy = false;
        assert(game.Drop(pvs7));
        game.Tick();
        assert(game.Carried(pvs7) == 0 && game.Bought(pvs7));
        game.canUnbuy = true;
        game.Tick();
        assert(game.Carried(pvs7) == 0 && !game.Bought(pvs7));
        // A save from before the mod, with a wallet and Items of its own, and one loading piece by piece: the
        // ledger back before the wallet credits nothing and forgets nothing.
        game = {};
        game.now.items = "item Oil_can 1 0\n";
        game.Tick();
        assert(game.now.items == "item Oil_can 1 0\n");
        game.now.wallet = {pvs7};
        game.Tick();
        game.now.wallet = {};
        game.Tick();
        game.now.wallet = {pvs7};
        game.Tick();
        assert(game.Carried(pvs7) == 1);
    }

    // Bought and left in the armoury until it is picked up.
    void Armoury() {
        const Device pvs7 = Device::Gen3;
        Game game;
        game.keeps = true;
        game.now.wallet = {pvs7};
        game.Tick();
        game.Tick();
        assert(game.Waits(pvs7) && game.Carried(pvs7) == 0 && game.Row(pvs7) == 0 && game.Bought(pvs7) && !game.Drop(pvs7));
        // Once, however often it is touched; a save from before it was picked up has it waiting again.
        const Game::Saved save = game.now;
        game.Collect(pvs7);
        game.Collect(pvs7);
        assert(!game.Waits(pvs7) && game.Carried(pvs7) == 1 && game.Row(pvs7) == 1);
        game.now = save;
        game.Tick();
        assert(game.Waits(pvs7) && game.Carried(pvs7) == 0);
        // Another off the ground meanwhile: dropping that one does not put the waiting one on sale again.
        game.now.ground[2] = 1;
        game.PickUp(pvs7);
        assert(game.Drop(pvs7) && game.Bought(pvs7) && game.Waits(pvs7));
        game.Collect(pvs7);
        assert(game.Drop(pvs7) && !game.Bought(pvs7) && !game.Waits(pvs7));
        // One from a ledger of the last version was handed over already.
        game = {};
        game.keeps = true;
        game.now.wallet = {Device::Gen1};
        game.now.ledger = "1 1 1 ";
        game.now.items = "item NightVision.PNV-57E 1 0\n";
        game.Tick();
        assert(!game.Waits(Device::Gen1) && game.Carried(Device::Gen1) == Items::Count(game.now.items, SpecOf(Device::Gen1).item));
        // Where nothing can be kept, what waits is handed over.
        game = {};
        game.keeps = true;
        game.now.wallet = {pvs7};
        game.Tick();
        game.keeps = false;
        game.Tick();
        assert(!game.Waits(pvs7) && game.Carried(pvs7) == 1);
    }

    // Any order at all: every pair paid for is carried, on the ground or waiting, and the lists agree.
    void Orders() {
        std::mt19937 random(7);
        for (int run = 0; run < 3000; run++) {
            Game game;
            const bool overhaul = run % 2 == 0;
            game.keeps = run % 4 < 2;
            std::array<int, kDevices> paid{}, savedPaid{};
            Game::Saved save = game.now;
            for (int step = 0; step < 60; step++) {
                const Device device = static_cast<Device>(random() % kDevices);
                const size_t at = static_cast<size_t>(device);
                game.canPlace = random() % 4 != 0;
                switch (random() % 9) {
                case 0:
                case 1:
                    // The shop sells nothing it has on record.
                    paid[at] += game.now.wallet.insert(device).second;
                    break;
                case 2: game.Drop(device); break;
                case 3:
                    if (game.now.ground[at] > 0) {
                        game.PickUp(device);
                    }
                    break;
                case 4:
                    if (overhaul && game.Row(device) > 0) {
                        game.Row(device, -1);
                    }
                    break;
                case 5:
                    save = game.now;
                    savedPaid = paid;
                    break;
                case 6:
                    game.now = save;
                    paid = savedPaid;
                    break;
                case 7:
                    if (game.Waits(device)) {
                        game.Collect(device);
                    }
                    break;
                default: break;
                }
                if (random() % 2 == 0) {
                    game.Tick();
                }
            }
            game.canPlace = true;
            game.Tick();
            for (size_t i = 0; i < kDevices; i++) {
                const Device device = static_cast<Device>(i);
                assert(game.Carried(device) + game.now.ground[i] + game.Waits(device) == paid[i]);
                assert(game.Row(device) == game.Carried(device));
                assert(game.Carried(device) > 0 || game.Waits(device) || !game.Bought(device));
            }
        }
    }
}

namespace {
    void TestLedger() {
        Text();
        Story();
        Armoury();
        Orders();
        std::puts("gear: ok");
    }
}

#ifndef _WIN32
int main() { TestLedger(); }
#else
#include "engine.h"
#include "gear.h"

#include <windows.h>

#include <cmath>
#include <cstring>
#include <map>

namespace {
    uint8_t* g_base = nullptr;
    std::map<uint32_t, void*> g_originals;
    int g_writes = 0;

    void Jump(void* at, void* to) {
        auto* from = static_cast<uint8_t*>(at);
        DWORD was;
        VirtualProtect(from, 5, PAGE_EXECUTE_READWRITE, &was);
        from[0] = 0xE9;
        const int32_t offset = static_cast<int32_t>(static_cast<uint8_t*>(to) - from - 5);
        std::memcpy(from + 1, &offset, 4);
    }
    // Only at a function's entry: what is before it is padding or the end of the last one.
    void AtEntry(uint32_t rva) {
        const uint8_t before = g_base[rva - 1];
        assert(rva % 16 == 0 && (before == 0xCC || before == 0x90 || before == 0xC3 || g_base[rva - 3] == 0xC2));
    }
    template <class Fn>
    void Fake(uint32_t rva, Fn* fn) {
        AtEntry(rva);
        Jump(g_base + rva, reinterpret_cast<void*>(fn));
    }
    uintptr_t ResolveFrom(FCSE_GameBuild, uint32_t rva) { return reinterpret_cast<uintptr_t>(g_base + rva); }
    bool HookFn(void* target, void* detour, void** original) {
        const uint32_t rva = static_cast<uint32_t>(static_cast<uint8_t*>(target) - g_base);
        AtEntry(rva);
        *original = g_originals.at(rva);
        Jump(target, detour);
        return true;
    }
    void LogFn(const char* line) { std::printf("  log: %s\n", line); }

    struct Thing {
        alignas(16) uint8_t entity[0x100] = {};
        uint8_t proxy[0x10] = {};
        uint8_t component[0x10] = {};
        std::map<std::string, std::string> values;
        Thing() {
            Field<int32_t>(proxy, 8) = 2;
            Field<void*>(proxy, 0xC) = entity;
            Field<void*>(component, 8) = proxy;
        }
    };
    Thing g_player, g_someone, g_pickup;
    Thing& Of(void* entity) {
        for (Thing* thing : {&g_player, &g_someone, &g_pickup}) {
            if (thing->entity == entity) {
                return *thing;
            }
        }
        assert(false);
        return g_player;
    }
    void* EntityOf(void* component) { return Field<void*>(Field<void*>(component, 8), 0xC); }
    bool GetIntFn(void* entity, const char* key, int32_t* value) {
        const auto found = Of(entity).values.find(key);
        return found != Of(entity).values.end() && (*value = std::stoi(found->second), true);
    }
    bool GetStringFn(void* entity, const char* key, char* buffer, size_t capacity) {
        const auto found = Of(entity).values.find(key);
        return found != Of(entity).values.end() && (std::snprintf(buffer, capacity, "%s", found->second.c_str()), true);
    }
    bool SetIntFn(void* entity, const char* key, int32_t value) {
        g_writes++;
        Of(entity).values[key] = std::to_string(value);
        return true;
    }
    bool SetStringFn(void* entity, const char* key, const char* value) {
        g_writes++;
        Of(entity).values[key] = value;
        return true;
    }

    // The engine's std::string, short ones only, as the wallet holds them.
    struct Name {
        void* allocator;
        char text[16];
        uint32_t length, capacity;
    };
    Name g_names[8] = {};
    uint8_t g_terminal[0x10], g_implementation[0x10], g_wallet[0x20], g_pawn[0x10], g_classes[0x20], g_monitor[0x20], g_system[4], g_physics[4];
    bool g_hasWallet = true, g_driving = false, g_wall = false, g_archetype = true;
    std::string g_spawned;
    float g_place[3], g_yaw;
    int g_freed = 0, g_destroyed = 0, g_picks = 0;

    // Room at the wallet's end, and a name made there of another: a long one's text is elsewhere, as the engine has it.
    Name* __fastcall FakeAddNames(void* array, void*, Name* end, uint32_t count) {
        uint32_t& size = Field<uint32_t>(g_wallet, 0x18);
        assert(array == g_wallet + 0x14 && end == g_names + size && count == 1);
        size++;
        return end;
    }
    Name* __fastcall FakeCopyName(Name* to, void*, const Name* from) {
        assert(from->capacity >= 16);
        const char* text = Field<const char*>(from, 4);
        *to = {nullptr, {}, from->length, from->length < 16 ? 15 : from->length};
        if (from->length < 16) {
            std::memcpy(to->text, text, from->length);
        } else {
            Field<const char*>(to, 4) = text;
        }
        return to;
    }

    void Buy(const char* name) {
        uint32_t& count = Field<uint32_t>(g_wallet, 0x18);
        Name& bought = g_names[count++];
        bought = {nullptr, {}, static_cast<uint32_t>(std::strlen(name)), 15};
        std::strcpy(bought.text, name);
    }
    int InWallet(const char* name) {
        int found = 0;
        for (uint32_t i = 0; i < Field<uint32_t>(g_wallet, 0x18); i++) {
            const Name& one = g_names[i];
            found += std::string_view(one.capacity < 16 ? one.text : Field<const char*>(&one, 4), one.length) == name;
        }
        return found;
    }
    uint8_t* __cdecl FakeTerminal() { return g_terminal; }
    const uint8_t* __cdecl FakeClasses() { return g_classes; }
    void* __cdecl FakeVehicle(void* pawn) {
        assert(pawn == g_pawn);
        return g_driving ? g_pawn : nullptr;
    }
    void __fastcall FakeLock(void* entity) { Of(entity); }
    uint8_t* __fastcall FakeComponent(void* entity, void*, const uint32_t* type) {
        assert(entity == g_player.entity);
        if (*type == 0xCAFE) {
            return g_pawn;
        }
        if (*type == 0xF00D) {
            return g_monitor;
        }
        assert(*type == FCSE::Crc32("CEconomyComponent"));
        return g_hasWallet ? g_wallet : nullptr;
    }
    uint8_t g_monitorKind[0x20] = {};
    const uint8_t* __cdecl FakeMonitorKind() { return g_monitorKind; }
    // Counted, as the engine hands them out; and for no id one with nothing in it.
    uint8_t g_nobody[0x10] = {};
    void** __fastcall FakeProxyOf(const uint32_t* id, void*, void** proxy) {
        *proxy = (id[0] & id[1]) == 0xFFFFFFFF ? g_nobody : g_pickup.proxy;
        Field<int32_t>(*proxy, 8)++;
        return proxy;
    }
    void __cdecl FakeLayer(uint32_t* layer) { *layer = 9; }
    void __fastcall FakeSpawn(void* system, void*, void** proxy, const uint8_t* name, const uint32_t* layer) {
        assert(system == g_system && *layer == 9 && Field<uint32_t>(name, 0x18) >= 16);
        g_spawned.assign(Field<const char*>(name, 4), Field<uint32_t>(name, 0x14));
        g_pickup.values.clear();
        Field<int32_t>(g_pickup.proxy, 8) = g_archetype ? 2 : 1;
        Field<void*>(g_pickup.proxy, 0xC) = g_archetype ? g_pickup.entity : nullptr;
        *proxy = g_pickup.proxy;
    }
    void __fastcall FakePlace(void* entity, void*, float x, float y, float z) {
        assert(entity == g_pickup.entity);
        g_place[0] = x, g_place[1] = y, g_place[2] = z;
    }
    void __fastcall FakeAngles(void*, void*, float x, float y, float z) {
        assert(x == 0 && y == 0);
        g_yaw = z;
    }
    void __fastcall FakeDestroy(void* proxy) {
        assert(proxy == g_pickup.proxy);
        g_destroyed++;
    }
    void __cdecl FakeFree(const void*) { g_freed++; }
    struct Hits {
        const float* data;
        uint32_t size, capacity;
    };
    void* __fastcall FakeFilter(uint32_t* filter, void*, uint32_t layers, uint32_t group) {
        assert(layers == 0x43B && group == 0);
        filter[1] = layers;
        return filter;
    }
    // Flat ground at 9 under a player at 10, and maybe a wall.
    void __fastcall FakeRay(void* world, void*, const float* from, const float* along, Hits* hits, const uint32_t* filter,
                            const void*, uint32_t flags) {
        assert(world == g_physics && filter[1] == 0x43B && flags == 5);
        static float met[3];
        const bool down = along[2] < 0;
        if (down ? from[2] + along[2] <= 9 : g_wall) {
            met[0] = from[0], met[1] = from[1], met[2] = down ? 9 : from[2];
            *hits = {met, 1, down ? 4u : 1u}; // one ours to free, one not
        }
    }
    char __fastcall FakePick(void*, void*, void*, uint32_t) {
        g_picks++;
        return 1;
    }
    char Pick(Thing& who) {
        return reinterpret_cast<char(__fastcall*)(void*, void*, void*, uint32_t)>(g_base + 0x147900)(g_pickup.component, nullptr,
                                                                                                   who.proxy, 1);
    }
    std::string& Items() { return g_player.values["InventoryOverhaul.Items"]; }
    bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

    void Run() {
        const uint32_t gen3 = Bit(Device::Gen3), low = Bit(Device::ThermalLow);
        // A menu, then a world with nothing bought: nothing is written.
        Field<void*>(g_implementation, 8) = nullptr;
        Gear::Tick(true);
        assert(Gear::Carried() == 0 && !Gear::Drop(Device::Gen3));
        Field<void*>(g_implementation, 8) = g_player.proxy;
        Gear::Tick(true);
        assert(Gear::Carried() == 0 && g_writes == 0);

        // Everything unlocked shows, writes nothing, and none of it can be dropped. Without what the scope modules need there are none.
        Gear::SetUnlockAll(true);
        Gear::Tick(false);
        assert(Gear::Carried() == 0x7F && !Gear::Owns(Module::NightVision) && !Gear::Owns(Module::Thermal) && Field<uint32_t>(g_wallet, 0x18) == 0);
        assert(!Gear::Drop(Device::Gen3) && g_spawned.empty() && g_writes == 0);
        // With it, the optics they go on are lent, once, and only those that were go back, whether in this game or from a save of it.
        Buy("nato holo sight");
        for (int frame = 0; frame < 3; frame++) {
            Gear::Tick(true);
            assert(Gear::Owns(Module::NightVision) && Gear::Owns(Module::SovietNight) && !Gear::Owns(Module::None));
            assert(Field<uint32_t>(g_wallet, 0x18) == 4 && g_writes == 1 && g_player.values["NightVision.Lent"] == "14");
        }
        for (const char* name : {"nato holo sight", "soviet holo sight", "nato scope mount", "soviet scope mount"}) {
            assert(InWallet(name) == 1);
        }
        Gear::SetUnlockAll(false);
        Gear::Tick(true);
        assert(Gear::Carried() == 0 && !Gear::Owns(Module::Thermal));
        assert(Field<uint32_t>(g_wallet, 0x18) == 1 && InWallet("nato holo sight") == 1 && g_player.values["NightVision.Lent"] == "0");
        Field<uint32_t>(g_wallet, 0x18) = 0;

        // The shop, among names that are not ours.
        Items() = "item Oil_can 1 0\n";
        for (const char* name : {"camo suit", "nvg gen3", "thermal low", "nvg"}) {
            Buy(name);
        }
        Gear::Tick(true);
        const int written = g_writes;
        Gear::Tick(true);
        // It waits, and is not carried, until the pair in the crate is picked up: once.
        assert(g_writes == written && Gear::Carried() == 0 && Gear::Waiting() == (gen3 | low));
        assert(Items() == "item Oil_can 1 0\n");
        for (const char* device : {"2", "2", "4"}) {
            g_pickup.values = {{"NightVision.Device", device}, {"NightVision.Bought", "1"}};
            assert(Pick(g_someone) == 1 && Pick(g_player) == 1);
            assert(Gear::Waiting() == (*device == '2' ? low : 0));
        }
        g_picks = 0;
        assert(Gear::Carried() == (gen3 | low));
        assert(Items() == "item Oil_can 1 0\nitem NightVision.PVS-7 1 0\nitem NightVision.X200xp 1 0\n");
        assert(!Gear::Owns(Module::NightVision));

        // Dropped: a step ahead on the ground, turned as the player is, gone from the list and on sale again.
        assert(Gear::Drop(Device::Gen3) && !Gear::Drop(Device::Gen3));
        assert(g_spawned == "OA_MissionPickups.MissionPickups.NightVision_pvs7");
        assert(Near(g_place[0], 5.6f) && Near(g_place[1], 5) && Near(g_place[2], 9) && Near(g_yaw, -1.5707963f));
        assert(Field<int32_t>(g_pickup.proxy, 8) == 1 && g_destroyed == 0 && g_freed == 1);
        assert(Gear::Carried() == low && Items() == "item Oil_can 1 0\nitem NightVision.X200xp 1 0\n");
        assert(InWallet("nvg gen3") == 0 && InWallet("camo suit") == 1 && InWallet("thermal low") == 1 && InWallet("nvg") == 1);

        // Picked up: by another it is nobody's, by the player once, however often the save brings it back.
        g_pickup.values["NightVision.Device"] = "2";
        assert(Pick(g_someone) == 1 && Gear::Carried() == low);
        assert(Pick(g_player) == 1 && Gear::Carried() == (gen3 | low));
        Pick(g_player);
        assert(g_picks == 3 && Items().find("NightVision.PVS-7 1 ") != std::string::npos);
        // What the hand is over is told by its id, and nothing is kept of it.
        const int held = Field<int32_t>(g_pickup.proxy, 8);
        Field<uint64_t>(g_monitor, 0x18) = 0x1234567890ull;
        assert(Gear::Aimed() == Device::Gen3 && Field<int32_t>(g_pickup.proxy, 8) == held);
        Field<uint64_t>(g_monitor, 0x18) = ~0ull;
        assert(Gear::Aimed() == kNone && Field<int32_t>(g_nobody, 8) == 1);
        Field<uint64_t>(g_monitor, 0x18) = 1;
        g_pickup.values.clear();
        assert(Gear::Aimed() == kNone);
        // Another mod's pickup, and one that is none of our devices.
        g_pickup.values.clear();
        Pick(g_player);
        g_pickup.values["NightVision.Device"] = "7";
        Pick(g_player);
        assert(Gear::Carried() == (gen3 | low));

        // Inventory Overhaul's X takes the row out: it lies against a wall at the feet.
        g_wall = true;
        Items() = "item NightVision.PVS-7 1 0\n";
        Gear::Tick(true);
        assert(g_spawned == "OA_MissionPickups.MissionPickups.NightVision_thermal160" && Near(g_place[0], 5) && Near(g_place[2], 10));
        assert(Gear::Carried() == gen3 && InWallet("thermal low") == 0);

        // Not from a car, nor without the layer: the row comes back.
        g_driving = true;
        assert(!Gear::Drop(Device::Gen3));
        g_driving = false;
        g_archetype = false;
        g_freed = 0;
        Items().clear();
        Gear::Tick(true);
        assert(g_destroyed == 1 && g_freed == 1 && Gear::Carried() == gen3 && Items() == "item NightVision.PVS-7 1 0\n");
        g_archetype = true;

        // Items too long to read whole is left alone.
        Items() = std::string(20000, 'a');
        const int before = g_writes;
        Gear::Tick(true);
        assert(g_writes == before);
        Items().clear();
        g_player.values.erase("NightVision.Gear");

        // Another save, still loading: no wallet yet.
        g_hasWallet = false;
        Gear::Tick(true);
        assert(Gear::Carried() == 0);
        g_hasWallet = true;
        Buy("nvg gen2");
        Gear::Tick(true);
        assert(Gear::Carried() == 0 && Gear::Waiting() == Bit(Device::Gen2));
        Gear::Unload();
        assert(Gear::Waiting() == 0);
    }

    // A module's name is too long to be held in place.
    void Modules() {
        static const char* const name = "nvg scope module";
        uint32_t& count = Field<uint32_t>(g_wallet, 0x18);
        Name& bought = g_names[count++];
        std::memset(&bought, 0, sizeof bought);
        std::memcpy(bought.text, &name, sizeof name);
        bought.length = bought.capacity = 16;
        Gear::Tick(true);
        assert(Gear::Owns(Module::NightVision) && !Gear::Owns(Module::Thermal) && Gear::Waiting() == Bit(Device::Gen2));
    }
}

int main(int argc, char** argv) {
    assert(argc == 2);
    TestLedger();
    g_base = reinterpret_cast<uint8_t*>(LoadLibraryExA(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES));
    assert(g_base != nullptr);
    FCSE_EntityDataAPI data = {};
    data.EntityOf = EntityOf;
    data.GetInt = GetIntFn;
    data.GetString = GetStringFn;
    data.SetInt = SetIntFn;
    data.SetString = SetStringFn;
    FCSE_PluginAPI api = {};
    api.apiVersion = FCSE_API_VERSION;
    api.duniaModule = g_base;
    api.duniaBase = reinterpret_cast<uintptr_t>(g_base);
    api.gameBuild = FCSE_GAME_BUILD_103_UPLAY;
    api.Log = LogFn;
    api.ResolveFrom = ResolveFrom;
    api.FindPattern = [](const char*, uint32_t*) -> uintptr_t { return 0; }; // none is looked for
    api.Hook = HookFn;
    api.EntityData = &data;
    assert(FCSE::Bind(&api));

    Field<void*>(g_terminal, 4) = g_implementation;
    Field<void*>(g_wallet, 0x14) = g_names;
    Field<uint32_t>(g_classes, 0x14) = 0xCAFE;
    const float ahead[] = {1, 0, 0}, place[] = {5, 5, 10};
    std::memcpy(g_player.entity + 0x40, ahead, sizeof ahead);
    std::memcpy(g_player.entity + 0x60, place, sizeof place);
    *reinterpret_cast<void**>(g_base + 0x1644E80) = g_system;
    *reinterpret_cast<void**>(g_base + 0x1613D60) = g_physics;
    Fake(0x831870, FakeTerminal);
    Fake(0x040A80, FakeClasses);
    Fake(0x0E7330, FakeVehicle);
    Fake(0x4DD4F0, FakeLock);
    Fake(0x4E2CC0, FakeComponent);
    Fake(0x580A60, FakeLayer);
    Fake(0x8A5250, &FakeAddNames);
    Fake(0x3050, &FakeCopyName);
    Fake(0x4EAA80, FakeSpawn);
    Fake(0x4E01B0, FakePlace);
    Fake(0x4E01C0, FakeAngles);
    Fake(0x29B7F0, FakeDestroy);
    Fake(0x228AD0, FakeFree);
    Field<uint32_t>(g_monitorKind, 0x10) = 0xF00D;
    Field<uint64_t>(g_monitor, 0x18) = ~0ull;
    Field<int32_t>(g_nobody, 8) = 1; // the engine's own
    Fake(0x040D90, FakeMonitorKind);
    Fake(0x09D3C0, FakeProxyOf);
    Fake(0x48EC40, FakeFilter);
    Fake(0x48DD30, FakeRay);
    g_originals[0x147900] = reinterpret_cast<void*>(&FakePick);
    assert(Gear::Install(true));
    Run();
    Modules();
    std::puts("gear on the game's image: ok");
}
#endif
