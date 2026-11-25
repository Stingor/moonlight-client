#include <array>
#include <cstdint>
#include <span>

#include "ro/core/i18n.h"
#include "ro/sim/survivors_content.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_rules.h"

#include "survivors_shipped.h"

namespace ro::sim::survivors {

namespace {

// ── LES PARIS : la Dead Branch et le Golden Thief Bug ──────────────────────

// La Dead Branch : de 3:00 à 14:00, trois par partie au plus, une élite sur
// trois la lâche ; le mini-boss qu'elle invoque naît à cinq cases devant le
// héros.
constexpr DeadBranchRule kDeadBranch{.item_id = kDeadBranchId,
                                     .from_ms = 3 * kMinuteMs,
                                     .to_ms = 14 * kMinuteMs,
                                     .most_per_run = 3,
                                     .elite_odds = 3,
                                     .summon_cells = 5};

// Le Golden Thief Bug : une partie sur quatre, entre 6:00 et 12:00, trente
// secondes pour le tuer. Il approche, et touché, il fuit plus d'une seconde.
constexpr std::array<BossMoveRule, 1> kThiefBugMoves{{
    {.kind = BossMoveKind::kFlee, .period_ms = 1500, .effect_ms = 1200},
}};
constexpr GoldenThiefBugRule kGoldenThiefBug{.foe_id = kGoldenThiefBugId,
                                             .odds = 4,
                                             .from_ms = 6 * kMinuteMs,
                                             .to_ms = 12 * kMinuteMs,
                                             .life_ms = 30000,
                                             .walk_ms_per_cell = 120,
                                             .moves = kThiefBugMoves,
                                             .chest_item_id = kOldPurpleBoxId};

// L'Old Purple Box : trois gains garantis ; les évolutions s'y ouvrent comme
// dans l'Old Blue Box.
constexpr std::uint8_t kPurpleBoxGains = 3;
constexpr ChestRule kGoldenChest{.item_id = kOldPurpleBoxId,
                                 .evolution_from_ms = 6 * kMinuteMs,
                                 .triple_per_10000 = 0,
                                 .quintuple_per_10000 = 0,
                                 .single = kPurpleBoxGains,
                                 .triple = kPurpleBoxGains,
                                 .quintuple = kPurpleBoxGains};

// La carte Golden Thief Bug : chaque Gold ramassé vaut plus de Zeny.
constexpr std::array<std::int32_t, kMostCardLevels> kGoldenThiefBugLevels{20, 40, 60, 80, 100};
constexpr std::array<CardRule, kWagerCardCount> kWagerCards{{
    {.card_item_id = kGoldenThiefBugCardId,
     .key = "golden_thief_bug_card",
     .description = core::TrText("Chaque Gold ramassé vous rapporte plus de Zeny."),
     .stat = SurvivorsStat::kZenyPct,
     .per_level = kGoldenThiefBugLevels},
}};

}  // namespace

DeadBranchRule ShippedDeadBranch() { return kDeadBranch; }

GoldenThiefBugRule ShippedGoldenThiefBug() { return kGoldenThiefBug; }

ChestRule ShippedGoldenChest() { return kGoldenChest; }

std::span<const CardRule> WagerCards() { return kWagerCards; }

}  // namespace ro::sim::survivors
