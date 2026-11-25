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

#include "support/survivors_golden.h"
#include "support/survivors_golden_bot.h"

namespace ro::test_support {

// LA PARTIE EN OR SUR SOL GÉNÉRÉ : les règles livrées telles quelles, leur
// arène générée (la prairie), le départ de la graine en or, et le robot du
// Magicien aux commandes jusqu'à la fin de la partie. Le terrain, les plantes
// au fil des tués et la horde sans bord se redérivent de la graine : ni
// carte, ni installation. Sans Catch2 ni I/O, comme les autres parties en or, pour
// qu'un exécutable bâti par un autre compilateur compare son bilan.

inline constexpr std::uint16_t kGoldenTerrainArenaId = 2;

[[nodiscard]] inline sim::SurvivorsStart GoldenTerrainStart(std::uint64_t seed) {
  sim::SurvivorsStart start = GoldenStart(seed);
  start.arena_id = kGoldenTerrainArenaId;
  return start;
}

// La partie sur sol généré jouée jusqu'à sa fin ; rien si Start refuse.
[[nodiscard]] inline std::optional<sim::SurvivorsPlay> PlayGoldenTerrain(std::uint64_t seed) {
  auto run = sim::SurvivorsRun::Start(sim::ShippedSurvivorsRules(), GoldenTerrainStart(seed));
  if (!run) return std::nullopt;
  std::optional<sim::SurvivorsPlay> play(std::in_place, std::move(*run));
  sim::SurvivorsBot bot(sim::MageBotProfile());
  sim::PlayBot(*play, bot, GoldenBotMostSteps(), nullptr);
  return play;
}

// ⚠ LE BILAN EN OR SUR SOL GÉNÉRÉ, épinglé avec sa version : il change quand
// le catalogue, sa règle de terrain OU le robot changent. Les mêmes valeurs
// sous MSVC et sous g++-14.
inline constexpr std::uint16_t kGoldenTerrainRulesetVersion = 12;
inline constexpr sim::SurvivorsTally kGoldenTerrainTally{
    .survived_steps = 44458,
    .kills = 9704,
    .boss_kills = 6,
    .kill_points = 266217,
    .level = 52,
    .exp_total = 72875,
    .hp_left = 0,
    .damage_dealt = 1464028,
    .gems_gathered = 4103,
    .foes_alive = 341,
    .outcome = sim::SurvivorsOutcome::kFell,
    .elite_kills = 11,
    .chests_opened = 15,
    .evolutions = 3,
};
// Le robot tombe à 14:49, à quelque 146 cases à l'est et 21 au sud de son
// départ.
inline constexpr sim::FieldPoint kGoldenTerrainHeroPosition{33704230, 33532597};
// En fin de partie : les plantes encore posées, les tués à la dernière
// naissance d'une plante, les plantes cassées et le prochain numéro de
// naissance.
inline constexpr std::size_t kGoldenTerrainPlants = 10;
inline constexpr std::uint32_t kGoldenTerrainPlantKillsMark = 9667;
inline constexpr std::uint32_t kGoldenTerrainPlantsBroken = 52;
inline constexpr std::uint32_t kGoldenTerrainNextSerial = 13584;
inline constexpr std::array<GoldenOwned, kGoldenBotOwnedCount> kGoldenTerrainSkills{{
    {.id = 60001, .level = 2},  // le coup de baguette
    {.id = 19, .level = 5},     // Fire Bolt
    {.id = 2211, .level = 1},   // Crimson Rock
    {.id = 91, .level = 1},     // Heaven's Drive
    {.id = 20, .level = 6},     // Lightning Bolt
    {.id = 14, .level = 6},     // Cold Bolt
    {.id = 88, .level = 1},     // Frost Nova
}};
inline constexpr std::array<GoldenOwned, kGoldenBotOwnedCount> kGoldenTerrainCards{{
    {.id = 4022, .level = 5},  // Spore Card
    {.id = 4003, .level = 5},  // Pupa Card
    {.id = 4266, .level = 5},  // Eclipse Card
    {.id = 4197, .level = 2},  // Mastering Card
    {.id = 4019, .level = 5},  // Hornet Card
    {.id = 4009, .level = 5},  // Chonchon Card
    {},                        // emplacement libre
}};

}  // namespace ro::test_support
