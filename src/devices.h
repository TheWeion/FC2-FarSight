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

// What is fitted to a gun's magnifying scope.
enum class Module : uint8_t { None, NightVision, Thermal };

enum class Mode : uint8_t { NightVision, Thermal, Fusion };

// Thermal pictures, in the order the palette key steps through them.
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
    {"nvg gen1", "NightVision.PNV-57E", "PNV-57E", Has(Mode::NightVision), 2, 35, 420, 0.35f, 0.55f, 0.9f, 0.6f, 0.7f, {0.35f, 1.0f, 0.30f}, 0, 0, 0, 0, {25, 0.70f, 8}},
    {"nvg gen2", "NightVision.PVS-5", "AN/PVS-5", Has(Mode::NightVision), 2, 40, 560, 0.55f, 0.40f, 0.6f, 0.35f, 0.4f, {0.30f, 1.0f, 0.35f}, 0, 0, 0, 0, {4, 0.70f, 6}},
    {"nvg gen3", "NightVision.PVS-7", "AN/PVS-7D", Has(Mode::NightVision), 1, 40, 900, 0.8f, 0.22f, 0.35f, 0.15f, 0.15f, {0.40f, 1.0f, 0.40f}, 0, 0, 0, 0, {4, 0.70f, 4}},
    {"nvg gen3 dual", "NightVision.PVS-15", "AN/PVS-15", Has(Mode::NightVision), 2, 40, 1150, 1.0f, 0.12f, 0.2f, 0.08f, 0.05f, {0.45f, 1.0f, 0.45f}, 0, 0, 0, 0, {4, 0.70f, 3}},
    {"thermal low", "NightVision.Thermal-160", "Thermal 160", Has(Mode::Thermal), 1, 32, 0, 0, 0, 0, 0.1f, 0, {1, 1, 1}, 160, 120, 9, 0.5f, {0, 0, 0}},
    {"thermal high", "NightVision.Thermal-320", "Thermal 320", Has(Mode::Thermal), 1, 40, 0, 0, 0, 0, 0.05f, 0, {1, 1, 1}, 320, 240, 30, 0.2f, {0, 0, 0}},
    {"nvg fusion", "NightVision.PSQ-20", "AN/PSQ-20", static_cast<uint8_t>(Has(Mode::NightVision) | Has(Mode::Thermal) | Has(Mode::Fusion)), 1, 38, 1150, 1.0f, 0.10f, 0.18f, 0.05f, 0.04f, {0.45f, 1.0f, 0.45f}, 320, 240, 30, 0.15f, {4, 0.70f, 3}},
}};
constexpr const Spec& SpecOf(Device device) { return kSpecs[static_cast<size_t>(device)]; }

inline constexpr const char* kModuleIds[] = {"", "nvg scope module", "thermal scope module"};

}
