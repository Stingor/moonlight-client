#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "ro/formats/gnd.h"
#include "ro/formats/image.h"
#include "ro/render/terrain_mesh.h"
#include "ro/render/water_plane.h"

namespace ro::render {

// LA PROFONDEUR DE L'EAU, partout où il y en a : la hauteur du sol DESSINÉ sous
// la nappe au repos, sur une grille de `kWaterDepthSubdivisions` points par
// côté de cube. L'écume du rivage y mesure sa distance, et la nappe y prend sa
// teinte et sa transparence.
//
// Les indices de point sont GLOBAUX : le point (i, j) tombe dans le cube
// (i / N, j / N), à `across = (i mod N) / N` et `along = (j mod N) / N`, et la
// dernière colonne d'un cube est la première du suivant. La grille ne couvre
// que l'emprise de l'eau, élargie de quelques cubes de terre.

inline constexpr std::int32_t kWaterDepthSubdivisions = 4;
// Le pas de la grille, en unités du monde.
inline constexpr float kWaterDepthSpacing =
    kWorldUnitsPerCube / static_cast<float>(kWaterDepthSubdivisions);

struct WaterDepthMap {
  std::int32_t first_column = 0;
  std::int32_t first_row = 0;
  std::int32_t columns = 0;
  std::int32_t rows = 0;
  // La coordonnée Z du monde où tombe la rangée globale ZÉRO : les rangées
  // descendent en Z, d'un pas par rangée.
  float row_zero_z = 0.0F;
  // Sous la nappe au repos, en unités du FICHIER : positive sous l'eau,
  // négative sur la terre, NaN sur un trou de la carte. Rangée par rangée.
  std::vector<float> depth;

  [[nodiscard]] bool empty() const noexcept { return depth.empty(); }
  [[nodiscard]] bool Holds(std::int32_t i, std::int32_t j) const noexcept {
    return i >= first_column && j >= first_row && i < first_column + columns &&
           j < first_row + rows;
  }
  [[nodiscard]] std::size_t IndexOf(std::int32_t i, std::int32_t j) const noexcept {
    return static_cast<std::size_t>(j - first_row) * static_cast<std::size_t>(columns) +
           static_cast<std::size_t>(i - first_column);
  }
  // NaN hors de la grille.
  [[nodiscard]] float At(std::int32_t i, std::int32_t j) const noexcept {
    return Holds(i, j) ? depth[IndexOf(i, j)] : std::nanf("");
  }
};

// Bâtit la grille sur l'emprise des cubes d'eau de `cover`, élargie de
// `margin_cubes` de chaque côté. Vide sans eau.
//
// 🔴 LE SOL EST CELUI QUI SE DESSINE : `ground_subdivisions` est celui du
// terrain, plat ou arrondi. Voir `BuildShoreFoam`.
[[nodiscard]] WaterDepthMap BuildWaterDepthMap(const formats::GndMap& gnd, const WaterCover& cover,
                                               std::span<const std::uint8_t> invisible_tiles,
                                               std::int32_t ground_subdivisions,
                                               std::int32_t margin_cubes);

// LA HAUTEUR DE LA NAPPE AU REPOS au-dessus d'un point du monde, ou rien quand
// il est au sec. `ground_height` est celle du sol en ce point. La grille dit
// qu'il y a de l'eau ; la hauteur est celle de la zone la plus proche de ce
// qu'elle mesure.
[[nodiscard]] std::optional<float> WaterHeightAbove(const WaterDepthMap& map,
                                                    std::span<const WaterZoneMesh> zones,
                                                    float ground_height, float world_x,
                                                    float world_z);

// LA HAUTEUR DU SOL PLAT en un point d'un cube, dans le sens du fichier : les
// deux triangles du terrain, coupés par la diagonale qui va du coin du fond à
// gauche au coin proche à droite — celle que pose le maillage. Une
// interpolation bilinéaire s'en écarterait au milieu du cube.
[[nodiscard]] float FlatGroundHeightIn(const std::array<float, 4>& corner_height, float across,
                                       float along);

// La profondeur la plus grande que l'image de la grille distingue, en unités
// du fichier. Au-delà, l'eau est aussi sombre qu'elle peut l'être.
inline constexpr float kWaterDepthRange = 48.0F;

// L'IMAGE DE LA GRILLE pour la carte graphique, un texel par point : le rouge
// porte la profondeur ramenée à [0, `kWaterDepthRange`], MULTIPLIÉE par le
// vert, qui dit si le point est mesuré. Ainsi prémultipliée, elle se filtre
// sans que le bord d'un trou ne tire la profondeur vers zéro : le shader
// divise l'un par l'autre. Un sol émergé vaut une profondeur nulle.
[[nodiscard]] formats::Image WaterDepthImage(const WaterDepthMap& map);

}  // namespace ro::render
