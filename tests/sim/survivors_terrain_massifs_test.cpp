// LES MASSIFS ET LES COULÉES DU TERRAIN GÉNÉRÉ : une région porte au plus un
// massif et une coulée, qui suivent les cubes du sol et laissent sa marge
// libre. La connexité tient par construction, et ces essais la vérifient par
// inondation, aux chances livrées comme aux chances extrêmes.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/error.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_terrain.h"

using ro::sim::GenerateTerrainChunk;
using ro::sim::kTerrainChunkCells;
using ro::sim::kTerrainPerMille;
using ro::sim::kTerrainRegionCells;
using ro::sim::kTerrainRegionMarginCells;
using ro::sim::kTerrainStartCell;
using ro::sim::kTerrainWallCells;
using ro::sim::TerrainChunk;
using ro::sim::TerrainRule;

namespace {

constexpr std::int32_t kWindowChunks = 12;
constexpr std::int32_t kFirstChunk = kTerrainStartCell / kTerrainChunkCells - kWindowChunks / 2;
constexpr std::int32_t kFirstCell = kFirstChunk * kTerrainChunkCells;
constexpr std::int32_t kWindowCells = kWindowChunks * kTerrainChunkCells;
constexpr std::uint64_t kSeedCount = 40;
constexpr std::string_view kMagmaKey = "nogg_road_magma";

[[nodiscard]] const TerrainRule& Magma() {
  const TerrainRule* found = nullptr;
  for (const TerrainRule& rule : ro::sim::ShippedSurvivorsRules().terrains) {
    if (rule.key == kMagmaKey) found = &rule;
  }
  REQUIRE(found != nullptr);
  return *found;
}

// Une fenêtre de 12 × 12 morceaux autour du départ.
struct Window {
  std::vector<std::uint8_t> passable;
  std::vector<std::uint8_t> rock;
  std::vector<std::uint8_t> lava;
};

[[nodiscard]] std::size_t IndexOf(std::int32_t x, std::int32_t y) {
  return static_cast<std::size_t>(y) * kWindowCells + static_cast<std::size_t>(x);
}

[[nodiscard]] Window WindowOf(const TerrainRule& rule, std::uint64_t seed) {
  const std::size_t area = static_cast<std::size_t>(kWindowCells) * kWindowCells;
  Window window{.passable = std::vector<std::uint8_t>(area),
                .rock = std::vector<std::uint8_t>(area),
                .lava = std::vector<std::uint8_t>(area)};
  for (std::int32_t row = 0; row < kWindowChunks; ++row) {
    for (std::int32_t column = 0; column < kWindowChunks; ++column) {
      const TerrainChunk chunk =
          GenerateTerrainChunk(rule, seed, kFirstChunk + column, kFirstChunk + row);
      for (std::int32_t north = 0; north < kTerrainChunkCells; ++north) {
        for (std::int32_t east = 0; east < kTerrainChunkCells; ++east) {
          const std::size_t at =
              IndexOf(column * kTerrainChunkCells + east, row * kTerrainChunkCells + north);
          window.passable[at] = chunk.Passable(east, north) ? 1U : 0U;
          window.lava[at] = chunk.Lava(east, north) ? 1U : 0U;
          window.rock[at] = chunk.wall[static_cast<std::size_t>(north * kTerrainChunkCells + east)];
        }
      }
    }
  }
  return window;
}

// Combien de cases praticables l'inondation à quatre voisins depuis le départ
// n'atteint pas, à une région au moins du bord de la fenêtre : celui-ci coupe
// des régions, dont une case peut n'avoir d'issue que dehors.
[[nodiscard]] std::size_t UnreachedFromStart(const Window& window) {
  constexpr std::int32_t kStart = kTerrainStartCell - kFirstCell;
  REQUIRE(window.passable[IndexOf(kStart, kStart)] != 0U);
  std::vector<std::uint8_t> reached(window.passable.size(), 0U);
  std::vector<std::array<std::int32_t, 2>> pending{{kStart, kStart}};
  reached[IndexOf(kStart, kStart)] = 1U;
  constexpr std::array<std::array<std::int32_t, 2>, 4> kSteps{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
  while (!pending.empty()) {
    const auto [east, north] = pending.back();
    pending.pop_back();
    for (const auto& step : kSteps) {
      const std::int32_t x = east + step[0];
      const std::int32_t y = north + step[1];
      if (x < 0 || y < 0 || x >= kWindowCells || y >= kWindowCells) continue;
      const std::size_t at = IndexOf(x, y);
      if (window.passable[at] == 0U || reached[at] != 0U) continue;
      reached[at] = 1U;
      pending.push_back({x, y});
    }
  }
  std::size_t unreached = 0;
  for (std::int32_t y = kTerrainRegionCells; y < kWindowCells - kTerrainRegionCells; ++y) {
    for (std::int32_t x = kTerrainRegionCells; x < kWindowCells - kTerrainRegionCells; ++x) {
      const std::size_t at = IndexOf(x, y);
      if (window.passable[at] != 0U && reached[at] == 0U) ++unreached;
    }
  }
  return unreached;
}

[[nodiscard]] std::int32_t FloorModulo(std::int32_t value, std::int32_t by) {
  const std::int32_t rest = value % by;
  return rest < 0 ? rest + by : rest;
}

// La place d'une case du monde dans sa région, sur un axe.
[[nodiscard]] bool InMargin(std::int32_t inside) {
  return inside < kTerrainRegionMarginCells ||
         inside >= kTerrainRegionCells - kTerrainRegionMarginCells;
}

[[nodiscard]] bool Refused(const TerrainRule& retouched) {
  const ro::sim::SurvivorsRules& shipped = ro::sim::ShippedSurvivorsRules();
  std::vector<TerrainRule> terrains(shipped.terrains.begin(), shipped.terrains.end());
  for (TerrainRule& terrain : terrains) {
    if (terrain.terrain_id == retouched.terrain_id) terrain = retouched;
  }
  ro::sim::SurvivorsRules rules = shipped;
  rules.terrains = terrains;
  const ro::core::Result<void> checked = ro::sim::CheckSurvivorsRules(rules);
  return !checked && checked.error().code == ro::core::ErrorCode::kInvalidArgument;
}

}  // namespace

TEST_CASE("Massifs survivors : depuis le départ, l'inondation atteint toute case praticable",
          "[sim][survivors]") {
  for (std::uint64_t seed = 1; seed <= kSeedCount; ++seed) {
    INFO("graine " << seed);
    CHECK(UnreachedFromStart(WindowOf(Magma(), seed)) == 0);
  }
}

TEST_CASE("Massifs survivors : connexes à toute chance et à pleine densité de pièces",
          "[sim][survivors]") {
  constexpr std::uint64_t kExtremeSeeds = 12;
  for (const std::uint32_t massifs : {0U, kTerrainPerMille}) {
    for (const std::uint32_t flows : {0U, kTerrainPerMille}) {
      TerrainRule rule = Magma();
      rule.massif_per_mille = massifs;
      rule.lava_flow_per_mille = flows;
      rule.density_min_per_mille = kTerrainPerMille;
      rule.density_max_per_mille = kTerrainPerMille;
      for (std::uint64_t seed = 1; seed <= kExtremeSeeds; ++seed) {
        INFO("massifs " << massifs << ", coulées " << flows << ", graine " << seed);
        CHECK(UnreachedFromStart(WindowOf(rule, seed)) == 0);
      }
    }
  }
}

TEST_CASE("Massifs survivors : des cubes entiers, hors des marges et de la clairière",
          "[sim][survivors]") {
  // Sans pièce, toute case bloquée est d'un massif ou d'une coulée.
  TerrainRule rule = Magma();
  rule.massif_per_mille = kTerrainPerMille;
  rule.lava_flow_per_mille = kTerrainPerMille;
  rule.density_min_per_mille = 0;
  rule.density_max_per_mille = 0;
  rule.landmark_period_chunks = 0;
  std::size_t rocks = 0;
  std::size_t lavas = 0;
  for (std::uint64_t seed = 1; seed <= kSeedCount; ++seed) {
    const Window window = WindowOf(rule, seed);
    for (std::int32_t y = 0; y < kWindowCells; ++y) {
      for (std::int32_t x = 0; x < kWindowCells; ++x) {
        const std::size_t at = IndexOf(x, y);
        const bool rock = window.rock[at] != 0U;
        const bool lava = window.lava[at] != 0U;
        REQUIRE_FALSE((rock && lava));
        REQUIRE((window.passable[at] == 0U) == (rock || lava));
        const std::size_t cube = IndexOf(x - x % kTerrainWallCells, y - y % kTerrainWallCells);
        REQUIRE(window.rock[cube] == window.rock[at]);
        REQUIRE(window.lava[cube] == window.lava[at]);
        if (!rock && !lava) continue;
        rocks += rock ? 1U : 0U;
        lavas += lava ? 1U : 0U;
        const std::int32_t world_x = kFirstCell + x;
        const std::int32_t world_y = kFirstCell + y;
        // Un rang de régions sur deux se décale d'un morceau.
        const bool shifted = world_y / kTerrainRegionCells % 2 != 0;
        REQUIRE_FALSE(InMargin(FloorModulo(world_y, kTerrainRegionCells)));
        REQUIRE_FALSE(InMargin(
            FloorModulo(world_x - (shifted ? kTerrainChunkCells : 0), kTerrainRegionCells)));
        const std::int32_t dx =
            world_x < kTerrainStartCell ? kTerrainStartCell - world_x : world_x - kTerrainStartCell;
        const std::int32_t dy =
            world_y < kTerrainStartCell ? kTerrainStartCell - world_y : world_y - kTerrainStartCell;
        REQUIRE((dx >= rule.clearing_cells || dy >= rule.clearing_cells));
      }
    }
  }
  CHECK(rocks > 0);
  CHECK(lavas > 0);
}

TEST_CASE("Massifs survivors : une chance nulle ne peint rien", "[sim][survivors]") {
  TerrainRule rule = Magma();
  rule.massif_per_mille = 0;
  const Window lava_only = WindowOf(rule, 1);
  for (const std::uint8_t rock : lava_only.rock) REQUIRE(rock == 0U);
}

TEST_CASE("Massifs survivors : chances bornées, ni salles ni chemins", "[sim][survivors]") {
  CHECK_FALSE(Refused(Magma()));
  TerrainRule rule = Magma();
  rule.massif_per_mille = kTerrainPerMille + 1;
  CHECK(Refused(rule));
  rule = Magma();
  rule.lava_flow_per_mille = kTerrainPerMille + 1;
  CHECK(Refused(rule));
  rule = Magma();
  rule.rooms = true;
  rule.door_cells = ro::sim::kLeastTerrainDoorCells;
  CHECK(Refused(rule));
  rule = Magma();
  rule.path_period_chunks = 3;
  rule.path_width_cells = 4;
  CHECK(Refused(rule));
}
