#include "scope_model.h"

#include "arm_pose.h"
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
    NightVision::Attachment g_attachment, g_switch[NightVision::kParts], g_theirs[2], g_probe;

    // The M249's cover, and what takes a place on the gun to one on that bone while it is shut.
    constexpr uint32_t kCover = FCSE::Crc32("CASING");
    constexpr float kToCover[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 0.163633f, 0, -0.144239f, 1};

    // `matrix` is in the gun's space.
    uint8_t* Hang(NightVision::Attachment& one, uint8_t* gun, const char* archetype, bool cover, const float (&matrix)[16]) {
        float on[16];
        NightVision::ArmPose::Times(matrix, kToCover, on);
        return cover ? one.Show(gun, archetype, kCover, on, true) : one.Show(gun, archetype, NightVision::Attachment::kRoot, matrix, true);
    }
}

bool NightVision::Scope::InstallModel() { return Attachment::Install(); }

uint8_t* NightVision::Scope::ShowModel(const Mount& mount) {
    const float matrix[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, mount.at[0], mount.at[1], mount.at[2], 1};
    uint8_t* entity = Hang(g_attachment, mount.gun, kArchetypes[static_cast<size_t>(mount.module)], mount.cover, matrix);
    if (entity != nullptr) {
        Attachment::DrawAs(mount.gun, entity);
    }
    return entity;
}

bool NightVision::Scope::ModelsThere() {
    constexpr float kAnywhere[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static const bool there = g_probe.Put(kArchetypes[1], kAnywhere) != nullptr;
    g_probe.Put(nullptr, kAnywhere);
    return there;
}

uint8_t* NightVision::Scope::ShowTheirs(uint8_t* gun, float back, bool fast) {
    return Hang(g_theirs[fast], gun, "NightVision.CoverOptics", !fast, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -back, 0, 1});
}

bool NightVision::Scope::SpaceOf(uint8_t* gun, bool cover, float (&space)[16]) {
    float bone[16];
    if (!cover) {
        return Attachment::Pose(gun, Attachment::kRoot, space);
    }
    if (!Attachment::Pose(gun, kCover, bone)) {
        return false;
    }
    ArmPose::Times(kToCover, bone, space);
    return true;
}

void NightVision::Scope::ShowSwitches(const Mount& mount, const Turning& worked) {
    for (int part = 0; part < kParts; part++) {
        const auto [turns, press] = worked.Seen(part);
        float matrix[16];
        Worn::Pressed(ControlOf(mount.module, part), turns, press, matrix, {0, 0, 0});
        for (int i = 0; i < 3; i++) {
            matrix[12 + i] += mount.at[i];
        }
        if (uint8_t* entity = Hang(g_switch[part], mount.gun, kSwitches[static_cast<size_t>(mount.module)][part], mount.cover, matrix)) {
            Attachment::DrawAs(mount.gun, entity);
        }
    }
}

void NightVision::Scope::ForgetModel() {
    g_attachment.Forget();
    g_theirs[0].Forget();
    g_theirs[1].Forget();
    for (Attachment& one : g_switch) {
        one.Forget();
    }
}
