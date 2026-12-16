#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "ro/formats/gnd.h"
#include "ro/render/terrain_mesh.h"
#include "ro/render/water_depth_map.h"

namespace ro::render {

// OÙ L'EAU DE PLUIE S'ACCUMULE : le relief de la carte, rendu rugueux de quelques
// dixièmes d'unité, se remplit comme une vraie surface. L'eau coule vers les
// bords, les trous et les nappes ; ce qui ne peut pas s'écouler reste en flaque.
//
// Rien n'est posé au hasard : une pente n'a pas de creux, donc pas de flaque, et
// une place plate en a là où sa rugosité en creuse.

// Combien de points par côté de cube, et leur écart en unités du monde.
inline constexpr std::int32_t kPuddleSubdivisions = 4;
inline constexpr float kPuddleSpacing =
    kWorldUnitsPerCube / static_cast<float>(kPuddleSubdivisions);

// JUSQU'OÙ L'EAU MONTE, en unités du monde, au-dessus du sol le plus bas de son
// bassin : assez pour noyer les creux de la rugosité, pas ses bosses. Le fond
// d'une fosse n'en prend pas plus : la pluie n'y fait pas un lac. C'est aussi la
// plus grande profondeur d'une flaque.
inline constexpr float kDeepestPuddle = 0.40F;

// LE SOL À REMPLIR, un point au MILIEU de chaque quart de cube : jamais sur une
// arête, où deux cubes de hauteurs différentes se touchent. Rangée par rangée ;
// les rangées descendent en Z.
struct PuddleGround {
  std::int32_t columns = 0;
  std::int32_t rows = 0;
  // La coordonnée Z du bord proche de la première rangée.
  float row_zero_z = 0.0F;
  // En coordonnées du monde ; NaN là où l'eau s'en va : un trou, ou une nappe.
  std::vector<float> height;

  [[nodiscard]] std::size_t IndexOf(std::int32_t column, std::int32_t row) const noexcept {
    return static_cast<std::size_t>(row) * static_cast<std::size_t>(columns) +
           static_cast<std::size_t>(column);
  }
};

// Les flaques pleines : la profondeur de l'eau en chaque point, zéro au sec.
struct PuddleMap {
  PuddleGround ground;
  std::vector<float> depth;
};

// Lit le sol qui se dessine : plat ou arrondi, selon `ground_subdivisions`.
[[nodiscard]] PuddleGround ReadPuddleGround(const formats::GndMap& gnd, const WaterDepthMap& water,
                                            std::span<const std::uint8_t> invisible_tiles,
                                            std::int32_t ground_subdivisions);

// Remplit ce sol. Un travail d'une fraction de seconde sur une grande carte :
// il se fait hors de l'image, et ne touche à rien d'autre que ce qu'il reçoit.
[[nodiscard]] PuddleMap FillPuddles(PuddleGround ground);

// LA RUGOSITÉ DU SOL en un point du monde, en unités du monde : toujours la même
// au même endroit.
[[nodiscard]] float GroundRoughness(float world_x, float world_z);

}  // namespace ro::render
