// What the frame shows of the scope modules.
#pragma once

#include "screen.h"

struct IDirect3DSurface9;

namespace NightVision::Scope {

bool InstallFrame();
// The module on the gun in hand's scope, or the sight on it. From the game thread.
void SetFitted(Module module);
Module FittedNow();
// How worn that sight looks: WearOf, in src/scope_rules.h.
void SetWorn(int worn);

// The render thread's, as the picture is finished: the lens as this very frame drew it, with a module or without. Scope::Lens() is the
// last finished frame's, for the game thread.
Screen::Lens FrameLens();
Screen::Lens LastLens();

// The screen of the sight on the gun in hand, told as its model is drawn (src/scope_rules.h, PlaceScreen), and as this frame
// has it; null when it cannot be seen. Its aim is Aiming Overhaul's dot, the last frame's until this one's is drawn, or where a gun held
// aside points. `scale` is the world's, as in PointWithGun.
struct Window;
bool SightDrawn(const float (&view)[4][4], const float (&model)[3][4], const float (&scale)[2], float width, float height);
const Window* FrameWindow(Module& sight);

// Between a call with a surface and one with null, both the render thread's, the reticle Aiming Overhaul draws goes there with
// its cover in alpha, and not on the frame; a holographic sight's dot, which is light and not heat, goes nowhere. True when one has come since the last call.
bool CatchReticle(IDirect3DSurface9* into);

// The line to draw under the selector's own hint while it is open: the key and what is fitted; null for none.
// From any thread.
const char* Prompt();

}
