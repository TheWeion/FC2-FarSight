// The module or sight seen on the gun: a model of the layer's, put on the gun's own while it is in the player's hands.
#pragma once

#include "fcse_api.h"
#include "scope.h"

#include <cstdint>

namespace NightVision::Scope {

// The parts of a sight's model, one of each for each state it may be in: itself, and what it stands on, by Foot::kind.
inline constexpr uint32_t kBodyParts[] = {FCSE::Crc32("BODY_LOD0"), FCSE::Crc32("BODY1_LOD0"), FCSE::Crc32("BODY2_LOD0"), FCSE::Crc32("BODY3_LOD0")};
inline constexpr uint32_t kFootParts[][4] = {
    {FCSE::Crc32("RAIL_LOD0"), FCSE::Crc32("RAIL1_LOD0"), FCSE::Crc32("RAIL2_LOD0"), FCSE::Crc32("RAIL3_LOD0")},
    {FCSE::Crc32("LOW_LOD0"), FCSE::Crc32("LOW1_LOD0"), FCSE::Crc32("LOW2_LOD0"), FCSE::Crc32("LOW3_LOD0")},
    {FCSE::Crc32("HIGH_LOD0"), FCSE::Crc32("HIGH1_LOD0"), FCSE::Crc32("HIGH2_LOD0"), FCSE::Crc32("HIGH3_LOD0")},
    {FCSE::Crc32("WOOD_LOD0")},
    {FCSE::Crc32("TUBE_LOD0")}};

// Weapon Customization's own optics on such a cover, which it has fast to the gun: art of its own, under their names on the gun.
inline constexpr uint32_t kTheirDot = FCSE::Crc32("HOLO_LOD0"), kTheirScope = FCSE::Crc32("SCOPE_AR16_LOD0");

bool InstallModel();
// Once a frame on the game thread: the module's origin is its back, and a sight's the middle of the window it stands in for. None, or no
// gun, takes it off. Its entity, or null until it is there.
uint8_t* ShowModel(const Mount& mount);
// Its buttons or knob, which move by themselves.
void ShowSwitches(const Mount& mount, const Turning& worked);
// Whether the layer that has them is installed, told by asking for one: with a player there, and once for good.
bool ModelsThere();
// Theirs, as the cover of `gun` has them or, `fast` to it, the gun itself, so many metres farther back than on the gun, unseen until shown; a
// null gun takes them off.
uint8_t* ShowTheirs(uint8_t* gun, float back, bool fast);
// The gun's space in its skeleton's, by its root or by its cover.
bool SpaceOf(uint8_t* gun, bool cover, float (&space)[16]);
// Lets go of all as the world, which frees it, unloads.
void ForgetModel();

}
