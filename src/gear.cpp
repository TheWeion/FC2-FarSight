#include "gear.h"

namespace NightVision::Gear {
namespace { bool g_all = false; }
bool Install() { return true; }
void Tick() {}
void Unload() {}
uint32_t Carried() { return g_all ? (1u << kDevices) - 1 : 0; }
bool Owns(Module) { return g_all; }
bool Drop(Device) { return false; }
void SetUnlockAll(bool on) { g_all = on; }
}
