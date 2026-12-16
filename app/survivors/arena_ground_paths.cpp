#include "survivors/arena_ground_paths.h"

#include <array>
#include <cstddef>

#include "survivors/arena_ground_plan.h"

namespace moonclient {
namespace {

constexpr std::uint8_t kQuarterTurns = 4;
// Le plus grand rang d'un cube dans son motif de 4 × 4 cubes.
constexpr std::uint8_t kLastQuarter = 3;

// LES CARREAUX À LEUR QUART DE TOUR NUL, comme `GroundTextureRole` les décrit.
struct BaseTile {
  GroundTextureRole role;
  std::uint8_t corners;
};
constexpr std::array<BaseTile, 6> kBaseTiles{{
    {.role = GroundTextureRole::kPathFull, .corners = kDirtCorners},
    {.role = GroundTextureRole::kPathEdge, .corners = kDirtSouthWest | kDirtNorthWest},
    {.role = GroundTextureRole::kPathOuter, .corners = kDirtNorthWest},
    {.role = GroundTextureRole::kPathInner,
     .corners = kDirtSouthEast | kDirtNorthWest | kDirtNorthEast},
    // Deux coins opposés : aucun carreau ne les raccorde, la terre les couvre.
    {.role = GroundTextureRole::kPathFull, .corners = kDirtSouthWest | kDirtNorthEast},
    {.role = GroundTextureRole::kPathFull, .corners = kDirtSouthEast | kDirtNorthWest},
}};

}  // namespace

std::uint8_t TurnDirtCorners(std::uint8_t corners) noexcept {
  std::uint8_t turned = 0;
  if ((corners & kDirtSouthWest) != 0) turned |= kDirtSouthEast;
  if ((corners & kDirtSouthEast) != 0) turned |= kDirtNorthEast;
  if ((corners & kDirtNorthEast) != 0) turned |= kDirtNorthWest;
  if ((corners & kDirtNorthWest) != 0) turned |= kDirtSouthWest;
  return turned;
}

PathTile PathTileOf(std::uint8_t dirt_corners) noexcept {
  const std::uint8_t wanted = dirt_corners & kDirtCorners;
  if (wanted == 0) return PathTile{};
  for (const BaseTile& base : kBaseTiles) {
    std::uint8_t corners = base.corners;
    for (std::uint8_t turn = 0; turn < kQuarterTurns; ++turn) {
      if (corners == wanted) return PathTile{.role = base.role, .turn = turn};
      corners = TurnDirtCorners(corners);
    }
  }
  return PathTile{.role = GroundTextureRole::kPathFull};
}

// Le motif tourné se lit comme le pose le sol dessiné : un quart de tour
// envoie l'est du motif vers les v décroissants et le nord vers les u
// croissants.
TextureCube TextureCubeOf(std::uint8_t quarter_east, std::uint8_t quarter_north,
                          std::uint8_t turn) noexcept {
  const auto flip = [](std::uint8_t quarter) {
    return static_cast<std::uint8_t>(kLastQuarter - quarter);
  };
  switch (turn % kQuarterTurns) {
    case 1:
      return TextureCube{.u = quarter_north, .v = flip(quarter_east)};
    case 2:
      return TextureCube{.u = flip(quarter_east), .v = flip(quarter_north)};
    case 3:
      return TextureCube{.u = flip(quarter_north), .v = quarter_east};
    default:
      return TextureCube{.u = quarter_east, .v = quarter_north};
  }
}

MotifCube MotifCubeShowing(TextureCube shown, std::uint8_t turn) noexcept {
  const auto flip = [](std::uint8_t quarter) {
    return static_cast<std::uint8_t>(kLastQuarter - quarter);
  };
  switch (turn % kQuarterTurns) {
    case 1:
      return MotifCube{.quarter_east = flip(shown.v), .quarter_north = shown.u};
    case 2:
      return MotifCube{.quarter_east = flip(shown.u), .quarter_north = flip(shown.v)};
    case 3:
      return MotifCube{.quarter_east = shown.v, .quarter_north = flip(shown.u)};
    default:
      return MotifCube{.quarter_east = shown.u, .quarter_north = shown.v};
  }
}

std::vector<std::uint16_t> PathBlocksOfCubes(
    std::int32_t cubes_per_side,
    const std::function<bool(std::int32_t x, std::int32_t y)>& path_at) {
  std::vector<std::uint16_t> blocks;
  blocks.reserve(static_cast<std::size_t>(cubes_per_side) *
                 static_cast<std::size_t>(cubes_per_side));
  for (std::int32_t j = 0; j < cubes_per_side; ++j) {
    for (std::int32_t i = 0; i < cubes_per_side; ++i) {
      std::uint16_t block = 0;
      for (std::int32_t row = 0; row < kPathBlockSide; ++row) {
        for (std::int32_t column = 0; column < kPathBlockSide; ++column) {
          if (!path_at(i * kGroundCellsPerCube - 1 + column, j * kGroundCellsPerCube - 1 + row)) {
            continue;
          }
          block |= static_cast<std::uint16_t>(1U << (row * kPathBlockSide + column));
        }
      }
      blocks.push_back(block);
    }
  }
  return blocks;
}

std::vector<std::uint8_t> DirtCornersOfCubes(
    std::int32_t cubes_per_side,
    const std::function<bool(std::int32_t x, std::int32_t y)>& path_at) {
  constexpr std::int32_t kCellsPerCube = 2;
  constexpr std::int32_t kLeastPathCells = 2;
  const auto dirt = [&path_at](std::int32_t a, std::int32_t b) {
    const std::int32_t x = a * kCellsPerCube;
    const std::int32_t y = b * kCellsPerCube;
    return static_cast<std::int32_t>(path_at(x - 1, y - 1)) +
               static_cast<std::int32_t>(path_at(x, y - 1)) +
               static_cast<std::int32_t>(path_at(x - 1, y)) +
               static_cast<std::int32_t>(path_at(x, y)) >=
           kLeastPathCells;
  };
  std::vector<std::uint8_t> cubes;
  cubes.reserve(static_cast<std::size_t>(cubes_per_side) *
                static_cast<std::size_t>(cubes_per_side));
  for (std::int32_t j = 0; j < cubes_per_side; ++j) {
    for (std::int32_t i = 0; i < cubes_per_side; ++i) {
      std::uint8_t corners = 0;
      if (dirt(i, j)) corners |= kDirtSouthWest;
      if (dirt(i + 1, j)) corners |= kDirtSouthEast;
      if (dirt(i, j + 1)) corners |= kDirtNorthWest;
      if (dirt(i + 1, j + 1)) corners |= kDirtNorthEast;
      cubes.push_back(corners);
    }
  }
  return cubes;
}

}  // namespace moonclient
