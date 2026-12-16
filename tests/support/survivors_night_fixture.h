#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"

#include "support/survivors_proof_fixture.h"
#include "support/survivors_terrain_fixture.h"

namespace ro::test_support {

// UNE PARTIE QUI SE GAGNE EN QUELQUES SECONDES, et dont la Nuit s'ouvre : les
// règles courtes de l'arène générée, un boss final d'un PV qui paraît à la
// première seconde et vient mourir au pied du héros.
inline constexpr std::uint16_t kNightFinalId = 60001;

[[nodiscard]] inline const sim::SurvivorsRules& NightRules() {
  constexpr std::uint32_t kMinuteMs = 60000;
  static const std::vector<sim::FoeRule> kFoes = [] {
    const sim::SurvivorsRules& base = ShortRankedRules();
    std::vector<sim::FoeRule> foes(base.foes.begin(), base.foes.end());
    sim::FoeRule boss = foes.front();
    boss.foe_id = kNightFinalId;
    boss.rank = sim::FoeRank::kBoss;
    boss.hp = 1;
    boss.armor_pct = 0;
    boss.behaviour = {};
    foes.push_back(boss);
    return foes;
  }();
  static constexpr std::array<sim::BossRule, 1> kBosses{
      {{.at_ms = 1000, .foe_id = kNightFinalId, .final = true}}};
  static const sim::SurvivorsRules kRules = [] {
    sim::SurvivorsRules rules = ShortRankedRules();
    rules.foes = kFoes;
    rules.bosses = kBosses;
    rules.run_ms = 5 * kMinuteMs;
    rules.tuning.final_overtime_ms = kMinuteMs;
    rules.night = {.most_ms = 4 * kMinuteMs, .shelter_ms = 3000};
    return rules;
  }();
  return kRules;
}

// Son départ, pour un héros et `allies` coéquipiers de la même classe.
[[nodiscard]] inline sim::SurvivorsStart NightStart(std::size_t allies = 0) {
  constexpr std::uint64_t kNightSeed = 20261216;
  sim::SurvivorsStart start = sim::RankedStartOf(
      NightRules(), kNightSeed, NightRules().classes.front().class_id, kTerrainArenaId);
  for (std::size_t ally = 0; ally < allies; ++ally) {
    start.allies.push_back(sim::SurvivorsAllyStart{.class_id = start.class_id});
  }
  return start;
}

}  // namespace ro::test_support
