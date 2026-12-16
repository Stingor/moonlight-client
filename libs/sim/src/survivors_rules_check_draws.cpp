#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

#include "ro/core/error.h"
#include "ro/sim/survivors_content.h"
#include "ro/sim/survivors_rules.h"

#include "survivors_rules_check.h"

namespace ro::sim::survivors {
namespace {

// Les actes d'une arène : des tirages que leur réserve tient, des fenêtres
// dans l'ordre, et chaque naissance avant la fin de la partie. Les espèces et
// les formes des naissances se jugent avec le contenu possible (AllContents).
[[nodiscard]] core::Result<void> CheckActs(const SurvivorsRules& rules, const ArenaRule& arena) {
  const std::string named = "arène " + std::to_string(arena.arena_id) + " : ";
  for (const EventActRule& act : arena.event_acts) {
    if (act.picks > act.pool.size()) {
      return Refuse(named + "un acte tire " + std::to_string(act.picks) + " événements de " +
                    std::to_string(act.pool.size()));
    }
    for (const EventDraw& draw : act.pool) {
      const std::string at = named + "événement de " + std::to_string(draw.from_ms) + " ms : ";
      if (draw.parts.empty()) return Refuse(at + "sans naissance");
      if (draw.to_ms < draw.from_ms) return Refuse(at + "fenêtre inversée");
      for (const EventRule& part : draw.parts) {
        if (std::uint64_t{draw.to_ms} + part.at_ms >= rules.run_ms) {
          return Refuse(at + "une naissance au-delà de la partie");
        }
      }
    }
  }
  return {};
}

// Les créneaux : triés, chacun des candidats à une même heure, aucun final, et
// tous avant le boss final du contenu.
[[nodiscard]] core::Result<void> CheckSlots(const SurvivorsRules& rules, const ArenaRule& arena) {
  const std::string named = "arène " + std::to_string(arena.arena_id) + " : ";
  std::uint32_t final_ms = rules.run_ms;
  for (const BossRule& boss : ContentOf(rules, arena).bosses) {
    if (boss.final) final_ms = boss.at_ms;
  }
  for (const std::span<const BossRule> draw : arena.boss_draws) {
    for (const BossRule& boss : draw) {
      if (boss.final) final_ms = std::min(final_ms, boss.at_ms);
    }
  }
  std::uint32_t previous_ms = 0;
  for (const BossSlotRule& slot : arena.boss_slots) {
    if (slot.candidates.empty()) return Refuse(named + "un créneau sans candidat");
    const std::uint32_t at_ms = slot.candidates.front().at_ms;
    const std::string at = named + "créneau de " + std::to_string(at_ms) + " ms : ";
    if (at_ms < previous_ms) return Refuse(at + "créneaux non triés");
    if (at_ms >= final_ms) return Refuse(at + "au-delà du boss final");
    previous_ms = at_ms;
    for (const BossRule& boss : slot.candidates) {
      if (boss.at_ms != at_ms) return Refuse(at + "candidats à des heures différentes");
      if (boss.final) return Refuse(at + "un candidat final");
      if (FindFoe(rules, boss.foe_id) == nullptr) {
        return Refuse(at + "monstre inconnu " + std::to_string(boss.foe_id));
      }
    }
  }
  return {};
}

// Les gains d'un coffre : croissants, de 1 à kMostChestGains.
[[nodiscard]] core::Result<void> CheckChestGains(const ChestRule& chest, const std::string& named) {
  if (chest.single == 0 || chest.single > chest.triple || chest.triple > chest.quintuple ||
      chest.quintuple > kMostChestGains) {
    return Refuse(named + "gains attendus croissants de 1 à " + std::to_string(kMostChestGains));
  }
  return {};
}

// La Nuit : sa durée et ses montées bornées, pour qu'aucune ne déborde. Sans
// durée, rien n'en est lu.
constexpr std::int32_t kWholeNightBossPct = 100;
[[nodiscard]] core::Result<void> CheckNight(const NightRule& night) {
  if (night.most_ms == 0) return {};
  if (night.most_ms > kMostNightMs) {
    return Refuse("Nuit : " + std::to_string(night.most_ms) + " ms, au plus " +
                  std::to_string(kMostNightMs));
  }
  for (const std::int32_t rise :
       {night.hp_pct_per_minute, night.hp_pct_per_minute_squared, night.hurt_pct_per_minute,
        night.hurt_pct_per_minute_squared, night.walk_pct_per_minute_squared}) {
    if (rise < 0 || rise > kMostNightRisePct) {
      return Refuse("Nuit : montée de " + std::to_string(rise) + " % hors de [0, " +
                    std::to_string(kMostNightRisePct) + "]");
    }
  }
  if (night.fastest_units_per_step < 0 || night.fastest_units_per_step > Cells(1)) {
    return Refuse("Nuit : une horde à " + std::to_string(night.fastest_units_per_step) +
                  " sous-unités par pas, au plus une case");
  }
  if (night.boss_hp_pct <= 0 || night.boss_hp_pct > kWholeNightBossPct) {
    return Refuse("Nuit : boss revenu à " + std::to_string(night.boss_hp_pct) + " % de ses PV");
  }
  return {};
}

// Les paris : une Dead Branch qui a sa fenêtre, son compte et, si elle en a
// une, sa règle d'objet ; un Golden Thief Bug d'espèce connue, à sa cote, dans sa fenêtre,
// au coffre de `golden_chest`.
[[nodiscard]] core::Result<void> CheckWagers(const SurvivorsRules& rules) {
  const DeadBranchRule& branch = rules.dead_branch;
  for (const PlantRule& plant : rules.plants) {
    if (plant.pickup == PickupKind::kDeadBranch && branch.item_id == 0) {
      return Refuse("plante " + std::to_string(plant.foe_id) + " : Dead Branch sans règle");
    }
  }
  if (branch.item_id != 0) {
    // Une plante la lâche par sa règle d'objet : c'est le même objet.
    const PickupRule* pickup = FindPickup(rules, PickupKind::kDeadBranch);
    if (pickup != nullptr && pickup->item_id != branch.item_id) {
      return Refuse("Dead Branch : sa règle d'objet nomme un autre objet");
    }
    if (branch.to_ms < branch.from_ms || branch.most_per_run == 0) {
      return Refuse("Dead Branch : fenêtre inversée ou aucune par partie");
    }
    if (branch.summon_cells < 0 || branch.summon_cells > kMostArenaSideCells) {
      return Refuse("Dead Branch : invocation à " + std::to_string(branch.summon_cells) + " cases");
    }
  }
  const GoldenThiefBugRule& thief = rules.golden_thief_bug;
  if (thief.foe_id == 0) return {};
  const std::string named = "Golden Thief Bug " + std::to_string(thief.foe_id) + " : ";
  const FoeRule* foe = FindFoe(rules, thief.foe_id);
  if (foe == nullptr) return Refuse(named + "monstre inconnu");
  if (foe->rank == FoeRank::kBoss) return Refuse(named + "un boss final ne passe pas");
  // Une fenêtre au-delà de la partie le laisse seulement ne jamais venir.
  if (thief.odds == 0 || thief.life_ms == 0 || thief.to_ms < thief.from_ms) {
    return Refuse(named + "cote nulle, vie nulle ou fenêtre inversée");
  }
  // Son script se juge avec les boss du contenu possible (AllContents).
  if (thief.chest_item_id != 0) {
    if (thief.chest_item_id != rules.golden_chest.item_id) {
      return Refuse(named + "son coffre n'est pas celui de golden_chest");
    }
    if (auto checked = CheckChestGains(rules.golden_chest, "coffre doré : "); !checked) {
      return checked;
    }
  }
  return {};
}

}  // namespace

core::Result<void> CheckDrawsAndWagers(const SurvivorsRules& rules) {
  for (const ArenaRule& arena : rules.arenas) {
    if (auto checked = CheckActs(rules, arena); !checked) return checked;
    if (auto checked = CheckSlots(rules, arena); !checked) return checked;
  }
  if (auto checked = CheckNight(rules.night); !checked) return checked;
  return CheckWagers(rules);
}

}  // namespace ro::sim::survivors
