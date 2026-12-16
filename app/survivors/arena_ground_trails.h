#pragma once

#include <cstdint>
#include <vector>

#include "survivors/arena_ground_massif.h"

namespace moonclient {

// LES SOLS D'UN TERRAIN À MASSIFS, au-delà de sa roche de fond : des SENTIERS
// de cendre et la BRAISE au bord de la lave. Visuel seulement : `sim` n'en
// sait rien, aucune case n'y change de praticabilité.
//
// UN SENTIER suit une ligne de niveau d'un bruit de la graine : il serpente
// sans direction privilégiée, en croise d'autres, et s'arrête au pied d'un
// massif. Sa largeur suit un bruit lent qui l'efface par endroits ; des plaques
// de cendre s'y ajoutent. LA BRAISE entoure la lave sur quelques cases, d'une
// lisière irrégulière, et grimpe au pied des massifs qui la touchent.
//
// Les deux ne se touchent jamais : un cube du sol ne mêle que deux matières.

// À moins de tant de cases de la lave, aucune cendre.
inline constexpr std::int32_t kAshLavaGapCells = 9;
// La lisière la plus éloignée de la braise. Le bloc d'un cube fait quatre cases
// de côté : d'un coin à l'autre, trois pas en diagonale ne mènent pas de la
// braise à la cendre.
inline constexpr std::int32_t kEmberMostCells = 4;
static_assert(kAshLavaGapCells < kMassifMostCells);
static_assert(kEmberMostCells * kMassifStraightStep + 3 * kMassifDiagonalStep <
              kAshLavaGapCells * kMassifStraightStep);

// Vrai si la case (x, y) du monde est sur un sentier ou une plaque de cendre,
// lave et rocher mis à part.
[[nodiscard]] bool AshTrailAt(std::uint64_t run_seed, std::int32_t x, std::int32_t y);

// Un octet par case du carré [first, first + side)², par lignes du sud au nord.
struct CaveFloor {
  std::vector<std::uint8_t> ash;
  std::vector<std::uint8_t> ember;
};

// Les sols du carré de cases `grid`. `rock` et `lava` répondent jusqu'à
// kMassifMostCells au-delà.
[[nodiscard]] CaveFloor PaintCaveFloor(std::uint64_t run_seed, const CornerGrid& grid,
                                       const GroundCellAt& rock, const GroundCellAt& lava);

}  // namespace moonclient
