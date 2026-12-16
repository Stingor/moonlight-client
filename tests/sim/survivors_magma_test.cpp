// LE DONJON DE MAGMA : l'arène 6, classée, joue son contenu ; sa horde est
// mêlée dès la première vague, Ifrit la clôt, ses éruptions laissent un sol
// brûlant, et ses coulées ne se traversent qu'en volant.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/survivors_content.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"
#include "ro/sim/survivors_terrain.h"

#include "support/survivors_fixture.h"

namespace {

using ro::sim::SurvivorsRun;

constexpr std::uint16_t kMagmaArenaId = 6;
constexpr std::uint16_t kMageClassId = 1;
constexpr std::uint16_t kFireBoltId = 19;
constexpr std::uint16_t kIfritId = 1832;
constexpr std::uint16_t kKnockerId = 1838;
constexpr std::uint16_t kDiabolicId = 1382;
constexpr std::uint16_t kFireImpId = 1837;
constexpr std::uint64_t kSeedsTried = 6;
// Assez de graines pour qu'un acte tire une éruption.
constexpr std::uint64_t kEruptionSeedsTried = 64;
// Le tour du départ où l'essai cherche une mare.
constexpr std::int32_t kLavaSearchCells = 256;

[[nodiscard]] const ro::sim::SurvivorsRules& Rules() { return ro::sim::ShippedSurvivorsRules(); }

[[nodiscard]] SurvivorsRun MagmaRun(std::uint64_t seed) {
  auto run = SurvivorsRun::Start(Rules(), ro::sim::SurvivorsStart{.seed = seed,
                                                                  .class_id = kMageClassId,
                                                                  .arena_id = kMagmaArenaId,
                                                                  .first_skill_id = kFireBoltId});
  REQUIRE(run.has_value());
  return std::move(*run);
}

[[nodiscard]] std::optional<std::size_t> FirstEruption(const ro::sim::SurvivorsField& field) {
  const auto events = field.content.events;
  const auto found =
      std::ranges::find(events, ro::sim::EventKind::kEruption, &ro::sim::EventRule::kind);
  if (found == events.end()) return std::nullopt;
  return static_cast<std::size_t>(found - events.begin());
}

[[nodiscard]] std::size_t CountOf(const ro::sim::SurvivorsField& field, ro::sim::HazardKind kind) {
  return static_cast<std::size_t>(
      std::ranges::count(field.hazards, kind, &ro::sim::SurvivorsHazard::kind));
}

}  // namespace

TEST_CASE("Magma survivors : une arène classée, close par Ifrit", "[sim][survivors]") {
  const ro::sim::ArenaRule* arena = ro::sim::FindArena(Rules(), kMagmaArenaId);
  REQUIRE(arena != nullptr);
  CHECK(arena->ranked);
  const ro::sim::TerrainRule* terrain = ro::sim::FindTerrain(Rules(), arena->terrain_id);
  REQUIRE(terrain != nullptr);
  CHECK(std::string_view(terrain->key) == "nogg_road_magma");
  CHECK_FALSE(terrain->rooms);
  CHECK(terrain->massif_per_mille > 0);
  CHECK(terrain->lava_flow_per_mille > 0);
  for (std::uint64_t seed = 0; seed < kSeedsTried; ++seed) {
    SurvivorsRun run = MagmaRun(seed);
    const auto bosses = run.field().content.bosses;
    REQUIRE_FALSE(bosses.empty());
    CHECK(bosses.back().final);
    CHECK(bosses.back().foe_id == kIfritId);
  }
}

TEST_CASE("Magma survivors : la horde est mêlée dès la première vague", "[sim][survivors]") {
  SurvivorsRun run = MagmaRun(1);
  const auto waves = run.field().content.waves;
  REQUIRE_FALSE(waves.empty());
  const ro::sim::WaveRule& first = waves.front();
  CHECK(first.from_ms == 0);
  CHECK(std::ranges::find(first.foe_ids, kKnockerId) != first.foe_ids.end());
  CHECK(std::ranges::find(first.foe_ids, kDiabolicId) != first.foe_ids.end());
  // Le diablotin vole au-dessus de la lave.
  const ro::sim::FoeRule* imp = ro::sim::FindFoe(Rules(), kFireImpId);
  REQUIRE(imp != nullptr);
  CHECK((imp->behaviour.traits & ro::sim::kFoeCrossesLava) != 0);
}

TEST_CASE("Magma survivors : une éruption laisse ses coulées après ses cercles",
          "[sim][survivors]") {
  std::optional<std::size_t> eruption;
  std::uint64_t seed = 0;
  for (; seed < kEruptionSeedsTried && !eruption.has_value(); ++seed) {
    eruption = FirstEruption(MagmaRun(seed).field());
  }
  REQUIRE(eruption.has_value());
  SurvivorsRun run = MagmaRun(seed - 1);
  ro::sim::SurvivorsField& field = run.field_for_tests();
  const ro::sim::EventRule event = field.content.events[*eruption];
  REQUIRE_FALSE(event.flows.empty());
  const std::size_t circles = event.flows.front().count;

  field.foes.clear();
  field.hazards.clear();
  field.hero.skills.clear();
  field.next_event = *eruption;
  // Aucun boss : leurs séismes laisseraient d'autres coulées.
  field.next_boss = field.content.bosses.size();
  field.step = event.at_ms / ro::sim::kSurvivorsStepMs;
  run.Step(ro::sim::SurvivorsInput{});
  CHECK(CountOf(field, ro::sim::HazardKind::kQuake) == circles);
  REQUIRE(CountOf(field, ro::sim::HazardKind::kLavaFlow) == circles);
  // Chaque coulée s'arme après la frappe de son cercle, et s'éteint d'elle-même.
  std::uint32_t strike_step = 0;
  for (const ro::sim::SurvivorsHazard& hazard : field.hazards) {
    if (hazard.kind == ro::sim::HazardKind::kQuake) strike_step = hazard.armed_step;
  }
  std::uint32_t last_step = 0;
  for (const ro::sim::SurvivorsHazard& hazard : field.hazards) {
    if (hazard.kind != ro::sim::HazardKind::kLavaFlow) continue;
    CHECK(hazard.armed_step > strike_step);
    CHECK(hazard.until_step > hazard.armed_step);
    CHECK(hazard.damage > 0);
    last_step = std::max(last_step, hazard.until_step);
  }
  // Plus aucun événement : seules ces coulées-là restent à éteindre, sur un
  // héros qu'aucune ne blesse, pour que la partie continue.
  field.next_event = field.content.events.size();
  field.hero.invulnerable_until_step = last_step + 1;
  const std::uint32_t steps_left = last_step + 1 - field.step;
  for (std::uint32_t step = 0; step < steps_left; ++step) run.Step(ro::sim::SurvivorsInput{});
  CHECK(CountOf(field, ro::sim::HazardKind::kLavaFlow) == 0);
}

TEST_CASE("Magma survivors : une mare bloque la marche, pas le vol ni les tirs",
          "[sim][survivors]") {
  SurvivorsRun run = MagmaRun(1);
  const ro::sim::SurvivorsGround& ground = run.field().ground;
  REQUIRE_FALSE(ground.bounded());
  std::size_t lava_cells = 0;
  const std::int32_t first = ro::sim::kTerrainStartCell - kLavaSearchCells / 2;
  for (std::int32_t y = first; y < first + kLavaSearchCells; ++y) {
    for (std::int32_t x = first; x < first + kLavaSearchCells; ++x) {
      if (ground.Passable(x, y) || !ground.Open(x, y)) continue;
      ++lava_cells;
    }
  }
  CHECK(lava_cells > 0);
  // Une case praticable est ouverte ; un mur ne l'est pas.
  CHECK(ground.Open(ro::sim::kTerrainStartCell, ro::sim::kTerrainStartCell));
}
