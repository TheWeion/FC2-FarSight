#include "scope_model.h"

#include "attachment.h"
#include "worn_pose.h"

namespace {
    constexpr const char* kArchetypes[] = {nullptr, "NightVision.ScopeModuleNV", "NightVision.ScopeModuleThermal",
                                           "NightVision.ThermalSightNato", "NightVision.ThermalSightSoviet",
                                           "NightVision.NightSightNato", "NightVision.NightSightSoviet"};
    constexpr const char* kSwitches[][NightVision::kParts] = {
        {},
        {"NightVision.ScopeModuleNV_switch"},
        {"NightVision.ScopeModuleThermal_switch", "NightVision.ScopeModuleThermal_up", "NightVision.ScopeModuleThermal_down"},
        {"NightVision.ThermalSightNato_switch", "NightVision.ThermalSightNato_up", "NightVision.ThermalSightNato_down"},
        {"NightVision.ThermalSightSoviet_switch", "NightVision.ThermalSightSoviet_up", "NightVision.ThermalSightSoviet_down"},
        {"NightVision.NightSightNato_switch"},
        {"NightVision.NightSightSoviet_switch"}};
    NightVision::Attachment g_attachment, g_switch[NightVision::kParts];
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

void NightVision::Scope::ShowSwitches(uint8_t* gun, Module module, const float (&at)[3], const Turning& worked) {
    for (int part = 0; part < kParts; part++) {
        const auto [turns, press] = worked.Seen(part);
        float matrix[16];
        Worn::Pressed(ControlOf(module, part), turns, press, matrix, {0, 0, 0});
        for (int i = 0; i < 3; i++) {
            matrix[12 + i] += at[i];
        }
        if (uint8_t* entity = g_switch[part].Show(gun, kSwitches[static_cast<size_t>(module)][part], Attachment::kRoot, matrix)) {
            Attachment::DrawAs(gun, entity);
        }
    }
}

void NightVision::Scope::ForgetModel() {
    g_attachment.Forget();
    for (Attachment& one : g_switch) {
        one.Forget();
    }
}
