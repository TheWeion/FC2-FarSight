// What the player can wear or fit to a scope: one table, read by every module.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace NightVision {

// Goggles, worst to best. The number is the bit in Gear::Carried() and is saved: only ever append.
enum class Device : uint8_t { Gen1, Gen2, Gen3, Gen3Dual, ThermalLow, ThermalHigh, Fusion, Count };
inline constexpr size_t kDevices = static_cast<size_t>(Device::Count);
inline constexpr Device kNone = Device::Count;
constexpr uint32_t Bit(Device device) { return 1u << static_cast<uint32_t>(device); }

// What is fitted to a gun: a module on its magnifying scope, or a sight where its holographic one was, of the side whose
// gun it is. The first three are saved as numbers.
enum class Module : uint8_t { None, NightVision, Thermal, NatoSight, SovietSight, NatoNight, SovietNight };
// Those in a red dot's place, those of them with a tube and no thermal core, and what has a tube at all, and so no modes to switch.
constexpr bool IsSight(Module module) { return module >= Module::NatoSight; }
constexpr bool IsNight(Module module) { return module >= Module::NatoNight; }
constexpr bool IsTube(Module module) { return module == Module::NightVision || IsNight(module); }
constexpr bool IsSoviet(Module module) { return module == Module::SovietSight || module == Module::SovietNight; }

enum class Mode : uint8_t { NightVision, Thermal, Fusion };

// Thermal pictures, in the order the next mode key steps through them.
enum class Palette : uint8_t { WhiteHot, BlackHot, RedHot, Ironbow, Count };

// How a device gives its wearer away to others, as in life. A passive thermal imager gives off nothing.
struct Emission {
    float illuminator;     // metres an active infrared lamp is seen from by the naked eye, 0 for none
    float illuminatorCone; // its full angle, radians
    float eyeGlow;         // metres the eyepieces' light on the face is seen from, at full night
};

struct Spec {
    const char* id;    // the shop item's name, as the player's CEconomyComponent records it
    const char* item;  // the row's id in Inventory Overhaul's Items
    const char* label; // in the picker
    uint8_t modes;     // bits by Mode
    uint8_t tubes;     // round pictures: 1 shared by both eyes, 2 overlapping
    // The picture tube.
    float fieldOfView; // degrees
    float lines;       // resolution over the picture's height
    float gain;
    float noise;       // scintillation, 0 to 1
    float bloom;       // halo round lights, 0 to 1
    float distortion;  // barrel, 0 to 1
    float blemish;     // black spots and fixed pattern, 0 to 1
    float phosphor[3]; // linear RGB
    // The thermal core; 0 where there is none.
    float thermalWidth, thermalHeight; // pixels
    float thermalRate;                 // frames a second
    float thermalNoise;                // 0 to 1
    Emission emission;
};

constexpr uint8_t Has(Mode mode) { return static_cast<uint8_t>(1u << static_cast<uint32_t>(mode)); }

// The figures' sources are in docs/devices.md.
inline constexpr std::array<Spec, kDevices> kSpecs = {{
    {"nvg gen1", "NightVision.PNV-57E", "PNV-57E", Has(Mode::NightVision), 2, 35, 450, 0.35f, 0.50f, 0.9f, 0.6f, 0.7f, {0.55f, 1.0f, 0.05f}, 0, 0, 0, 0, {40, 0.70f, 8}},
    {"nvg gen2", "NightVision.PVS-5", "AN/PVS-5", Has(Mode::NightVision), 2, 40, 600, 0.55f, 0.42f, 0.6f, 0.15f, 0.4f, {0.55f, 1.0f, 0.05f}, 0, 0, 0, 0, {5, 0.70f, 3}},
    {"nvg gen3", "NightVision.PVS-7", "AN/PVS-7D", Has(Mode::NightVision), 1, 40, 1040, 0.85f, 0.20f, 0.38f, 0.08f, 0.15f, {0.34f, 1.0f, 0.05f}, 0, 0, 0, 0, {5, 0.70f, 6}},
    {"nvg gen3 dual", "NightVision.PVS-15", "AN/PVS-15", Has(Mode::NightVision), 2, 40, 1180, 1.0f, 0.12f, 0.2f, 0.04f, 0.05f, {0.34f, 1.0f, 0.05f}, 0, 0, 0, 0, {5, 0.70f, 4}},
    {"thermal low", "NightVision.X200xp", "Thermal X200xp", Has(Mode::Thermal), 1, 32, 0, 0, 0, 0, 0.1f, 0, {1, 1, 1}, 160, 120, 9, 0.5f, {0, 0, 0}},
    {"thermal high", "NightVision.Renegade-320", "Renegade-320", Has(Mode::Thermal), 1, 50, 0, 0, 0, 0, 0.05f, 0, {1, 1, 1}, 320, 240, 30, 0.22f, {0, 0, 0}},
    {"nvg fusion", "NightVision.PSQ-20", "AN/PSQ-20", static_cast<uint8_t>(Has(Mode::NightVision) | Has(Mode::Thermal) | Has(Mode::Fusion)), 1, 38, 1120, 1.0f, 0.12f, 0.2f, 0.04f, 0.04f, {0.34f, 1.0f, 0.05f}, 320, 240, 30, 0.15f, {5, 0.70f, 4}},
}};
constexpr const Spec& SpecOf(Device device) { return kSpecs[static_cast<size_t>(device)]; }

// Which of its buttons and knobs: the modes', or the only one there is; what turns the brightness up, and down where that is another;
// and the button for the mode before, where that is not the modes' knob turned back.
enum Part : int { kModes, kUp, kDown, kBack, kParts };

// One of them, as art/devices.py has it: a rubber button on top, or a knob on the right side or facing ahead. Metres from between the
// wearer's eyes: right, ahead, up.
struct Control {
    bool knob;
    float at[3], out[3]; // where a finger meets it, and which way it stands out
    // As the wearer sees it himself, beside the picture, which is wider with two tubes and would show it: where, and how far it is
    // turned to him, an axis times its angle.
    float own[3], turned[3];
};
constexpr Control ControlOf(Device device, int part = kModes) {
    if (part == kUp && device == Device::ThermalLow) {
        return {true, {0.0805f, 0.0383f, 0}, {0.834f, -0.552f, 0}, {0.080f, 0.105f, -0.004f}, {0, 0, 0.135f}};
    }
    if (part != kModes && device == Device::ThermalHigh) {
        return part == kUp     ? Control{false, {-0.0011f, 0.040f, 0.0294f}, {-0.707f, 0, 0.707f}, {-0.090f, 0.107f, -0.004f}, {1.107f, 0.373f, 0.576f}}
               : part == kBack ? Control{false, {-0.0011f, 0.057f, 0.0294f}, {-0.707f, 0, 0.707f}, {-0.094f, 0.113f, 0.012f}, {1.107f, 0.373f, 0.576f}}
                               : Control{false, {-0.0011f, 0.0655f, 0.0294f}, {-0.707f, 0, 0.707f}, {-0.096f, 0.116f, 0.020f}, {1.107f, 0.373f, 0.576f}};
    }
    if (part != kModes && device == Device::Fusion) {
        return {true, {0.0702f, 0.074f, 0.033f}, {1, 0, 0}, {0.0766f, 0.1022f, 0.0230f}, {0, 0, -0.450f}};
    }
    if (part == kBack && device == Device::ThermalLow) {
        return {false, {0.018f, 0.100f, 0.026f}, {0, -0.158f, 0.987f}, {-0.100f, 0.110f, 0.004f}, {1.15f, 0, 0}};
    }
    return device == Device::ThermalLow    ? Control{false, {0.032f, 0.100f, 0.026f}, {0, -0.158f, 0.987f}, {-0.086f, 0.110f, 0.004f}, {1.15f, 0, 0}}
           : device == Device::ThermalHigh ? Control{false, {-0.0011f, 0.0485f, 0.0294f}, {-0.707f, 0, 0.707f}, {-0.092f, 0.110f, 0.004f}, {1.107f, 0.373f, 0.576f}}
           : device == Device::Gen1        ? Control{true, {0.076f, 0.048f, 0.004f}, {1, 0, 0}, {0.099f, 0.108f, -0.004f}, {0, 0, -0.450f}}
           : device == Device::Gen2        ? Control{true, {0, 0.064f, -0.017f}, {0, 1, 0}, {0.122f, 0.124f, -0.005f}, {0, 0, -2.021f}}
           : device == Device::Gen3        ? Control{true, {-0.0475f, 0.091f, 0.002f}, {-0.305f, 0.952f, 0}, {0.083f, 0.105f, -0.004f}, {0, 0, -2.331f}}
           : device == Device::Gen3Dual    ? Control{true, {0, 0.0865f, 0.017f}, {0, 1, 0}, {0.119f, 0.122f, -0.005f}, {0, 0, -2.021f}}
                                           : Control{true, {0.072f, 0.078f, 0.006f}, {1, 0, 0}, {0.080f, 0.105f, -0.004f}, {0, 0, -0.450f}};
}

// Which piece of housing it is on, as the wearer sees them: there is one, but the X200xp's brightness is too far from its buttons.
constexpr int PieceOf(Device device, int part) { return device == Device::ThermalLow && part == kUp; }

// The same of what is on a gun, from its model's own middle: one knob on the left of what has a tube, the gain's or the reticle's light,
// and three keys on top of the others.
constexpr Control ControlOf(Module module, int part = kModes) {
    if (part != kModes && !IsTube(module)) {
        const bool up = part == kUp;
        return module == Module::Thermal   ? Control{false, {up ? 0.012f : 0.0f, 0.0155f, 0.0246f}, {0, 0, 1}, {}, {1.3f, -0.2f, 0.5f}}
               : module == Module::NatoSight ? Control{false, {0.0068f, up ? -0.0268f : -0.0412f, 0.0221f}, {0, 0, 1}, {}, {}}
                                             : Control{false, {up ? 0.0086f : -0.0086f, -0.020f, 0.0227f}, {0, 0, 1}, {}, {}};
    }
    return module == Module::NightVision ? Control{true, {-0.0273f, 0.020f, 0.002f}, {-1, 0, 0}, {}, {0, -0.137f, 3.139f}}
           : module == Module::NatoNight ? Control{true, {-0.0303f, -0.047f, -0.0134f}, {-1, 0, 0}, {}, {0, -0.137f, 3.139f}}
           : module == Module::SovietNight ? Control{true, {-0.0209f, -0.017f, -0.025f}, {-1, 0, 0}, {}, {0, -0.137f, 3.139f}}
           : module == Module::Thermal   ? Control{false, {-0.012f, 0.0155f, 0.0246f}, {0, 0, 1}, {}, {1.3f, -0.2f, 0.5f}}
           : module == Module::NatoSight ? Control{false, {-0.0062f, -0.034f, 0.0223f}, {0, 0, 1}, {}, {}}
                                         : Control{false, {0, -0.0404f, 0.0232f}, {0, 0, 1}, {}, {}};
}

inline constexpr const char* kModuleIds[] = {"", "nvg scope module", "thermal scope module", "nato thermal sight", "soviet thermal sight", "nato night sight", "soviet night sight"};

// The sights, the first from Module::NatoSight on.
struct SightSpec {
    const char* prompt;
    float lines;          // of the thermal core, on a display 4 to 3
    float rate;           // frames a second
    float noise;          // 0 to 1
    uint32_t body, glass; // how many triangles its model has of each, by which its draw is known
};
inline constexpr SightSpec kSights[] = {{"4  Sight: AN/PAS-23 thermal", 240, 30, 0.25f, 3414, 116}, {"4  Sight: Katran-2 thermal", 120, 25, 0.4f, 4895, 96},
                                       {"4  Sight: AN/PVS-17B night vision", 0, 0, 0, 6379, 96}, {"4  Sight: 1PN93-1 night vision", 0, 0, 0, 5706, 96}};
constexpr const SightSpec& SightOf(Module module) { return kSights[static_cast<size_t>(module) - static_cast<size_t>(Module::NatoSight)]; }

}
