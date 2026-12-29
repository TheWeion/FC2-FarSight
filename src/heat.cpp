#include "heat.h"

namespace NightVision::Heat {
bool Install() { return true; }
void Want(bool) {}
void PassEnded(IDirect3DDevice9*) {}
void Reset() {}
IDirect3DTexture9* Texture() { return nullptr; }
}
