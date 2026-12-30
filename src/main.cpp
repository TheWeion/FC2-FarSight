// FC2 Night Vision - night vision and thermal goggles, and modules for scopes. See README.md.
#include "arm.h"
#include "controls.h"
#include "crate.h"
#include "detect.h"
#include "engine.h"
#include "gear.h"
#include "heat.h"
#include "input.h"
#include "pace.h"
#include "pages.h"
#include "player.h"
#include "scope.h"
#include "screen.h"
#include "sound.h"
#include "worn.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <iterator>

namespace {
    using namespace NightVision;
    using Event = Controls::Event;

    const char* const kKeyNames[] = {"N", "]", "[", "Backspace", "Delete", "B", "J", "K", "O", "P", "U", "Y", "Z",
                                     "'", "\\", ".", ",", "Mouse 4", "Mouse 5", "Middle mouse", "Left Alt", "Caps Lock"};
    constexpr int kKeys[] = {'N', VK_OEM_6, VK_OEM_4, VK_BACK, VK_DELETE, 'B', 'J', 'K', 'O', 'P', 'U', 'Y', 'Z',
                             VK_OEM_7, VK_OEM_5, VK_OEM_PERIOD, VK_OEM_COMMA, VK_XBUTTON1, VK_XBUTTON2, VK_MBUTTON, VK_LMENU, VK_CAPITAL};
    static_assert(std::size(kKeyNames) == std::size(kKeys));
    enum : uint32_t { kGoggleKey = 0, kNextKey = 1, kPreviousKey = 2, kDropKey = 3, kSightNextKey = 15, kSightPreviousKey = 16 };
    static_assert(kKeys[kSightNextKey] == VK_OEM_PERIOD && kKeys[kSightPreviousKey] == VK_OEM_COMMA);

    // Places in the lists above.
    uint32_t g_goggleKey = kGoggleKey;
    uint32_t g_nextKey = kNextKey;
    uint32_t g_previousKey = kPreviousKey;
    uint32_t g_dropKey = kDropKey;
    uint32_t g_sightNextKey = kSightNextKey;
    uint32_t g_sightPreviousKey = kSightPreviousKey;
    bool g_detection = true;

    Controls g_controls;
    SightControls g_sight;
    Device g_powered = kNone;
    float g_seconds = 0.0f;
    float g_on = 0.0f;
    bool g_shutter = false;

    // CXGame, once a frame and as the world unloads.
    using GameFn = void(__fastcall*)(void* game, void* unused);
    FCSE::Relocation<GameFn> g_update{FCSE::Uplay(0x0065AEA0)};
    FCSE::Relocation<GameFn> g_unloadWorld{FCSE::Uplay(0x00658AF0)};
    GameFn g_originalUpdate = nullptr;
    GameFn g_originalUnloadWorld = nullptr;

    void PlayEvent(Event event) {
        const Device worn = g_controls.wearing != kNone ? g_controls.wearing : g_controls.chosen != kNone ? g_controls.chosen : Device::ThermalHigh;
        switch (event) {
        case Event::FlipDown: Sound::Play(Sound::Cue::FlipDown, worn); break;
        case Event::FlipUp: Sound::Play(Sound::Cue::FlipUp, worn); break;
        case Event::TakeOff: Sound::Play(Sound::Cue::TakeOff, worn); break;
        case Event::PutOn: Sound::Play(Sound::Cue::PutOn, worn); break;
        case Event::Palette: Sound::Play(Sound::Cue::Click, worn); break;
        case Event::Open:
        case Event::Move:
        case Event::Choose: Sound::Play(Sound::Cue::Move, g_controls.pick); break;
        case Event::Drop: Sound::Play(Sound::Cue::Drop, g_controls.pick); break;
        case Event::None: break;
        }
    }

    void SetPower(Device device) {
        if (device == g_powered) {
            return;
        }
        Sound::Play(device != kNone ? Sound::Cue::PowerOn : Sound::Cue::PowerOff, device != kNone ? device : g_powered);
        Sound::Hum(device);
        g_powered = device;
        g_on = 0.0f;
        g_shutter = false;
    }

    void TickShutter(float seconds) {
        if (g_powered == kNone) {
            return;
        }
        g_on += seconds;
        const bool closed = g_controls.mode != Mode::NightVision && Screen::ShutterClosed(g_on);
        if (closed && !g_shutter) {
            Sound::Play(Sound::Cue::Shutter, g_powered);
        }
        g_shutter = closed;
    }

    void Tick(float seconds) {
        g_seconds += seconds;
        Gear::Tick();
        const uint32_t carried = Gear::Carried();
        Keys keys = Input::Read(g_controls.picking, Arm::Reaching());
        // One hand for both: each waits for the other.
        const bool busy = Arm::Busy() || Scope::Selecting(), atGoggles = g_controls.reach > 0.0f;
        keys.busy = busy || g_sight.reach > 0.0f;
        keys.pace = Pace::Now();
        keys.sight = Arm::HasGun() ? Scope::OnGun().module : Module::None;
        if (keys.pace > 0.0f) {
            Sound::SetPace(keys.pace);
        }
        const Event event = g_controls.Tick(seconds, keys, carried);
        if (event != Event::Drop || Gear::Drop(g_controls.pick)) {
            PlayEvent(event);
        }
        keys.busy = busy || atGoggles || g_controls.reach > 0.0f;
        if (g_sight.Tick(seconds, keys)) {
            Sound::Play(Sound::Cue::Click, ControlOf(keys.sight, g_sight.part).knob ? Device::Fusion : Device::ThermalHigh);
        }
        if ((g_controls.waited > 0.0f || g_sight.waited > 0.0f) && Scope::Selecting()) {
            Input::CloseSelector();
        }
        const bool on = g_controls.wearing != kNone && g_controls.lowered >= Screen::kSwitch;
        SetPower(on ? g_controls.wearing : kNone);
        TickShutter(seconds);
        Scope::Tick();
        Scope::ShowControl(g_sight);
        Arm::Update(g_controls, g_sight, Scope::OnGun());
        Worn::Update(g_controls);
        Crate::Update(Player::Entity(), Gear::Waiting());
        const Screen::Lens lens = Scope::Lens();
        // A purely thermal picture has its night vision tube, lamp and all, switched off.
        const bool tube = on && g_controls.mode != Mode::Thermal;
        Detect::Update(tube && g_detection ? SpecOf(g_controls.wearing).emission : Emission{});
        // From the moment the hand goes up, so that the picture is there as they are switched on.
        const bool soon = g_controls.wearing != kNone && (g_controls.reach > 0.0f || g_controls.lowered > 0.0f);
        Heat::Want((soon && g_controls.mode != Mode::NightVision) || (Scope::ThermalOnGun() && (lens.radius > 0.0f || Scope::ThermalSight())));
        Screen::Set({g_controls.wearing, g_controls.lowered, g_controls.mode, g_controls.palette, g_controls.picking,
                     g_controls.pick, carried, g_seconds, kKeyNames[g_dropKey], g_on, Gear::Aimed(), Worn::Working(), Worn::Wide() > 0.0f, g_sight.palette, g_sight.gain, g_controls.gain, g_controls.part});
    }

    void __fastcall UpdateDetour(void* game, void* unused) {
        g_originalUpdate(game, unused);
        using Time = std::chrono::steady_clock;
        static Time::time_point last = Time::now();
        const Time::time_point now = Time::now();
        const float seconds = std::chrono::duration<float>(now - last).count();
        last = now;
        Tick((std::min)(seconds, 0.1f));
    }

    void __fastcall UnloadWorldDetour(void* game, void* unused) {
        g_controls = {};
        g_sight = {};
        g_powered = kNone;
        g_on = 0.0f;
        g_shutter = false;
        Sound::Stop();
        Detect::Unload();
        Scope::Unload();
        Arm::Unload();
        Worn::Unload();
        Crate::Unload();
        Gear::Unload();
        Heat::Want(false);
        Screen::Set({});
        g_originalUnloadWorld(game, unused);
    }

    void OnKey(const FCSE_SettingValue* value, void* key) {
        *static_cast<uint32_t*>(key) = value->asChoice;
        Input::SetKeys(kKeys[g_goggleKey], kKeys[g_nextKey], kKeys[g_previousKey], kKeys[g_dropKey], kKeys[g_sightNextKey], kKeys[g_sightPreviousKey]);
    }
    void OnDetection(const FCSE_SettingValue* value, void*) { g_detection = value->asCheckbox; }
    void OnSound(const FCSE_SettingValue* value, void*) { Sound::SetOn(value->asCheckbox); }
    void OnWear(const FCSE_SettingValue* value, void*) { Scope::SetWears(value->asCheckbox); }
    void OnUnlock(const FCSE_SettingValue* value, void*) { Gear::SetUnlockAll(value->asCheckbox); }
}

extern "C" __declspec(dllexport) bool FCSE_Load(const FCSE_PluginAPI* api) {
    if (api == nullptr || api->apiVersion != FCSE_API_VERSION) {
        if (api != nullptr) {
            api->Log("FC2 Night Vision was built against a different FCSE plugin API, not loading");
        }
        return false;
    }
    if (!FCSE::Bind(api) || !g_update || !g_unloadWorld) {
        api->Log("FC2 Night Vision does not know this build of the game, not loading");
        return false;
    }
    if (!Hook(g_unloadWorld, &UnloadWorldDetour, &g_originalUnloadWorld)) {
        return false;
    }
    // A hook is live from here, so the plugin has to stay loaded whatever happens next.
    Input::Install();
    Pace::Install();
    Gear::Install(Crate::Install());
    Sound::Install();
    Detect::Install();
    Heat::Install();
    Scope::Install();
    Arm::Install();
    Worn::Install();
    Pages::Install();
    Screen::Install();

    constexpr uint32_t kCount = std::size(kKeyNames);
    const FCSE_Setting settings[] = {
        {"Goggles key (hold to choose)", FCSE_CHOICE(kGoggleKey), &OnKey, &g_goggleKey, kKeyNames, kCount, 0, 0, nullptr, 0, 0},
        {"Next mode key", FCSE_CHOICE(kNextKey), &OnKey, &g_nextKey, kKeyNames, kCount, 0, 0, nullptr, 0, 0},
        {"Previous mode key", FCSE_CHOICE(kPreviousKey), &OnKey, &g_previousKey, kKeyNames, kCount, 0, 0, nullptr, 0, 0},
        {"Next sight mode key", FCSE_CHOICE(kSightNextKey), &OnKey, &g_sightNextKey, kKeyNames, kCount, 0, 0, nullptr, 0, 0},
        {"Previous sight mode key", FCSE_CHOICE(kSightPreviousKey), &OnKey, &g_sightPreviousKey, kKeyNames, kCount, 0, 0, nullptr, 0, 0},
        {"Drop key (while choosing)", FCSE_CHOICE(kDropKey), &OnKey, &g_dropKey, kKeyNames, kCount, 0, 0, nullptr, 0, 0},
        {"Enemies notice night vision", FCSE_CHECKBOX(true), &OnDetection, nullptr, nullptr, 0, 0, 0, nullptr, 0, 0},
        {"Sound effects", FCSE_CHECKBOX(true), &OnSound, nullptr, nullptr, 0, 0, 0, nullptr, 0, 0},
        {"Thermal sights wear with the gun", FCSE_CHECKBOX(true), &OnWear, nullptr, nullptr, 0, 0, 0, nullptr, 0, 0},
        {"Debug: unlock everything", FCSE_CHECKBOX(false), &OnUnlock, nullptr, nullptr, 0, 0, 0, nullptr, 0, 0},
    };
    api->RegisterSettings("Night Vision", settings, std::size(settings));

    // Last, so nothing starts before the settings are in.
    if (!Hook(g_update, &UpdateDetour, &g_originalUpdate)) {
        FCSE::Logf("the game's frame cannot be hooked, so the goggles do nothing");
    }
    return true;
}
