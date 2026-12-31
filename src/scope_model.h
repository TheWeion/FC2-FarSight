// The module or sight seen on the gun: a model of the layer's, put on the gun's own while it is in the player's hands.
#pragma once

#include "controls.h"
#include "fcse_api.h"

#include <cstdint>

namespace NightVision::Scope {

// The parts of a sight's model, one of each for each state it may be in: itself, and what it stands on, by Foot::kind.
inline constexpr uint32_t kBodyParts[] = {FCSE::Crc32("BODY_LOD0"), FCSE::Crc32("BODY1_LOD0"), FCSE::Crc32("BODY2_LOD0"), FCSE::Crc32("BODY3_LOD0")};
inline constexpr uint32_t kFootParts[][4] = {
    {FCSE::Crc32("RAIL_LOD0"), FCSE::Crc32("RAIL1_LOD0"), FCSE::Crc32("RAIL2_LOD0"), FCSE::Crc32("RAIL3_LOD0")},
    {FCSE::Crc32("LOW_LOD0"), FCSE::Crc32("LOW1_LOD0"), FCSE::Crc32("LOW2_LOD0"), FCSE::Crc32("LOW3_LOD0")},
    {FCSE::Crc32("HIGH_LOD0"), FCSE::Crc32("HIGH1_LOD0"), FCSE::Crc32("HIGH2_LOD0"), FCSE::Crc32("HIGH3_LOD0")}};

bool InstallModel();
// Once a frame on the game thread: `module` on the entity `gun`, its own origin at `at` in the gun's model space, metres: a
// module's back, or the middle of the window a sight stands in for. None, or a null gun, takes it off. Its entity, or null until it is there.
uint8_t* ShowModel(uint8_t* gun, Module module, const float (&at)[3]);
// Its buttons or knob, which move by themselves.
void ShowSwitches(uint8_t* gun, Module module, const float (&at)[3], const Turning& worked);
// Lets go of all as the world, which frees it, unloads.
void ForgetModel();

}
