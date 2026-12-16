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
inline constexpr float kGroundLavaLevelUnits = 1.5F;
inline constexpr float kGroundLavaDepthUnits = 8.0F;
// Le plus haut que la nappe ondule, de part et d'autre de son niveau.
inline constexpr float kGroundLavaMostWaveUnits = 0.1F;

// UN COIN DE CUBE S'ENFONCE tout à fait quand ses quatre cases sont de lave.
// LA RIVE est un coin que la lave touche sans l'entourer : la nappe s'arrête
// là, au bord des cases où l'on marche. Un cube tout de lave y descend juste
// sous elle, son voisin sec juste au-dessus : leur écart se perd dans la nappe.
// Un cube mêlé, au bord d'une mare qui ne suit pas les cubes (un lac), n'a pas
// de fond : sa pente ne mouille aucune case où l'on marche.
//
// UNE POINTE, un coin qu'une seule case de lave touche, reste au sec : la mare
// s'arrondit au lieu de montrer les carrés de ses cubes. Le bout de case
// bloquée qui y paraît sec est l'écart accepté ; l'inverse ne l'est pas.
inline constexpr std::int32_t kLavaCornerLeastCells = 2;
inline constexpr float kGroundLavaShoreGapUnits = 0.25F;
static_assert(kGroundLavaMostWaveUnits < kGroundLavaShoreGapUnits);

// Vrai si la case (x, y) de la fenêtre, ou de son tour, est de lave.
using GroundLavaAt = std::function<bool(std::int32_t x, std::int32_t y)>;

// Enfonce sous la nappe chaque coin des cubes de `cubes` (kGroundWindowCubes²,
// du sud au nord) que la lave touche assez, lue par `lava_at` jusque dans le
// tour de la fenêtre : deux fenêtres voisines enfoncent les mêmes coins.
void SinkLavaCorners(std::vector<PlannedCube>& cubes, const GroundLavaAt& lava_at);

}  // namespace moonclient
