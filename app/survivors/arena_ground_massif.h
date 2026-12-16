#pragma once

#include <cstdint>
#include <functional>
#include <vector>

namespace moonclient {

// LE RELIEF D'UN TERRAIN À MASSIFS : `sim` dit les cases de rocher et de lave
// (`TerrainChunk::wall`, `TerrainChunk::lava`) ; `app` fait monter le sol sous
// les premières, de plus en plus haut vers le cœur du massif, au lieu d'y
// dresser un mur. Visuel seulement. Les hauteurs sont celles du GND : monter,
// c'est une valeur négative.

// LA DISTANCE se compte en cinquièmes de case : un pas droit en vaut cinq, une
// diagonale sept. En entiers, et bornée, elle ne dépend pas de la fenêtre qui
// la calcule.
inline constexpr std::int32_t kMassifStraightStep = 5;
inline constexpr std::int32_t kMassifDiagonalStep = 7;
inline constexpr std::int32_t kMassifMostCells = 12;
inline constexpr std::int32_t kMassifMostDistance = kMassifMostCells * kMassifStraightStep;

// Vrai si la case (x, y) est de la sorte cherchée.
using GroundCellAt = std::function<bool(std::int32_t x, std::int32_t y)>;

// LA DISTANCE DE CHAQUE COIN de case à la source la plus proche, bornée à
// kMassifMostDistance, sur le carré de coins [first, first + side)², rangé par
// lignes du sud au nord. Le coin (x, y) est le coin sud-ouest de la case (x, y).
[[nodiscard]] std::vector<std::int32_t> CornerDistances(std::int32_t first, std::int32_t side,
                                                        const GroundCellAt& source_corner);

// Un coin est DANS le rocher quand ses quatre cases en sont ; il touche la lave
// quand l'une d'elles en est.
[[nodiscard]] bool CornerInside(const GroundCellAt& cell_at, std::int32_t x, std::int32_t y);
[[nodiscard]] bool CornerTouches(const GroundCellAt& cell_at, std::int32_t x, std::int32_t y);

// Ce dont monte un coin à `distance` du pied du massif, en unités du GND, au
// point (east, north) du monde : zéro au pied, un escarpement raide, puis une
// épaule plus douce, qu'un bruit de la graine rend accidentés.
[[nodiscard]] float MassifRiseUnits(std::uint64_t run_seed, double east, double north,
                                    std::int32_t distance);

// La part de lumière, dans [0, 1], que garde un coin à `distance` du pied :
// toute sur le sol, peu au pied de l'escarpement, davantage vers le sommet.
[[nodiscard]] float MassifShade(std::int32_t distance);

// LE SOL D'UNE GROTTE ondule, mais ne descend jamais sous la nappe de lave : la
// part des collines `relief` qu'il garde monte avec la distance à la lave.
[[nodiscard]] float CaveFloorUnits(float relief, std::int32_t lava_distance);

// UN CARRÉ DE COINS de la fenêtre : de `first` à `first + side` (exclu) sur
// chaque axe, la case (0, 0) de la fenêtre étant (world_x, world_y) du monde.
struct CornerGrid {
  std::int32_t world_x = 0;
  std::int32_t world_y = 0;
  std::int32_t first = 0;
  std::int32_t side = 0;
};

// Change les collines de `corners`, rangées par lignes sur `grid`, en sol de
// grotte et en massifs, et rend la part de lumière de chaque coin. `rock` et
// `lava` répondent jusqu'à kMassifMostCells au-delà du carré.
[[nodiscard]] std::vector<float> RaiseMassifGround(std::uint64_t run_seed, const CornerGrid& grid,
                                                   const GroundCellAt& rock,
                                                   const GroundCellAt& lava,
                                                   std::vector<float>& corners);

}  // namespace moonclient
