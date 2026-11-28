#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "ro/sim/survivors_bot.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_play.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"

#include "support/survivors_fixture.h"
#include "support/survivors_golden.h"

namespace ro::test_support {

// LA PARTIE EN OR LONGUE : les règles livrées sur l'arène à piliers de la
// partie en or, le départ de sa graine, et le robot du Magicien aux
// commandes, jusqu'à la victoire, la chute ou la fin du dépassement. Comme
// la partie en or courte, elle ne dépend ni de Catch2 ni d'aucune I/O, pour
// qu'un exécutable bâti par un autre compilateur compare son bilan.

// La partie entière et son dépassement, plus une marge : PlayBot s'arrête de
// lui-même à la fin de la partie, la borne ne sert qu'à ne jamais boucler.
inline constexpr std::uint32_t kGoldenBotMarginSteps = 100;

[[nodiscard]] inline std::uint32_t GoldenBotMostSteps() {
  const sim::SurvivorsRules& rules = GoldenRules();
  return sim::StepsOf(rules.run_ms + rules.tuning.final_overtime_ms) + kGoldenBotMarginSteps;
}

// La partie longue jouée jusqu'à sa fin ; rien si Start refuse.
[[nodiscard]] inline std::optional<sim::SurvivorsPlay> PlayGoldenBot(std::uint64_t seed) {
  auto run =
      sim::SurvivorsRun::Start(GoldenRules(), PillarArena(kGoldenArenaCells), GoldenStart(seed));
  if (!run) return std::nullopt;
  std::optional<sim::SurvivorsPlay> play(std::in_place, std::move(*run));
  sim::SurvivorsBot bot(sim::MageBotProfile());
  sim::PlayBot(*play, bot, GoldenBotMostSteps(), nullptr);
  return play;
}

// ⚠ LE BILAN EN OR DU ROBOT, épinglé avec sa version : il change quand le
// catalogue OU le robot changent. Re-épinglé, il se vérifie sous MSVC et sous
// g++-14, qui rendent les mêmes valeurs.
inline constexpr std::uint16_t kGoldenBotRulesetVersion = 13;
inline constexpr sim::SurvivorsTally kGoldenBotTally{
    .survived_steps = 35740,
    .kills = 4732,
    .boss_kills = 4,
    .kill_points = 83948,
    .level = 28,
    .exp_total = 5221,
    .hp_left = 0,
    .damage_dealt = 574628,
    .gems_gathered = 1477,
    .foes_alive = 283,
    .outcome = sim::SurvivorsOutcome::kFell,
    .elite_kills = 8,
    .chests_opened = 8,
    .evolutions = 1,
};
inline constexpr sim::FieldPoint kGoldenBotHeroPosition{65988, 118648};
// Ce qu'on épingle des skills et des cartes : un emplacement par entrée, les
// emplacements libres à vide. Sept, ceux des skills ; les cartes n'en ont que
// six, et la septième entrée reste vide.
inline constexpr std::size_t kGoldenBotOwnedCount = 7;
inline constexpr std::array<GoldenOwned, kGoldenBotOwnedCount> kGoldenBotSkills{{
    {.id = 60001, .level = 2},  // le coup de baguette
    {.id = 19, .level = 6},     // Fire Bolt
    {.id = 2211, .level = 1},   // Crimson Rock
    {.id = 90, .level = 5},     // Earth Spike
    {.id = 20, .level = 3},     // Lightning Bolt
    {.id = 14, .level = 2},     // Cold Bolt
    {.id = 13, .level = 2},     // Soul Strike
}};
inline constexpr std::array<GoldenOwned, kGoldenBotOwnedCount> kGoldenBotCards{{
    {.id = 4022, .level = 4},  // Spore Card
    {.id = 4003, .level = 5},  // Pupa Card
    {.id = 4179, .level = 3},  // Dragon Fly Card
    {.id = 4072, .level = 1},  // Golem Card
    {},                        // emplacement libre
    {},                        // emplacement libre
    {},                        // emplacement libre
}};

}  // namespace ro::test_support
