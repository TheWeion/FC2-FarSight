#include "pages.h"

#include "devices.h"
#include "engine.h"

#include <windows.h>

#include <algorithm>
#include <iterator>
#include <random>
#include <string_view>
#include <vector>

namespace {
    using NightVision::Field;

    // Magma's elements and pages by their exported names: the server that has them all is the operand of an instruction of the first,
    // and what the second finds leads to the object by way of the third.
    FCSE::Relocation<const uint8_t*> g_getKeyframe{FCSE::Uplay(0x00534500)};
    FCSE::Relocation<uint8_t*(__fastcall*)(void* server, void* unused, const uint32_t* name)> g_findGeneric{FCSE::Uplay(0x00AA6F60)};
    FCSE::Relocation<uint8_t*(__fastcall*)(void* generic)> g_target{FCSE::Uplay(0x00AA65C0)};
    constexpr uint16_t kMoveFromMemory = 0x0D8B;
    constexpr ptrdiff_t kServer = 6;
    constexpr ptrdiff_t kTarget = 0x0C;
    // An element's widget; a text's string, and an image's material.
    constexpr ptrdiff_t kWidget = 0x14;
    constexpr ptrdiff_t kString = 0x18;
    constexpr ptrdiff_t kMaterial = 0x20;

    // A package by its path, and a material in it by its name, as the shop finds the picture of a row.
    struct EngineString {
        void* allocator;
        const char* text;
        uint32_t unused[3];
        uint32_t length, capacity; // under 16, the text would be inside
    };
    static_assert(sizeof(EngineString) == 0x1C);
    FCSE::Relocation<void**> g_facade{FCSE::Uplay(0x01645C3C)};
    FCSE::Relocation<void*(__fastcall*)(void* facade, void* unused, const EngineString* path)> g_findPackage{FCSE::Uplay(0x005355B0)};
    FCSE::Relocation<void*(__fastcall*)(void* package, void* unused, uint32_t name)> g_findMaterial{FCSE::Uplay(0x00A992C0)};
    constexpr char kHud[] = "ui/hud.mgb";
    // By Device, as tools/make_layer.py names them, and that one's messages.
    constexpr const char* kPictures[] = {"hud_icon_pnv57e", "hud_icon_pvs5", "hud_icon_pvs7", "hud_icon_pvs15",
                                         "hud_icon_thermal160", "hud_icon_thermal320", "hud_icon_psq20"};
    static_assert(std::size(kPictures) == NightVision::kDevices);
    constexpr const char* kMessages[] = {"MESSAGEBOX_BAZAAR_NV1", "MESSAGEBOX_BAZAAR_NV2", "MESSAGEBOX_BAZAAR_NV3",
                                         "MESSAGEBOX_BAZAAR_NV4", "MESSAGEBOX_BAZAAR_NV5", "MESSAGEBOX_BAZAAR_NV6",
                                         "MESSAGEBOX_BAZAAR_NV7"};

    // magma::Element::SetVisible, with which Inventory Overhaul fills its note anew in every frame.
    using SetVisibleFn = void(__fastcall*)(uint8_t* element, void* unused, int32_t visible);
    FCSE::Relocation<SetVisibleFn> g_setVisible{FCSE::Uplay(0x00AB13F0)};
    SetVisibleFn g_originalSetVisible = nullptr;

    // What makes a message box of a page's name, for the shop's computer among others.
    using MakeBoxFn = void*(__fastcall*)(void* box, void* unused, void* owner, const char* page, const void* title, const void* text);
    FCSE::Relocation<MakeBoxFn> g_makeBox{FCSE::Uplay(0x0077BE70)};
    MakeBoxFn g_originalMakeBox = nullptr;

    uint8_t* Generic(const char* name) {
        void* server = *Field<void**>(g_getKeyframe.get(), kServer);
        const uint32_t id = FCSE::Crc32(name);
        return server != nullptr ? g_findGeneric(server, nullptr, &id) : nullptr;
    }

    uint8_t* Find(const char* name) {
        uint8_t* generic = Generic(name);
        return generic != nullptr ? g_target(generic + kTarget) : nullptr;
    }

    // The pair that Inventory Overhaul's note is about, whose name is the last part of the item's.
    NightVision::Device Noted() {
        const uint8_t* name = Find("IO_POSTIT_NAME");
        if (name == nullptr) {
            return NightVision::kNone;
        }
        // A wide string: the text, inside while that is under 8 long, behind the allocator.
        const uint8_t* string = Field<const uint8_t*>(name, kWidget) + kString;
        const auto* inside = reinterpret_cast<const wchar_t*>(string + 4);
        const std::wstring_view note(Field<uint32_t>(string, 0x18) < 8 ? inside : Field<const wchar_t*>(string, 4), Field<uint32_t>(string, 0x14));
        for (size_t i = 0; i < std::size(NightVision::kSpecs); i++) {
            const std::string_view item = NightVision::kSpecs[i].item;
            const std::string_view last = item.substr(item.rfind('.') + 1);
            if (std::equal(last.begin(), last.end(), note.begin(), note.end())) {
                return static_cast<NightVision::Device>(i);
            }
        }
        return NightVision::kNone;
    }

    void* PictureOf(NightVision::Device device) {
        EngineString path = {};
        path.text = kHud;
        path.length = sizeof(kHud) - 1;
        path.capacity = 16;
        void* package = *g_facade.get() != nullptr ? g_findPackage(*g_facade.get(), nullptr, &path) : nullptr;
        return package != nullptr ? g_findMaterial(package, nullptr, FCSE::Crc32(kPictures[static_cast<size_t>(device)])) : nullptr;
    }

    // Inventory Overhaul has a square mosquito for whatever is no gun. One of our pairs gets its picture instead, on the wide image
    // that is the machete's, which has its own back before it is shown again.
    void __fastcall SetVisibleDetour(uint8_t* element, void* unused, int32_t visible) {
        static void *plain = nullptr, *ours = nullptr;
        static NightVision::Device shown = NightVision::kNone;
        // The engine sets only its lowest byte.
        if ((visible & 0xFF) != 0 && element != nullptr) {
            uint8_t* wide = Find("IO_POSTIT_PIC_MACHETE");
            if (wide != nullptr && (element == wide || element == Find("IO_POSTIT_PIC_PLACEHOLDER"))) {
                void*& picture = Field<void*>(Field<uint8_t*>(wide, kWidget), kMaterial);
                // Not what was put there: the machete's, also when the pages have been loaded anew.
                if (picture != ours) {
                    plain = picture;
                    ours = nullptr;
                }
                const NightVision::Device device = element != wide ? Noted() : NightVision::kNone;
                if (device == NightVision::kNone) {
                    picture = plain;
                    ours = nullptr;
                } else if (ours == nullptr || device != shown) {
                    ours = PictureOf(device);
                    shown = device;
                    picture = ours != nullptr ? ours : plain;
                }
                if (ours != nullptr) {
                    g_originalSetVisible(wide, unused, 1);
                    visible = 0;
                }
            }
        }
        g_originalSetVisible(element, unused, visible);
    }

    // The shop's computer now and then shows one of nine messages; ours are drawn along with them, as many as the packages that
    // are there have brought, and none twice running.
    void* __fastcall MakeBoxDetour(void* box, void* unused, void* owner, const char* page, const void* title, const void* text) {
        constexpr size_t kStock = 9;
        constexpr std::string_view kStockName = "MESSAGEBOX_BAZAAR_AD";
        if (page != nullptr && std::string_view(page).starts_with(kStockName)) {
            static std::minstd_rand random(GetTickCount());
            static const char* last = nullptr;
            std::vector<const char*> pages(kStock, page);
            std::copy_if(std::begin(kMessages), std::end(kMessages), std::back_inserter(pages),
                         [](const char* name) { return name != last && Generic(name) != nullptr; });
            page = last = pages[std::uniform_int_distribution<size_t>(0, pages.size() - 1)(random)];
            FCSE::Logf("pages: the shop's computer shows %s", page);
        }
        return g_originalMakeBox(box, unused, owner, page, title, text);
    }
}

void NightVision::Pages::Install() {
    if (!g_getKeyframe || Field<uint16_t>(g_getKeyframe.get(), kServer - 2) != kMoveFromMemory || !g_findGeneric) {
        FCSE::Logf("pages: the game's pages cannot be read, so the shop's computer says nothing of the goggles and their notes have no pictures");
        return;
    }
    if (!g_target || !g_facade || !g_findPackage || !g_findMaterial || !Hook(g_setVisible, &SetVisibleDetour, &g_originalSetVisible)) {
        FCSE::Logf("pages: the goggles' notes have no pictures");
    }
    if (!Hook(g_makeBox, &MakeBoxDetour, &g_originalMakeBox)) {
        FCSE::Logf("pages: the shop's computer says nothing of the goggles");
    }
}
