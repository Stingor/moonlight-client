// LE RELIEF DES MASSIFS : le sol monte sous le rocher au lieu d'y dresser un
// mur, la nappe de lave s'arrête au bord des cases où l'on marche, et tout se raccorde d'une
// fenêtre à l'autre.

#include "survivors/arena_ground_massif.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/survivors_ground.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_terrain.h"

#include "survivors/arena_ground_compose.h"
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

TEST_CASE("Relief des massifs : la nappe couvre la lave, et aucune case où l'on marche",
          "[app][survivors]") {
  constexpr float kCrest = moonclient::kGroundLavaLevelUnits - moonclient::kGroundLavaMostWaveUnits;
  constexpr float kTrough =
      moonclient::kGroundLavaLevelUnits + moonclient::kGroundLavaMostWaveUnits;
  std::size_t lava_cells = 0;
  for (std::uint64_t seed = 1; seed <= kSeeds; ++seed) {
    const GroundPlan plan = PlanAt(seed, StartWindow());
    const ro::sim::SurvivorsGround ground = ro::sim::SurvivorsGround::Generated(Magma(), seed);
    for (std::int32_t y = 0; y < moonclient::kGroundWindowCells; ++y) {
      for (std::int32_t x = 0; x < moonclient::kGroundWindowCells; ++x) {
        const auto& corners =
            plan.cubes[CubeRank(x / kGroundCellsPerCube, y / kGroundCellsPerCube)].corner_height;
        // Le centre de la case dans son cube, sur l'un ou l'autre découpage du
        // quadrilatère en triangles : le plus bas et le plus haut des deux.
        const float u = x % kGroundCellsPerCube == 0 ? 0.25F : 0.75F;
        const float v = y % kGroundCellsPerCube == 0 ? 0.25F : 0.75F;
        const float rising = u >= v
                                 ? corners[0] * (1.0F - u) + corners[1] * (u - v) + corners[3] * v
                                 : corners[0] * (1.0F - v) + corners[2] * (v - u) + corners[3] * u;
        const float falling =
            u + v <= 1.0F
                ? corners[0] * (1.0F - u - v) + corners[1] * u + corners[2] * v
                : corners[3] * (u + v - 1.0F) + corners[2] * (1.0F - u) + corners[1] * (1.0F - v);
        const std::int32_t world_x = plan.origin.x_cells + x;
        const std::int32_t world_y = plan.origin.y_cells + y;
        INFO("graine " << seed << ", case " << world_x << ", " << world_y);
        if (ground.Passable(world_x, world_y)) {
          REQUIRE(std::max(rising, falling) < kCrest);
          continue;
        }
        // Les pointes s'arrondissent : la nappe ne se doit qu'aux cases que la
        // lave entoure.
        bool heart = true;
        for (std::int32_t dy = -1; dy <= 1; ++dy) {
          for (std::int32_t dx = -1; dx <= 1; ++dx) {
            heart = heart && ground.Open(world_x + dx, world_y + dy) &&
                    !ground.Passable(world_x + dx, world_y + dy);
          }
        }
        if (heart) {
          ++lava_cells;
          REQUIRE(std::min(rising, falling) > kTrough);
        }
      }
    }
  }
  CHECK(lava_cells > 0);
}

TEST_CASE("Sols du magma : la cendre évite le rocher et la lave, la braise la borde",
          "[app][survivors]") {
  std::size_t ash = 0;
  std::size_t ember = 0;
  std::size_t composed = 0;
  // Les tuiles que tiennent les pages de la terre composée.
  constexpr std::size_t kMostComposed =
      moonclient::kComposedAtlasPages *
      static_cast<std::size_t>(moonclient::kComposedAtlasColumns * moonclient::kComposedAtlasRows);
  constexpr std::uint64_t kFloorSeeds = 60;
  constexpr std::int32_t kStrideCells = 8 * ro::sim::kTerrainChunkCells;
  for (std::uint64_t seed = 1; seed <= kFloorSeeds; ++seed) {
    // Une autre place du monde à chaque graine.
    GroundWindowOrigin origin = StartWindow();
    origin.x_cells += static_cast<std::int32_t>(seed % 5U) * kStrideCells;
    origin.y_cells += static_cast<std::int32_t>(seed % 3U) * kStrideCells;
    const GroundPlan plan = PlanAt(seed, origin);
    REQUIRE(plan.ember_blocks.size() == plan.path_blocks.size());
    std::size_t here = 0;
    for (std::size_t rank = 0; rank < plan.cubes.size(); ++rank) {
      // Un cube ne mêle que deux matières.
      REQUIRE((plan.path_blocks[rank] == 0U || plan.ember_blocks[rank] == 0U));
      ash += plan.path_blocks[rank] != 0U ? 1U : 0U;
      ember += plan.ember_blocks[rank] != 0U ? 1U : 0U;
      for (const std::uint16_t block : {plan.path_blocks[rank], plan.ember_blocks[rank]}) {
        if (moonclient::GroundBlendOf(block) == moonclient::GroundBlend::kComposed) ++here;
      }
    }
    composed = std::max(composed, here);
  }
  CHECK(ash > 0);
  CHECK(ember > 0);
  INFO("cubes composés au pire : " << composed);
  CHECK(composed <= kMostComposed);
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
        REQUIRE(first.path_blocks[CubeRank(i, j)] == second.path_blocks[CubeRank(i - kShift, j)]);
        REQUIRE(first.ember_blocks[CubeRank(i, j)] == second.ember_blocks[CubeRank(i - kShift, j)]);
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
