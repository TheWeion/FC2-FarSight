// The goggles seen by their wearer as they swing down: the models made in Blender, drawn over the picture.
#pragma once

#include "devices.h"

struct IDirect3DDevice9;

namespace NightVision::Goggles {

// The render thread's, called by Screen with the whole back buffer as target. `light` is how bright the scene is.
void Draw(IDirect3DDevice9* device, unsigned width, unsigned height, Device worn, float lowered, float light);
void Reset();

}
