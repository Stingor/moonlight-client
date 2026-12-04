#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "ro/formats/gnd.h"
#include "ro/render/lava_glow.h"
#include "ro/render/water_depth_map.h"
#include "ro/render/water_plane.h"

namespace ro::render {

// L'ÉCUME DU RIVAGE : une frange blanche là où la nappe touche le sol, qui
// avance et recule avec la houle, et des rouleaux qui viennent s'y briser.
//
// Le client d'origine n'en a pas : sa nappe coupe le sol sans rien y marquer.
//
// L'écume se pose en SURIMPRESSION de la nappe, sur les seuls cubes de bord.
// Ses sommets portent la DISTANCE AU RIVAGE de la nappe au repos, mesurée à
// l'horizontale, et la pente moyenne du fond entre ce rivage et eux. La houle
// déplace la ligne au dessin : la vague qui monte de `h` la repousse de
// `h / pente` vers la terre, et c'est ce qui la fait respirer.
//
// 🔴 LA DISTANCE EST UN CHAMP CONTINU sur toute la carte : elle se lit sur une
// grille commune, et deux cubes voisins portent la même valeur sur leur arête.
// La tirer de la pente LOCALE du sol — la profondeur divisée par la pente du
// triangle — la ferait sauter à chaque arête de triangle, et les rouleaux se
// briseraient en marches droites.
//
// Aucune dépendance à OpenGL, comme la nappe : le banc éprouve quels cubes
// reçoivent de l'écume et ce que leurs sommets portent.

// Les sous-carreaux par côté d'un cube de bord. Ceux du sol arrondi : la
// profondeur échantillonnée y tombe alors sur les sommets mêmes du terrain.
inline constexpr std::int32_t kShoreFoamSubdivisions = kWaterDepthSubdivisions;

// JUSQU'OÙ L'ÉCUME S'AVANCE SUR L'EAU, en unités du monde depuis le rivage —
// un cube en compte dix. Au-delà, les rouleaux se sont éteints.
inline constexpr float kShoreFoamReach = 7.0F;

// LES BORNES DE LA PENTE qui convertit la houle en avancée de la ligne, en
// hauteur par unité du monde. Sur un fond presque plat, une vague d'une unité
// lancerait la ligne à des cubes de là ; contre une paroi, la pente est
// verticale et la ligne ne bouge pas.
inline constexpr float kShoreFoamMinSlope = 0.2F;
inline constexpr float kShoreFoamMaxSlope = 8.0F;

struct ShoreFoamVertex {
  // Dans le repère du monde, à l'altitude de la nappe AU REPOS.
  std::array<float, 3> position{};
  // Les coordonnées de la texture d'eau en ce point : l'écume s'y déchire.
  std::array<float, 2> texture_uv{};
  // Où le sommet tombe dans son cube : `across` de 0 à gauche à 1 à droite,
  // `along` de 0 au bord proche à 1 au fond. Le shader y interpole la houle
  // comme la nappe l'interpole entre ses quatre coins.
  std::array<float, 2> cube_uv{};
  // LA DIAGONALE DU COIN DU FOND À GAUCHE de son cube, en indices de cube : la
  // houle des trois autres coins s'en déduit. Voir `WaterVertex::wave_step`.
  float wave_step = 0.0F;
  // LA PROFONDEUR DU SOL SOUS LA NAPPE AU REPOS, en unités du fichier :
  // positive quand le sol est sous l'eau, négative quand il émerge.
  float ground_depth = 0.0F;
  // LA DISTANCE AU RIVAGE de la nappe au repos, en unités du monde, à
  // l'horizontale : positive sur l'eau, négative sur la terre. Un sommet loin
  // de tout rivage porte `kShoreFoamFar`.
  float shore_distance = 0.0F;
  // La pente moyenne du fond entre ce rivage et le sommet, en hauteur par
  // unité du monde, bornée à [`kShoreFoamMinSlope`, `kShoreFoamMaxSlope`].
  float shore_slope = 0.0F;
};

// La distance d'un sommet qu'aucun rivage n'approche, en unités du monde.
inline constexpr float kShoreFoamFar = 1000.0F;

// Les sommets d'une zone d'eau à la suite : chacune a sa houle.
struct ShoreFoamZone {
  formats::GndWaterZone settings;
  std::uint32_t first_vertex = 0;
  std::uint32_t vertex_count = 0;
};

struct ShoreFoam {
  std::vector<ShoreFoamVertex> vertices;
  std::vector<ShoreFoamZone> zones;
  // LA GRILLE DES PROFONDEURS sur laquelle la rive s'est mesurée. La nappe y
  // prend sa teinte : elle se rebâtit avec le sol, comme l'écume.
  WaterDepthMap depth_map;
  // LA GRILLE DE LA LUEUR DE LA LAVE, vide sur une carte qui n'en a pas : elle
  // suit le sol elle aussi, et voyage donc avec l'écume. `BuildShoreFoam` ne
  // la bâtit pas, il lui manque les images de l'eau : voir `BuildLavaGlowMap`.
  LavaGlowMap lava_glow;

  [[nodiscard]] bool empty() const noexcept { return vertices.empty(); }
};

// BÂTIT L'ÉCUME des cubes d'eau de `cover` qu'un rivage approche : un cube
// dont un point, à un instant de la houle ou à un autre, est à moins de
// `kShoreFoamReach` de la ligne d'eau.
//
// 🔴 LE SOL EST CELUI QUI SE DESSINE : `ground_subdivisions` est celui du
// terrain, plat (deux triangles par cube) ou arrondi. Une écume calculée sur
// l'autre sol ne rejoindrait pas la ligne où la nappe coupe le terrain, et
// laisserait une bande d'eau nue entre les deux.
//
// UNE PAROI EN REÇOIT AUSSI : le rivage passe alors au pied du mur, et l'eau
// y bat comme sur une plage. Un trou de la carte n'en est pas un.
[[nodiscard]] ShoreFoam BuildShoreFoam(const formats::GndMap& gnd, const WaterCover& cover,
                                       std::span<const std::uint8_t> invisible_tiles,
                                       std::int32_t ground_subdivisions);

// Ce que dure un cycle de rouleaux, du large au rivage.
inline constexpr std::uint32_t kShoreFoamCycleMs = 3500;

// L'avance des rouleaux, de 0 à 1 sur un cycle : ils naissent au large et se
// brisent sur la ligne du rivage.
[[nodiscard]] float ShoreFoamCycleAt(std::uint32_t elapsed_ms);

}  // namespace ro::render
