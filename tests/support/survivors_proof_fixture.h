#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_journal.h"
#include "ro/sim/survivors_play.h"
#include "ro/sim/survivors_proof.h"
#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"

#include "support/survivors_fixture.h"
#include "support/survivors_terrain_fixture.h"

namespace ro::test_support {

// UNE PARTIE CLASSÉE COURTE, pour ce qui la rejoue : dix secondes, assez pour
// des tués et un choix de niveau, assez peu pour qu'un essai la joue et la
// rejoue plusieurs fois.
inline constexpr std::uint32_t kShortRunMs = 10'000;
inline constexpr std::uint32_t kShortRunSteps = kShortRunMs / sim::kSurvivorsStepMs;

// SES RÈGLES : l'arène générée d'essai, une partie de dix secondes et aucun
// boss final. Tenir dix secondes y clôt donc la partie, en survie.
[[nodiscard]] inline const sim::SurvivorsRules& ShortRankedRules() {
  static const sim::SurvivorsRules kRules = [] {
    sim::SurvivorsRules rules = TerrainRules();
    rules.run_ms = kShortRunMs;
    rules.bosses = {};
    return rules;
  }();
  return kRules;
}

// Une partie jouée par le joueur scripté, et son journal.
struct PlayedRun {
  sim::SurvivorsJournal journal;
  sim::SurvivorsTally tally;
};

// La partie de ce départ jouée `steps` pas au plus, jusqu'à sa fin si elle
// vient avant ; rien si les règles refusent le départ.
[[nodiscard]] inline std::optional<PlayedRun> PlayShortRun(const sim::SurvivorsStart& start,
                                                           std::uint32_t steps = kShortRunSteps) {
  auto run = sim::SurvivorsRun::Start(ShortRankedRules(), start);
  if (!run) return std::nullopt;
  sim::SurvivorsPlay play(std::move(*run));
  PlayScripted(play, steps);
  return PlayedRun{.journal = play.journal(), .tally = play.run().tally()};
}

// Ce que le serveur aurait rangé de cette partie classée, jouée de `start` ;
// rien pour un bilan sans issue qui se classe.
[[nodiscard]] inline std::optional<sim::SurvivorsRunClaim> RankedClaimOf(
    const sim::SurvivorsStart& start, const sim::SurvivorsTally& tally,
    std::span<const std::uint8_t> journal_bytes) {
  const std::optional<sim::SurvivorsEndComponents> components =
      sim::EndComponentsOf(tally, static_cast<std::uint32_t>(journal_bytes.size()));
  if (!components) return std::nullopt;
  return sim::SurvivorsRunClaim{.ruleset = ShortRankedRules().ruleset_version,
                                .arena_id = start.arena_id,
                                .class_id = start.class_id,
                                .challenge = false,
                                .seed = start.seed,
                                .issued_at_utc_s = 0,
                                .components = *components};
}

}  // namespace ro::test_support
