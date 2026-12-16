#include "survivors/arena_ground_trails.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "survivors/arena_ground_relief.h"

namespace moonclient {
namespace {

// Les sels, en ASCII : « WIND » et « BEND » pour le tracé, « FADE » pour la largeur,
// « ASHP » pour les plaques, « EMBR » pour la lisière de la braise.
constexpr std::uint64_t kWindSalt = 0x5749'4E44'0000'0000ULL;
constexpr std::uint64_t kBendSalt = 0x4245'4E44'0000'0000ULL;
constexpr std::uint64_t kFadeSalt = 0x4641'4445'0000'0000ULL;
constexpr std::uint64_t kAshSalt = 0x4153'4850'0000'0000ULL;
constexpr std::uint64_t kEmberSalt = 0x454D'4252'0000'0000ULL;

constexpr double kCellCentre = 0.5;

// LE TRACÉ : la ligne de niveau zéro d'un bruit à gradients et d'une octave
// plus courte, qui en casse les grandes courbes.
constexpr double kWindPeriodCells = 64.0;
constexpr double kBendPeriodCells = 17.0;
constexpr double kBendShare = 0.22;
constexpr double kHalfWidthCells = 2.4;
// La plus petite pente du bruit, par case, qui mesure l'écart à la ligne : sur
// un plat, un sentier s'évase au lieu de tout couvrir.
constexpr double kLeastSlope = 0.012;

// Sous ce niveau du bruit lent, le sentier s'efface ; il reprend sa largeur
// entière `1 / kFadeGain` plus haut.
constexpr double kFadePeriodCells = 38.0;
constexpr double kFadeFloor = 0.32;
constexpr double kFadeGain = 5.0;

constexpr double kAshPeriodCells = 17.0;
constexpr double kAshFloor = 0.88;

constexpr double kEmberPeriodCells = 5.0;
constexpr double kEmberLeastCells = 1.0;

[[nodiscard]] double WindAt(std::uint64_t run_seed, double east, double north) {
  return VisualGradientNoise(run_seed, kWindSalt, east, north, kWindPeriodCells) +
         kBendShare * VisualGradientNoise(run_seed, kBendSalt, east, north, kBendPeriodCells);
}

}  // namespace

bool AshTrailAt(std::uint64_t run_seed, std::int32_t x, std::int32_t y) {
  const double east = static_cast<double>(x) + kCellCentre;
  const double north = static_cast<double>(y) + kCellCentre;
  if (VisualValueNoise(run_seed, kAshSalt, east, north, kAshPeriodCells) > kAshFloor) return true;
  const double half =
      kHalfWidthCells *
      std::clamp(
          (VisualValueNoise(run_seed, kFadeSalt, east, north, kFadePeriodCells) - kFadeFloor) *
              kFadeGain,
          0.0, 1.0);
  if (half <= 0.0) return false;
  // L'écart à la ligne : la valeur du bruit sur sa pente.
  const double here = WindAt(run_seed, east, north);
  const double slope = std::hypot(WindAt(run_seed, east + 1.0, north) - here,
                                  WindAt(run_seed, east, north + 1.0) - here);
  return std::abs(here) < half * std::max(slope, kLeastSlope);
}

CaveFloor PaintCaveFloor(std::uint64_t run_seed, const CornerGrid& grid, const GroundCellAt& rock,
                         const GroundCellAt& lava) {
  const std::int32_t side = grid.side + 2 * kMassifMostCells;
  const std::vector<std::int32_t> from_lava =
      CornerDistances(grid.first - kMassifMostCells, side, lava);
  CaveFloor floor;
  const auto area = static_cast<std::size_t>(grid.side) * static_cast<std::size_t>(grid.side);
  floor.ash.reserve(area);
  floor.ember.reserve(area);
  for (std::int32_t row = 0; row < grid.side; ++row) {
    for (std::int32_t column = 0; column < grid.side; ++column) {
      const std::int32_t x = grid.first + column;
      const std::int32_t y = grid.first + row;
      const std::int32_t distance = from_lava[static_cast<std::size_t>(row + kMassifMostCells) *
                                                  static_cast<std::size_t>(side) +
                                              static_cast<std::size_t>(column + kMassifMostCells)];
      const bool ash = distance >= kAshLavaGapCells * kMassifStraightStep && !rock(x, y) &&
                       AshTrailAt(run_seed, grid.world_x + x, grid.world_y + y);
      bool ember = false;
      if (distance <= kEmberMostCells * kMassifStraightStep) {
        const double reach = std::lerp(kEmberLeastCells, static_cast<double>(kEmberMostCells),
                                       VisualValueNoise(run_seed, kEmberSalt, grid.world_x + x,
                                                        grid.world_y + y, kEmberPeriodCells));
        ember = static_cast<double>(distance) <= reach * kMassifStraightStep;
      }
      floor.ash.push_back(ash ? 1U : 0U);
      floor.ember.push_back(ember ? 1U : 0U);
    }
  }
  return floor;
}

}  // namespace moonclient
