#include "survivors/arena_ground_massif.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "survivors/arena_ground_relief.h"

namespace moonclient {
namespace {

// Le bruit des épaules, en ASCII : « CRAG ».
constexpr std::uint64_t kCragSalt = 0x4352'4147'0000'0000ULL;
constexpr double kCragPeriodCells = 5.0;
// LE PROFIL D'UN MASSIF, en unités par case : un escarpement sur ses premières
// cases, assez raide pour se lire infranchissable ; puis une épaule, sous la
// visée la plus rase de la caméra (tan 0,848, soit 4,2 unités par case), pour
// qu'un massif cache au plus deux ou trois cases derrière lui.
constexpr double kScarpCells = 3.0;
constexpr double kScarpUnitsPerCell = 7.0;
constexpr double kShoulderUnitsPerCell = 2.5;
// La part de la montée que le bruit retire ou ajoute.
constexpr double kCragShare = 0.4;

// La lumière au pied d'un massif, et à partir de combien de cases il la
// retrouve toute.
constexpr float kFootShade = 0.45F;
constexpr float kFullShadeCells = 7.0F;

// La part des collines des champs que garde le sol d'une grotte, et la
// distance à la lave où il la prend toute.
constexpr float kCaveFloorShare = 0.3F;
constexpr std::int32_t kCaveFloorFullDistance = kMassifMostDistance;

}  // namespace

std::vector<std::int32_t> CornerDistances(std::int32_t first, std::int32_t side,
                                          const GroundCellAt& source_corner) {
  const auto index = [side](std::int32_t x, std::int32_t y) {
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(side) +
           static_cast<std::size_t>(x);
  };
  std::vector<std::int32_t> distances(
      static_cast<std::size_t>(side) * static_cast<std::size_t>(side), kMassifMostDistance);
  for (std::int32_t y = 0; y < side; ++y) {
    for (std::int32_t x = 0; x < side; ++x) {
      if (source_corner(first + x, first + y)) distances[index(x, y)] = 0;
    }
  }
  const auto relax = [&](std::int32_t x, std::int32_t y, std::int32_t dx, std::int32_t dy) {
    const std::int32_t from_x = x + dx;
    const std::int32_t from_y = y + dy;
    if (from_x < 0 || from_y < 0 || from_x >= side || from_y >= side) return;
    const std::int32_t step = dx != 0 && dy != 0 ? kMassifDiagonalStep : kMassifStraightStep;
    std::int32_t& here = distances[index(x, y)];
    here = std::min(here, distances[index(from_x, from_y)] + step);
  };
  for (std::int32_t y = 0; y < side; ++y) {
    for (std::int32_t x = 0; x < side; ++x) {
      relax(x, y, -1, 0);
      relax(x, y, -1, -1);
      relax(x, y, 0, -1);
      relax(x, y, 1, -1);
    }
  }
  for (std::int32_t y = side - 1; y >= 0; --y) {
    for (std::int32_t x = side - 1; x >= 0; --x) {
      relax(x, y, 1, 0);
      relax(x, y, 1, 1);
      relax(x, y, 0, 1);
      relax(x, y, -1, 1);
    }
  }
  return distances;
}

bool CornerInside(const GroundCellAt& cell_at, std::int32_t x, std::int32_t y) {
  return cell_at(x - 1, y - 1) && cell_at(x, y - 1) && cell_at(x - 1, y) && cell_at(x, y);
}

bool CornerTouches(const GroundCellAt& cell_at, std::int32_t x, std::int32_t y) {
  return cell_at(x - 1, y - 1) || cell_at(x, y - 1) || cell_at(x - 1, y) || cell_at(x, y);
}

float MassifRiseUnits(std::uint64_t run_seed, double east, double north, std::int32_t distance) {
  if (distance <= 0) return 0.0F;
  const double cells =
      static_cast<double>(std::min(distance, kMassifMostDistance)) / kMassifStraightStep;
  const double crag =
      2.0 * VisualValueNoise(run_seed, kCragSalt, east, north, kCragPeriodCells) - 1.0;
  const double rise = std::min(cells, kScarpCells) * kScarpUnitsPerCell +
                      std::max(cells - kScarpCells, 0.0) * kShoulderUnitsPerCell;
  return static_cast<float>(rise * (1.0 + kCragShare * crag));
}

float MassifShade(std::int32_t distance) {
  if (distance <= 0) return 1.0F;
  const float cells = static_cast<float>(distance) / static_cast<float>(kMassifStraightStep);
  return std::lerp(kFootShade, 1.0F, std::min(cells / kFullShadeCells, 1.0F));
}

float CaveFloorUnits(float relief, std::int32_t lava_distance) {
  const float away = static_cast<float>(std::clamp(lava_distance, 0, kCaveFloorFullDistance)) /
                     static_cast<float>(kCaveFloorFullDistance);
  // Décalé d'une amplitude : le sol le plus bas reste à son niveau.
  return (relief - static_cast<float>(kGroundReliefMostUnits)) * kCaveFloorShare * away;
}

std::vector<float> RaiseMassifGround(std::uint64_t run_seed, const CornerGrid& grid,
                                     const GroundCellAt& rock, const GroundCellAt& lava,
                                     std::vector<float>& corners) {
  // Élargi de la borne : une distance se lit de la même façon dans toute fenêtre.
  const std::int32_t first = grid.first - kMassifMostCells;
  const std::int32_t side = grid.side + 2 * kMassifMostCells;
  const std::vector<std::int32_t> from_foot = CornerDistances(
      first, side, [&rock](std::int32_t x, std::int32_t y) { return !CornerInside(rock, x, y); });
  const std::vector<std::int32_t> from_lava = CornerDistances(
      first, side, [&lava](std::int32_t x, std::int32_t y) { return CornerTouches(lava, x, y); });
  std::vector<float> shades(corners.size(), 1.0F);
  for (std::int32_t row = 0; row < grid.side; ++row) {
    for (std::int32_t column = 0; column < grid.side; ++column) {
      const auto corner = static_cast<std::size_t>(row) * static_cast<std::size_t>(grid.side) +
                          static_cast<std::size_t>(column);
      if (corner >= corners.size()) return shades;
      const auto wide =
          static_cast<std::size_t>(row + kMassifMostCells) * static_cast<std::size_t>(side) +
          static_cast<std::size_t>(column + kMassifMostCells);
      corners[corner] = CaveFloorUnits(corners[corner], from_lava[wide]) -
                        MassifRiseUnits(run_seed, grid.world_x + grid.first + column,
                                        grid.world_y + grid.first + row, from_foot[wide]);
      shades[corner] = MassifShade(from_foot[wide]);
    }
  }
  return shades;
}

}  // namespace moonclient
