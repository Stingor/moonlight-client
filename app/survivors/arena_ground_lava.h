#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "survivors/arena_ground_plan.h"

namespace moonclient {

// LES MARES DE LAVE DU SOL GÉNÉRÉ : `sim` les dit case par case
// (`TerrainChunk::lava`) ; `app` les peint comme l'eau de lave des cartes, une
// nappe du RSW sous le sol et des cubes qui s'y enfoncent. Rien ici ne change
// une case.
//
// Le sol d'une arène est à la hauteur zéro ; la nappe se tient un peu sous lui,
// assez pour qu'aucun cube plat ne s'y mouille, et un cube de mare descend plus
// bas qu'elle. Les hauteurs comptent vers le bas, comme dans le GND.
inline constexpr float kGroundLavaLevelUnits = 3.0F;
inline constexpr float kGroundLavaDepthUnits = 8.0F;

// UN COIN DE CUBE S'ENFONCE quand au moins tant des quatre cases qui le
// touchent sont de lave : une mare d'une case de large, à cheval sur deux
// cubes, reste visible.
inline constexpr std::int32_t kLavaCornerLeastCells = 2;

// Vrai si la case (x, y) de la fenêtre, ou de son tour, est de lave.
using GroundLavaAt = std::function<bool(std::int32_t x, std::int32_t y)>;

// Enfonce sous la nappe chaque coin des cubes de `cubes` (kGroundWindowCubes²,
// du sud au nord) que la lave touche assez, lue par `lava_at` jusque dans le
// tour de la fenêtre : deux fenêtres voisines enfoncent les mêmes coins.
void SinkLavaCorners(std::vector<PlannedCube>& cubes, const GroundLavaAt& lava_at);

}  // namespace moonclient
