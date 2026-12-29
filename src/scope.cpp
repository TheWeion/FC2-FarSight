#include "scope.h"

namespace NightVision::Scope {
bool Install() { return true; }
void Tick() {}
void Unload() {}
Screen::Lens Lens() { return {}; }
}
