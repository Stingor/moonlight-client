#include "survivors/arena_ground_lava.h"

#include <array>
#include <cstddef>

namespace moonclient {
namespace {

// Les coins d'un cube dans l'ordre du GND, en cases depuis son coin sud-ouest.
constexpr std::array<std::array<std::int32_t, 2>, 4> kCubeCornerOffsets{{
    {0, 0},
    {kGroundCellsPerCube, 0},
    {0, kGroundCellsPerCube},
    {kGroundCellsPerCube, kGroundCellsPerCube},
}};

[[nodiscard]] bool LavaCorner(const GroundLavaAt& lava_at, std::int32_t x, std::int32_t y) {
  std::int32_t lava_cells = 0;
  for (std::int32_t dy = -1; dy <= 0; ++dy) {
    for (std::int32_t dx = -1; dx <= 0; ++dx) {
      if (lava_at(x + dx, y + dy)) ++lava_cells;
    }
  }
  return lava_cells >= kLavaCornerLeastCells;
}

}  // namespace

void SinkLavaCorners(std::vector<PlannedCube>& cubes, const GroundLavaAt& lava_at) {
  for (std::int32_t j = 0; j < kGroundWindowCubes; ++j) {
    for (std::int32_t i = 0; i < kGroundWindowCubes; ++i) {
      const auto index =
          static_cast<std::size_t>(j) * static_cast<std::size_t>(kGroundWindowCubes) +
          static_cast<std::size_t>(i);
      if (index >= cubes.size()) return;
      PlannedCube& cube = cubes[index];
      if (cube.wall) continue;
      for (std::size_t corner = 0; corner < kCubeCornerOffsets.size(); ++corner) {
        const std::int32_t x = i * kGroundCellsPerCube + kCubeCornerOffsets[corner][0];
        const std::int32_t y = j * kGroundCellsPerCube + kCubeCornerOffsets[corner][1];
        if (LavaCorner(lava_at, x, y)) cube.corner_height[corner] += kGroundLavaDepthUnits;
      }
    }
  }
}

}  // namespace moonclient
