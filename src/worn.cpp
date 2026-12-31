#include "worn.h"

#include "attachment.h"
#include "handling.h"
#include "player.h"
#include "worn_data.h"
#include "worn_pose.h"

#include <cmath>
#include <iterator>
#include <string>
#include <utility>

namespace {
    using namespace NightVision;

    // tools/make_layer.py's archetypes, by Device.
    struct Models {
        const char* band;
        const char* optic;
        const char* control[kParts]; // by Part
        const char* own[2];          // the piece of housing its wearer sees with each, where that is not the first's
    };
    constexpr Models kModels[] = {
        {"NightVision.Worn_pnv57e_band",
         "NightVision.Worn_pnv57e_optic",
         {"NightVision.Worn_pnv57e_switch"},
         {"NightVision.Worn_pnv57e_mount"}},
        {"NightVision.Worn_pvs5_band",
         "NightVision.Worn_pvs5_optic",
         {"NightVision.Worn_pvs5_switch"},
         {"NightVision.Worn_pvs5_mount"}},
        {"NightVision.Worn_pvs7_band",
         "NightVision.Worn_pvs7_optic",
         {"NightVision.Worn_pvs7_switch"},
         {"NightVision.Worn_pvs7_mount"}},
        {"NightVision.Worn_pvs15_band",
         "NightVision.Worn_pvs15_optic",
         {"NightVision.Worn_pvs15_switch"},
         {"NightVision.Worn_pvs15_mount"}},
        {"NightVision.Worn_thermal160_band",
         "NightVision.Worn_thermal160_optic",
         {"NightVision.Worn_thermal160_switch", "NightVision.Worn_thermal160_dial", nullptr, "NightVision.Worn_thermal160_prev"},
         {"NightVision.Worn_thermal160_mount", "NightVision.Worn_thermal160_rest"}},
        {"NightVision.Worn_thermal320_band",
         "NightVision.Worn_thermal320_optic",
         {"NightVision.Worn_thermal320_switch", "NightVision.Worn_thermal320_dial", "NightVision.Worn_thermal320_dim", "NightVision.Worn_thermal320_prev"},
         {"NightVision.Worn_thermal320_mount"}},
        {"NightVision.Worn_psq20_band",
         "NightVision.Worn_psq20_optic",
         {"NightVision.Worn_psq20_switch", "NightVision.Worn_psq20_dial"},
         {"NightVision.Worn_psq20_mount"}},
    };
    static_assert(std::size(kModels) == kDevices && std::size(Worn::kHinges) == kDevices);
    constexpr float kView[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    constexpr uint32_t kHeadBone = FCSE::Crc32("Head"), kCameraBone = FCSE::Crc32("Camera");

    Attachment g_band, g_optic, g_control[kParts];
    Attachment g_own[2], g_ownControl[kParts];
    Attachment g_heldBand, g_heldOptic; // on their way between the bag and his head, as he sees them
    float g_working = 0.0f, g_wide = 0.0f;
    bool g_told = false;
    constexpr ptrdiff_t kFieldOfView = 0x108; // of the first person's camera, as it is now: a seat's, or zoomed; in radians
    bool g_warned = false;

    // The graphic component's models and how many, and through a model its geometry's path, as its CRC-32.
    constexpr ptrdiff_t kModelList = 0x30, kModelCount = 0x34, kHelper = 0x34, kGeometry = 0x10, kPath = 0x1C;

    bool IsOf(uint32_t path, const std::string& wearer) {
        const std::string start = "graphics\\actors\\buddy_" + wearer + "\\" + wearer;
        return path == FCSE::Crc32((start + ".xbg").c_str()) || path == FCSE::Crc32((start + "_avatar.xbg").c_str());
    }

    constexpr Worn::Wearer kUnknown = {"", {}};

    // Who the player is, for how far his brow is from the models'; null until his body is loaded.
    const Worn::Wearer* WearerOf(const uint8_t* pawn) {
        static uint32_t last = 0;
        static const Worn::Wearer* wearer = nullptr;
        const auto* graphic = Field<const uint8_t*>(Player::Data(pawn), Player::kGraphic);
        const uint32_t count = graphic != nullptr ? Field<uint32_t>(graphic, kModelCount) : 0;
        uint32_t path = 0;
        for (uint32_t i = 0; i < count && path == 0; i++) {
            const auto* model = Field<const uint8_t* const*>(graphic, kModelList)[i];
            const auto* helper = model != nullptr ? Field<const uint8_t*>(model, kHelper) : nullptr;
            const auto* geometry = helper != nullptr ? Field<const uint8_t*>(helper, kGeometry) : nullptr;
            path = geometry != nullptr ? Field<uint32_t>(geometry, kPath) : 0;
        }
        if (path != 0 && path != last) {
            last = path;
            const auto* known = std::find_if(std::begin(Worn::kWearers), std::end(Worn::kWearers),
                                             [&](const Worn::Wearer& one) { return IsOf(path, one.model); });
            wearer = known != std::end(Worn::kWearers) ? known : &kUnknown;
            if (wearer == &kUnknown && !std::exchange(g_warned, true)) {
                FCSE::Logf("worn: no fit for the player's model %08X, so the goggles may stand off his brow", path);
            }
        }
        return path != 0 ? wearer : nullptr;
    }

    void Show(Attachment& attachment, uint8_t* player, const char* archetype, const float (&matrix)[16], bool seen) {
        if (uint8_t* entity = attachment.Show(player, archetype, kHeadBone, matrix)) {
            Attachment::SetVisible(entity, seen);
        }
    }

    // Beside his picture, and as close to the eye as the hand that works it.
    // With the world his arms are drawn in its view, against the 75 degrees of the other. A wide screen widens both alike, and the scene
    // camera's is that already, so it must not be taken: that put the housing at the screen's edge.
    float WideOf(uint8_t* player) {
        const uint8_t* camera = Attachment::Near(player) ? nullptr : Player::Camera();
        const float angle = camera != nullptr ? Field<float>(camera, kFieldOfView) : 0.0f;
        const float wide = angle > 0.2f && angle < 2.8f ? std::tan(0.5f * angle) / 0.7673f : 0.0f; // else another camera, which has none there
        if (wide > 0.0f && !std::exchange(g_told, true)) {
            FCSE::Logf("goggles: his arms are drawn with the world, %.2f times as wide as with a gun in hand", static_cast<double>(wide));
        }
        return wide;
    }

    void ShowOwn(Attachment& attachment, uint8_t* player, const char* archetype, const float (&matrix)[16], bool seen) {
        if (uint8_t* entity = attachment.Show(player, archetype, kCameraBone, matrix)) {
            if (seen) {
                Attachment::DrawAs(player, entity);
            } else {
                Attachment::SetVisible(entity, false);
            }
        }
    }

    void UpdateOn(uint8_t* player, const uint8_t* pawn, const Controls& controls) {
        const bool worn = controls.wearing != kNone && pawn != nullptr;
        const bool own = worn && Player::FirstPerson(pawn), seen = worn && !own;
        const Models models = worn ? kModels[static_cast<size_t>(controls.wearing)] : Models{};
        float pressed[kParts][16], ownMount[16];
        g_wide = own ? WideOf(player) : 0.0f;
        Worn::Own(ControlOf(controls.wearing, controls.part), g_wide, ownMount);
        // Made as he puts the pair on, to be there when he reaches for it.
        g_working = own ? controls.across : 0.0f;
        for (int i = 0; i < kParts; i++) {
            const auto [turns, press] = controls.Seen(i);
            Worn::Pressed(ControlOf(controls.wearing, i), turns, press, pressed[i]);
            float ownControl[16];
            ArmPose::Times(pressed[i], ownMount, ownControl);
            // All on the one piece of housing are seen on it.
            const int piece = PieceOf(controls.wearing, controls.part);
            if (i < static_cast<int>(std::size(g_own))) {
                ShowOwn(g_own[i], player, models.own[i], ownMount, g_working > 0.0f && i == piece);
            }
            ShowOwn(g_ownControl[i], player, models.control[i], ownControl, g_working > 0.0f && PieceOf(controls.wearing, i) == piece);
        }

        // In the bag nothing of them is seen. Made as soon as the hand goes for them.
        const bool out = controls.stow > 0.0f && controls.stow < 1.0f;
        const Worn::Hinge& hinge = Worn::kHinges[worn ? static_cast<size_t>(controls.wearing) : 0];
        const ArmPose::Manner& manner = HandlingOf(controls.wearing).manner;
        const bool held = own && (controls.stow > 0.0f || (controls.down && controls.chosen != controls.wearing));
        float heldBand[16] = {}, heldOptic[16] = {};
        Worn::Seen(heldBand);
        Worn::OpticMatrix(hinge.place, hinge.up, hinge.lift, heldBand, 0.0f, heldOptic);
        Worn::Carried(kView, manner, controls.stow, heldBand);
        Worn::Carried(kView, manner, controls.stow, heldOptic);
        ShowOwn(g_heldBand, held ? player : nullptr, models.band, heldBand, out);
        ShowOwn(g_heldOptic, held ? player : nullptr, models.optic, heldOptic, out);

        // Made only once he is seen from outside, and from then on hidden, not unmade, as he looks through his own eyes.
        const bool made = seen || (worn && g_band.Entity() != nullptr);
        const Worn::Wearer* wearer = made ? WearerOf(pawn) : nullptr;
        if (wearer == nullptr) {
            player = nullptr;
        }
        float band[16] = {}, optic[16] = {}, switched[kParts][16] = {};
        if (wearer != nullptr) {
            Worn::Shifted(Worn::kHead, wearer->shift, band);
            Worn::OpticMatrix(hinge.place, hinge.up, hinge.lift, band, controls.lowered, optic);
            float eyes[16];
            Worn::Eyes(wearer->shift, eyes);
            Worn::Carried(eyes, manner, controls.stow, band);
            Worn::Carried(eyes, manner, controls.stow, optic);
            for (int i = 0; i < kParts; i++) {
                ArmPose::Times(pressed[i], optic, switched[i]);
            }
        }
        const bool there = seen && controls.stow < 1.0f;
        Show(g_band, player, models.band, band, there);
        Show(g_optic, player, models.optic, optic, there);
        for (int i = 0; i < kParts; i++) {
            Show(g_control[i], player, models.control[i], switched[i], there);
        }
    }
}

bool NightVision::Worn::Install() { return Attachment::Install(); }

void NightVision::Worn::Update(const Controls& controls) {
    uint8_t* player = Player::Entity();
    UpdateOn(player, player != nullptr ? Player::Pawn(player) : nullptr, controls);
}

float NightVision::Worn::Working() { return g_working; }

float NightVision::Worn::Wide() { return g_wide; }

std::array<const uint8_t*, 8> NightVision::Worn::OwnBindings() {
    return {g_own[0].Binding(), g_own[1].Binding(), g_ownControl[0].Binding(), g_ownControl[1].Binding(), g_ownControl[2].Binding(), g_ownControl[3].Binding(), g_heldBand.Binding(), g_heldOptic.Binding()};
}

bool NightVision::Worn::Eyes(const uint8_t* pawn, Device device, float (&eyes)[16], ArmPose::Housing& housing) {
    const Wearer* wearer = device != kNone ? WearerOf(pawn) : nullptr;
    if (wearer == nullptr) {
        return false;
    }
    Eyes(wearer->shift, eyes);
    housing = HousingOf(kHinges[static_cast<size_t>(device)]);
    return true;
}

void NightVision::Worn::Unload() {
    for (Attachment* one : {&g_band, &g_optic, &g_control[0], &g_control[1], &g_control[2], &g_control[3], &g_own[0], &g_own[1], &g_ownControl[0], &g_ownControl[1], &g_ownControl[2], &g_ownControl[3], &g_heldBand, &g_heldOptic}) {
        one->Forget();
    }
    g_working = g_wide = 0.0f;
}
