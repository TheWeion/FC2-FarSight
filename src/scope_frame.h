// What the frame shows of the scope modules.
#pragma once

#include "screen.h"

struct IDirect3DSurface9;

namespace NightVision::Scope {

bool InstallFrame();
// The module on the gun in hand's scope, or the thermal sight on it. From the game thread.
void SetFitted(Module module);
Module FittedNow();

// The render thread's, as the picture is finished: the lens as this very frame drew it, with a module or without. Scope::Lens() is the
// last finished frame's, for the game thread.
Screen::Lens FrameLens();
Screen::Lens LastLens();

// The window of the thermal sight on the gun in hand as Aiming Overhaul has just placed it, or null when it shows none.
struct Window;
const Window* FrameWindow(Module& sight);

// Between a call with a surface and one with null, both the render thread's, the reticle Aiming Overhaul draws goes there with
// its cover in alpha, and not on the frame; a holographic sight's dot, which is light and not heat, goes nowhere. True when one has come since the last call.
bool CatchReticle(IDirect3DSurface9* into);

// The line to draw under the selector's own hint while it is open: the key and what is fitted; null for none.
// From any thread.
const char* Prompt();

}
