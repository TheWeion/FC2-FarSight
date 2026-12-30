// What the frame shows of the scope modules.
#pragma once

#include "screen.h"

namespace NightVision::Scope {

bool InstallFrame();
// The module on the gun in hand's scope. From the game thread.
void SetFitted(Module module);

// The render thread's, as the picture is finished: the lens as this very frame drew it, with a module or without. Scope::Lens() is the
// last finished frame's, for the game thread.
Screen::Lens FrameLens();
Screen::Lens LastLens();

// The line to draw under the selector's own hint while it is open: the key and what is fitted; null for none.
// From any thread.
const char* Prompt();

}
