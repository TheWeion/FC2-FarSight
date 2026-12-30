#include "scope_model.h"

#include "attachment.h"

namespace {
    constexpr const char* kArchetypes[] = {nullptr, "NightVision.ScopeModuleNV", "NightVision.ScopeModuleThermal",
                                           "NightVision.ThermalSightNato", "NightVision.ThermalSightSoviet"};
    NightVision::Attachment g_attachment;
}

bool NightVision::Scope::InstallModel() { return Attachment::Install(); }

uint8_t* NightVision::Scope::ShowModel(uint8_t* gun, Module module, const float (&at)[3]) {
    // The gun's root bone, whose space its model's is.
    const float matrix[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, at[0], at[1], at[2], 1};
    uint8_t* entity = g_attachment.Show(gun, kArchetypes[static_cast<size_t>(module)], Attachment::kRoot, matrix);
    if (entity != nullptr) {
        Attachment::DrawAs(gun, entity);
    }
    return entity;
}

void NightVision::Scope::ForgetModel() { g_attachment.Forget(); }
