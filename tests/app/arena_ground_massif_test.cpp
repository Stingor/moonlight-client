// LE RELIEF DES MASSIFS : le sol monte sous le rocher au lieu d'y dresser un
// mur, reste au-dessus de la nappe de lave, et se raccorde d'une fenêtre à
// l'autre.

#include "survivors/arena_ground_massif.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_terrain.h"

#include "survivors/arena_ground_lava.h"
#include "survivors/arena_ground_look.h"
#include "survivors/arena_ground_plan.h"

using moonclient::GroundPlan;
using moonclient::GroundWindowOrigin;
using moonclient::kGroundCellsPerCube;
using moonclient::kGroundWindowCubes;

namespace {

constexpr std::string_view kMagmaKey = "nogg_road_magma";
constexpr std::uint64_t kSeeds = 4;

[[nodiscard]] const ro::sim::TerrainRule& Magma() {
  const ro::sim::TerrainRule* found = nullptr;
  for (const ro::sim::TerrainRule& rule : ro::sim::ShippedSurvivorsRules().terrains) {
    if (rule.key == kMagmaKey) found = &rule;
  }
  REQUIRE(found != nullptr);
  return *found;
}

[[nodiscard]] GroundPlan PlanAt(std::uint64_t seed, GroundWindowOrigin origin) {
  const moonclient::BiomeLook* biome = moonclient::FindBiomeLook(kMagmaKey);
  REQUIRE(biome != nullptr);
  return moonclient::PlanGroundWindow(Magma(), seed, *biome, origin, moonclient::GroundPlanLight{});
}

[[nodiscard]] GroundWindowOrigin StartWindow() {
  return moonclient::GroundWindowAround(ro::sim::kTerrainStartCell, ro::sim::kTerrainStartCell);
}

[[nodiscard]] std::size_t CubeRank(std::int32_t i, std::int32_t j) {
  return static_cast<std::size_t>(j) * kGroundWindowCubes + static_cast<std::size_t>(i);
}

[[nodiscard]] std::size_t CellRank(std::int32_t x, std::int32_t y) {
  return static_cast<std::size_t>(y) * moonclient::kGroundWindowCells + static_cast<std::size_t>(x);
}

}  // namespace

TEST_CASE("Relief des massifs : le sol monte sous le rocher, sans aucun mur", "[app][survivors]") {
  std::size_t raised = 0;
  for (std::uint64_t seed = 1; seed <= kSeeds; ++seed) {
    const GroundPlan plan = PlanAt(seed, StartWindow());
    for (std::int32_t j = 1; j + 1 < kGroundWindowCubes; ++j) {
      for (std::int32_t i = 1; i + 1 < kGroundWindowCubes; ++i) {
        const moonclient::PlannedCube& cube = plan.cubes[CubeRank(i, j)];
        REQUIRE_FALSE(cube.wall);
        const auto rock = [&plan](std::int32_t a, std::int32_t b) {
          return plan.wall[CellRank(a * kGroundCellsPerCube, b * kGroundCellsPerCube)] != 0U;
        };
        // Le coin sud-ouest au cœur du rocher est au moins à deux cases de son
        // pied : il domine le sol.
        if (!rock(i, j) || !rock(i - 1, j) || !rock(i, j - 1) || !rock(i - 1, j - 1)) continue;
        ++raised;
        REQUIRE(cube.corner_height[0] < -6.0F);
      }
    }
  }
  CHECK(raised > 0);
}

TEST_CASE("Relief des massifs : aucun coin sec ne passe sous la nappe de lave",
          "[app][survivors]") {
  std::size_t sunk = 0;
  for (std::uint64_t seed = 1; seed <= kSeeds; ++seed) {
    const GroundPlan plan = PlanAt(seed, StartWindow());
    for (const moonclient::PlannedCube& cube : plan.cubes) {
      for (const float height : cube.corner_height) {
        // Ou bien enfoncé par la lave, ou bien au niveau du sol et au-dessus.
        const bool under = height > moonclient::kGroundLavaLevelUnits;
        sunk += under ? 1U : 0U;
        REQUIRE((under || height <= 0.0F));
      }
    }
  }
  CHECK(sunk > 0);
}

TEST_CASE("Relief des massifs : deux fenêtres voisines ont les mêmes hauteurs",
          "[app][survivors]") {
  const GroundWindowOrigin here = StartWindow();
  const GroundWindowOrigin east{.x_cells = here.x_cells + ro::sim::kTerrainChunkCells,
                                .y_cells = here.y_cells};
  constexpr std::int32_t kShift = ro::sim::kTerrainChunkCells / kGroundCellsPerCube;
  for (std::uint64_t seed = 1; seed <= kSeeds; ++seed) {
    const GroundPlan first = PlanAt(seed, here);
    const GroundPlan second = PlanAt(seed, east);
    for (std::int32_t j = 0; j < kGroundWindowCubes; ++j) {
      for (std::int32_t i = kShift; i < kGroundWindowCubes; ++i) {
        const moonclient::PlannedCube& a = first.cubes[CubeRank(i, j)];
        const moonclient::PlannedCube& b = second.cubes[CubeRank(i - kShift, j)];
        REQUIRE(a.corner_height == b.corner_height);
        REQUIRE(a.color == b.color);
      }
    }
  }
}

TEST_CASE("Relief des massifs : la distance d'un coin est bornée et croît d'un pas",
          "[app][survivors]") {
  constexpr std::int32_t kSide = 31;
  constexpr std::int32_t kMiddle = kSide / 2;
  const std::vector<std::int32_t> distances = moonclient::CornerDistances(
      0, kSide, [](std::int32_t x, std::int32_t y) { return x == kMiddle && y == kMiddle; });
  const auto at = [&distances](std::int32_t x, std::int32_t y) {
    return distances[static_cast<std::size_t>(y) * kSide + static_cast<std::size_t>(x)];
  };
  CHECK(at(kMiddle, kMiddle) == 0);
  CHECK(at(kMiddle + 3, kMiddle) == 3 * moonclient::kMassifStraightStep);
  CHECK(at(kMiddle - 2, kMiddle - 2) == 2 * moonclient::kMassifDiagonalStep);
  CHECK(at(0, 0) == moonclient::kMassifMostDistance);
  CHECK(std::ranges::max(distances) == moonclient::kMassifMostDistance);
}
