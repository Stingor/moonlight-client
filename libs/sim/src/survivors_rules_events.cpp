#include <array>
#include <cstdint>
#include <span>

#include "ro/sim/survivors_content.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_rules.h"

#include "survivors_shipped.h"

namespace ro::sim::survivors {

namespace {

// ── LE DÉROULÉ DE LA PRAIRIE, ses élites, son coffre et ses plantes ─────────

constexpr std::uint16_t kSkeletonId = 1076;
constexpr std::uint16_t kWhisperId = 1179;
using enum EventKind;

// L'APRÈS-MIDI : cinq événements tirés de six.
constexpr std::array<EventRule, 1> kChonchonSwarm{{Part(kSwarm, kChonchonId, 24)}};
constexpr std::array<EventRule, 1> kPupaRing{{Part(kRing, kPupaId, 28, Cells(6))}};
constexpr std::array<EventRule, 1> kPoringPincer{{Part(kPincer, kPoringId, 24)}};
constexpr std::array<EventRule, 1> kHornetSwarm{{Part(kSwarm, kHornetId, 30)}};
// La nuée de voleurs : des Thief Bug qui fondent sur les gemmes.
constexpr std::array<EventRule, 1> kThiefBugSwarm{{Part(kSwarm, kThiefBugId, 14)}};
constexpr std::array<EventRule, 2> kSporeRound{{
    Part(kRing, kSporeId, 12, Cells(9)),
    Part(kRing, kSporeId, 12, Cells(6), kRoundTighteningMs),
}};
constexpr std::array<EventDraw, 6> kAfternoon{{
    {.from_ms = 60000, .to_ms = 120000, .parts = kChonchonSwarm},
    {.from_ms = 90000, .to_ms = 180000, .parts = kPupaRing},
    {.from_ms = 120000, .to_ms = 240000, .parts = kPoringPincer},
    {.from_ms = 210000, .to_ms = 300000, .parts = kHornetSwarm},
    {.from_ms = 240000, .to_ms = 360000, .parts = kThiefBugSwarm},
    {.from_ms = 330000, .to_ms = 400000, .parts = kSporeRound},
}};

// LE CRÉPUSCULE : deux de quatre.
constexpr std::array<EventRule, 1> kFamiliarSwarm{{Part(kSwarm, kFamiliarId, 40)}};
constexpr std::array<EventRule, 1> kGoblinRaid{{Part(kRaid, kGoblinId, 18)}};
// La charge de meute : un raid de loups.
constexpr std::array<EventRule, 1> kWolfRaid{{Part(kRaid, kWolfId, 18)}};
constexpr std::array<EventRule, 1> kSkeletonPincer{{Part(kPincer, kSkeletonId, 28)}};
constexpr std::array<EventDraw, 4> kDusk{{
    {.from_ms = 460000, .to_ms = 540000, .parts = kFamiliarSwarm},
    {.from_ms = 570000, .to_ms = 640000, .parts = kGoblinRaid},
    {.from_ms = 480000, .to_ms = 600000, .parts = kWolfRaid},
    {.from_ms = 460000, .to_ms = 630000, .parts = kSkeletonPincer},
}};

// LA NUIT : un de trois.
constexpr std::array<EventRule, 1> kGhoulRing{{Part(kRing, kGhoulId, 30, Cells(8))}};
constexpr std::array<EventRule, 2> kMummyRound{{
    Part(kRing, kMummyId, 16, Cells(10)),
    Part(kRing, kMummyId, 16, Cells(7), kRoundTighteningMs),
}};
constexpr std::array<EventRule, 1> kWhisperPincer{{Part(kPincer, kWhisperId, 24)}};
constexpr std::array<EventDraw, 3> kNight{{
    {.from_ms = 750000, .to_ms = 830000, .parts = kGhoulRing},
    {.from_ms = 700000, .to_ms = 810000, .parts = kMummyRound},
    {.from_ms = 720000, .to_ms = 840000, .parts = kWhisperPincer},
}};

constexpr std::array<EventActRule, kScheduleActCount> kPlainsActs{{
    {.pool = kAfternoon, .picks = 5},
    {.pool = kDusk, .picks = 2},
    {.pool = kNight, .picks = 1},
}};

// Une élite à 2:00, puis toutes les 75 s jusqu'à 14:30 : onze en tout, tirées
// de la vague en vigueur, dix fois plus robustes et lâchant un coffre.
constexpr EliteRule kElites{.first_ms = 120000,
                            .interval_ms = 75000,
                            .last_ms = 870000,
                            .hp_pct = 1000,
                            .touch_pct = 150,
                            .exp_pct = 500};

// L'Old Blue Box : un gain, trois sous 12 % (sur 10 000), cinq sous 2 %, la
// chance du héros majorant ces deux seuils. Les évolutions s'y ouvrent à 6:00.
constexpr std::uint16_t kOldBlueBoxId = 603;
constexpr ChestRule kChest{.item_id = kOldBlueBoxId,
                           .evolution_from_ms = 6 * kMinuteMs,
                           .triple_per_10000 = 1200,
                           .quintuple_per_10000 = 200};

// Les objets au sol : le coffre, puis ce que lâchent les plantes — Meat (+60
// PV), Gold (+25 Zeny), Battle Manual (XP doublée 60 s), Speed Potion (marche
// +50 % 10 s), Holy Water (purifie à douze cases), Bubble Gum (toutes les
// gemmes), Yggdrasil Berry (tous les PV), Dead Branch (un mini-boss).
constexpr std::array<PickupRule, 9> kPickups{{
    {.kind = PickupKind::kChest, .item_id = kOldBlueBoxId},
    {.kind = PickupKind::kMeat, .item_id = 517, .amount = 60},
    {.kind = PickupKind::kGold, .item_id = 969, .amount = 25},
    {.kind = PickupKind::kManual, .item_id = 12208, .amount = 100, .duration_ms = 60000},
    {.kind = PickupKind::kHaste, .item_id = 12016, .amount = 50, .duration_ms = 10000},
    {.kind = PickupKind::kHolyWater, .item_id = 523, .reach_units = Cells(12)},
    {.kind = PickupKind::kMagnetAll, .item_id = 12210},
    {.kind = PickupKind::kBerry, .item_id = 607},
    {.kind = PickupKind::kDeadBranch, .item_id = kDeadBranchId},
}};

// Les plantes, nées au fil des tués : la classe RO de la plante, l'objet
// qu'elle lâche, son poids au tirage. L'expérience d'abord (manuel, aimant),
// puis la viande ; l'or, rare, vaut plus. Le Black Mushroom ne pousse que par
// la carte Willow ; le Red Mushroom, qui lâche une Dead Branch, ne pousse que
// tant qu'il peut en paraître une (DeadBranchRule).
constexpr std::array<PlantRule, 8> kPlants{{
    {.foe_id = 1078, .pickup = PickupKind::kMeat, .weight = 30},       // Red Plant
    {.foe_id = 1081, .pickup = PickupKind::kGold, .weight = 10},       // Yellow Plant
    {.foe_id = 1080, .pickup = PickupKind::kHaste, .weight = 10},      // Green Plant
    {.foe_id = 1079, .pickup = PickupKind::kManual, .weight = 30},     // Blue Plant
    {.foe_id = 1083, .pickup = PickupKind::kMagnetAll, .weight = 15},  // Shining Plant
    {.foe_id = 1082, .pickup = PickupKind::kHolyWater, .weight = 5},   // White Plant
    {.foe_id = 1084, .pickup = PickupKind::kBerry, .weight = 10, .sprouted_by_cards = true},
    {.foe_id = 1085, .pickup = PickupKind::kDeadBranch, .weight = 5},  // Red Mushroom
}};

}  // namespace

std::span<const EventActRule> PlainsEventActs() { return kPlainsActs; }

EliteRule ShippedElites() { return kElites; }

ChestRule ShippedChest() { return kChest; }

std::span<const PlantRule> ShippedPlants() { return kPlants; }

std::span<const PickupRule> ShippedPickups() { return kPickups; }

}  // namespace ro::sim::survivors
