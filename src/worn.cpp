#include "worn.h"

#include "attachment.h"
#include "player.h"
#include "worn_data.h"
#include "worn_pose.h"

#include <iterator>
#include <string>
#include <utility>

namespace {
    using namespace NightVision;

    // tools/make_layer.py's archetypes, by Device.
    struct Models {
        const char* band;
        const char* optic;
    };
    constexpr Models kModels[] = {
        {"NightVision.Worn_pnv57e_band", "NightVision.Worn_pnv57e_optic"},
        {"NightVision.Worn_pvs5_band", "NightVision.Worn_pvs5_optic"},
        {"NightVision.Worn_pvs7_band", "NightVision.Worn_pvs7_optic"},
        {"NightVision.Worn_pvs15_band", "NightVision.Worn_pvs15_optic"},
        {"NightVision.Worn_thermal160_band", "NightVision.Worn_thermal160_optic"},
        {"NightVision.Worn_thermal320_band", "NightVision.Worn_thermal320_optic"},
        {"NightVision.Worn_psq20_band", "NightVision.Worn_psq20_optic"},
    };
    static_assert(std::size(kModels) == kDevices && std::size(Worn::kHinges) == kDevices);
    constexpr uint32_t kHeadBone = FCSE::Crc32("Head");

    Attachment g_band, g_optic;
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

    void UpdateOn(uint8_t* player, const uint8_t* pawn, Device wearing, float lowered) {
        const bool seen = wearing != kNone && pawn != nullptr && !Player::FirstPerson(pawn);
        // Made only once he is seen from outside, and from then on hidden, not unmade, as he looks through his own eyes.
        const bool made = seen || (wearing != kNone && pawn != nullptr && g_band.Entity() != nullptr);
        const Worn::Wearer* wearer = made ? WearerOf(pawn) : nullptr;
        if (wearer == nullptr) {
            player = nullptr;
        }
        const size_t index = player != nullptr ? static_cast<size_t>(wearing) : 0;
        const Models models = player != nullptr ? kModels[index] : Models{};
        const Worn::Hinge& hinge = Worn::kHinges[index];
        float band[16] = {}, optic[16] = {};
        if (wearer != nullptr) {
            Worn::Shifted(Worn::kHead, wearer->shift, band);
            Worn::OpticMatrix(hinge.place, hinge.up, hinge.lift, band, lowered, optic);
        }
        Show(g_band, player, models.band, band, seen);
        Show(g_optic, player, models.optic, optic, seen);
    }
}

bool NightVision::Worn::Install() { return Attachment::Install(); }

void NightVision::Worn::Update(Device wearing, float lowered) {
    uint8_t* player = Player::Entity();
    UpdateOn(player, player != nullptr ? Player::Pawn(player) : nullptr, wearing, lowered);
}

void NightVision::Worn::Unload() {
    g_band.Forget();
    g_optic.Forget();
}
