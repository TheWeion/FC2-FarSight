// src/pages.cpp on the game's real image, given the Steam build's Dunia.dll: the note of Inventory Overhaul's and the shop's messages.
#include "pages.h"

#include "engine.h"

#include <windows.h>

#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>

using namespace NightVision;

namespace {
    uint8_t* g_base = nullptr;
    std::map<uint8_t*, void*> g_hooked; // the detour, by what it is on
    void* g_fakes[2] = {};              // what SetVisible and MakeBox do

    void Jump(uint32_t rva, void* to) {
        uint8_t* from = g_base + rva;
        DWORD was;
        VirtualProtect(from, 5, PAGE_EXECUTE_READWRITE, &was);
        from[0] = 0xE9;
        const int32_t offset = static_cast<int32_t>(static_cast<uint8_t*>(to) - from - 5);
        std::memcpy(from + 1, &offset, 4);
    }
    uintptr_t ResolveFrom(FCSE_GameBuild, uint32_t rva) { return reinterpret_cast<uintptr_t>(g_base + rva); }
    bool HookFn(void* target, void* detour, void** original) {
        *original = g_fakes[g_hooked.size()];
        g_hooked[static_cast<uint8_t*>(target)] = detour;
        return true;
    }
    uintptr_t FindPattern(const char*, uint32_t*) { return 0; }
    void LogFn(const char*) {}

    // An exported object, its widget and whether it is seen.
    struct Element {
        uint8_t bytes[0x40] = {};
        uint8_t widget[0x40] = {};
        bool seen = false;
        Element() { Field<void*>(bytes, 0x14) = widget; }
        void*& Picture() { return Field<void*>(widget, 0x20); }
    };
    std::map<uint32_t, Element> g_elements;
    std::map<std::string, int> g_materials;
    int g_server = 0, g_package = 0, g_facade = 0, g_looked = 0;
    void* g_serverIs = &g_server;
    std::string g_page;

    uint8_t* __fastcall FakeFind(void* server, void*, const uint32_t* name) {
        assert(server == &g_server);
        const auto found = g_elements.find(*name);
        return found != g_elements.end() ? found->second.bytes : nullptr;
    }
    uint8_t* __fastcall FakeTarget(uint8_t* generic) { return generic - 0x0C; }
    void* __fastcall FakePackage(void* facade, void*, const uint8_t* path) {
        assert(facade == &g_facade && std::strcmp(Field<const char*>(path, 4), "ui/hud.mgb") == 0 && Field<uint32_t>(path, 0x14) == 10);
        return &g_package;
    }
    void* __fastcall FakeMaterial(void* package, void*, uint32_t name) {
        assert(package == &g_package);
        ++g_looked;
        for (auto& [known, material] : g_materials) {
            if (FCSE::Crc32(known.c_str()) == name) {
                return &material;
            }
        }
        return nullptr;
    }
    void __fastcall FakeSetVisible(uint8_t* element, void*, int32_t visible) { reinterpret_cast<Element*>(element)->seen = (visible & 0xFF) != 0; }
    void* __fastcall FakeMakeBox(void* box, void*, void*, const char* page, const void*, const void*) {
        g_page = page;
        return box;
    }

    Element& Of(const char* name) { return g_elements[FCSE::Crc32(name)]; }
    // As Inventory Overhaul does in every frame: the name first, everything hidden, then the one picture there is.
    void Note(const wchar_t* name, const char* picture) {
        static std::wstring kept;
        kept = name;
        uint8_t* string = Of("IO_POSTIT_NAME").widget + 0x18;
        std::memset(string, 0, 0x1C);
        if (kept.size() < 8) {
            std::memcpy(string + 4, kept.c_str(), 2 * kept.size() + 2);
        } else {
            Field<const wchar_t*>(string, 4) = kept.c_str();
        }
        Field<uint32_t>(string, 0x14) = static_cast<uint32_t>(kept.size());
        Field<uint32_t>(string, 0x18) = kept.size() < 8 ? 7 : 15;
        const auto show = reinterpret_cast<void(__fastcall*)(uint8_t*, void*, int32_t)>(g_hooked.at(g_base + 0xAB13F0));
        for (const char* each : {"IO_POSTIT_PIC_MACHETE", "IO_POSTIT_PIC_PLACEHOLDER"}) {
            show(Of(each).bytes, nullptr, 0);
        }
        show(Of(picture).bytes, nullptr, 1);
    }
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    assert(argc == 2);
    g_base = reinterpret_cast<uint8_t*>(LoadLibraryExA(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES));
    assert(g_base != nullptr);
    // What each takes off the stack, in the game's own code.
    const auto returns = [](uint32_t rva, uint8_t bytes) {
        for (uint32_t at = rva; at < rva + 0x400; at++) {
            if (g_base[at] == 0xC2 && g_base[at + 2] == 0 && (g_base[at + 3] == 0xCC || g_base[at + 3] == 0x8B)) {
                return g_base[at + 1] == bytes;
            }
        }
        return false;
    };
    assert(returns(0xAA6F60, 4) && returns(0x5355B0, 4) && returns(0xA992C0, 4) && returns(0xAB13F0, 4) && returns(0x77BE70, 0x10));
    DWORD was;
    VirtualProtect(g_base + 0x534500, 16, PAGE_EXECUTE_READWRITE, &was);
    assert(Field<uint16_t>(g_base, 0x534504) == 0x0D8B);
    Field<void*>(g_base, 0x534506) = &g_serverIs;
    VirtualProtect(g_base + 0x1645C3C, 4, PAGE_READWRITE, &was);
    Field<void*>(g_base, 0x1645C3C) = &g_facade;
    Jump(0xAA6F60, reinterpret_cast<void*>(&FakeFind));
    Jump(0xAA65C0, reinterpret_cast<void*>(&FakeTarget));
    Jump(0x5355B0, reinterpret_cast<void*>(&FakePackage));
    Jump(0xA992C0, reinterpret_cast<void*>(&FakeMaterial));
    g_fakes[0] = reinterpret_cast<void*>(&FakeSetVisible);
    g_fakes[1] = reinterpret_cast<void*>(&FakeMakeBox);
    FCSE_PluginAPI api = {};
    api.apiVersion = FCSE_API_VERSION;
    api.Log = &LogFn;
    api.ResolveFrom = &ResolveFrom;
    api.FindPattern = &FindPattern;
    api.gameBuild = FCSE_GAME_BUILD_103_UPLAY;
    api.Hook = &HookFn;
    assert(FCSE::Bind(&api));
    Pages::Install();
    assert(g_hooked.size() == 2);

    // Without Inventory Overhaul's elements whatever is shown is shown.
    Element other;
    reinterpret_cast<void(__fastcall*)(uint8_t*, void*, int32_t)>(g_hooked.at(g_base + 0xAB13F0))(other.bytes, nullptr, 1);
    assert(other.seen);

    int blade = 0, mosquito = 0;
    Element &wide = Of("IO_POSTIT_PIC_MACHETE"), &square = Of("IO_POSTIT_PIC_PLACEHOLDER");
    wide.Picture() = &blade;
    square.Picture() = &mosquito;
    g_materials = {{"hud_icon_pnv57e", 0}, {"hud_icon_thermal320", 0}};
    // Each pair by its own picture, looked up once and not in every frame.
    for (int frame = 0; frame < 3; frame++) {
        Note(L"PNV-57E", "IO_POSTIT_PIC_PLACEHOLDER");
        assert(wide.seen && !square.seen && wide.Picture() == &g_materials["hud_icon_pnv57e"]);
    }
    assert(g_looked == 1);
    Note(L"Renegade-320", "IO_POSTIT_PIC_PLACEHOLDER");
    assert(wide.seen && !square.seen && wide.Picture() == &g_materials["hud_icon_thermal320"]);
    // The machete has its own back, and anything else its mosquito, as has a pair whose picture is not there.
    Note(L"Machete", "IO_POSTIT_PIC_MACHETE");
    assert(wide.seen && !square.seen && wide.Picture() == &blade);
    Note(L"PNV-57E", "IO_POSTIT_PIC_PLACEHOLDER");
    Note(L"Camo Suit", "IO_POSTIT_PIC_PLACEHOLDER");
    assert(!wide.seen && square.seen && wide.Picture() == &blade && square.Picture() == &mosquito);
    Note(L"PSQ-20", "IO_POSTIT_PIC_PLACEHOLDER");
    assert(!wide.seen && square.seen && wide.Picture() == &blade);
    // The pages loaded anew, with another machete.
    Note(L"PNV-57E", "IO_POSTIT_PIC_PLACEHOLDER");
    int blade2 = 0;
    wide.Picture() = &blade2;
    Note(L"PNV-57E", "IO_POSTIT_PIC_PLACEHOLDER");
    assert(wide.Picture() == &g_materials["hud_icon_pnv57e"]);
    Note(L"Machete", "IO_POSTIT_PIC_MACHETE");
    assert(wide.Picture() == &blade2);
    std::puts("the notes' pictures: ok");

    // The messages: only those there are, not always and none twice running, and no other box is touched.
    const auto box = [](const char* page) {
        int made = 0;
        const auto make = reinterpret_cast<void*(__fastcall*)(void*, void*, void*, const char*, const void*, const void*)>(g_hooked.at(g_base + 0x77BE70));
        assert(make(&made, nullptr, nullptr, page, nullptr, nullptr) == &made);
        return g_page;
    };
    assert(box("MESSAGEBOX_BAZAAR_AD3") == "MESSAGEBOX_BAZAAR_AD3");
    for (const char* page : {"MESSAGEBOX_BAZAAR_NV1", "MESSAGEBOX_BAZAAR_NV2", "MESSAGEBOX_BAZAAR_NV3", "MESSAGEBOX_BAZAAR_NV7"}) {
        Of(page);
    }
    std::set<std::string> seen;
    std::string before;
    int ours = 0;
    for (int i = 0; i < 2000; i++) {
        const std::string page = box("MESSAGEBOX_BAZAAR_AD3");
        const bool one = page != "MESSAGEBOX_BAZAAR_AD3";
        assert(!one || page != before);
        ours += one;
        seen.insert(page);
        before = page;
        assert(box("MESSAGEBOX_QUIT") == "MESSAGEBOX_QUIT");
    }
    assert(seen.size() == 5 && ours > 400 && ours < 800);
    std::printf("the shop's messages: ok, %d of 2000 ours\n", ours);
}
