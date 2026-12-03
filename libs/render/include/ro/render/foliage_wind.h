#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <glm/glm.hpp>

#include "ro/formats/image.h"

namespace ro::render {

// LA VÉGÉTATION AU VENT : les feuilles des arbres, des buissons, des lianes et
// des herbes ondulent, le tronc et l'écorce restent immobiles.
//
// Seuls les modèles dont le NOM dit un feuillage ondulent (voir
// `ModelSwaysInWind`), et de ceux-là, seules les textures DÉCOUPÉES : la
// feuille l'est, l'écorce non. Comme bien des arbres peignent les deux dans une
// même texture, le balancement croît aussi avec la hauteur : le pied reste
// planté, la cime ondule. Chaque sommet se déplace à l'horizontale, d'une
// rafale lente qui traverse la carte et d'un frémissement plus vif ; les deux
// tiennent leur phase de la position du sommet dans le monde, si bien que deux
// arbres voisins ne battent pas ensemble. Le soleil et les lumières lisent le
// même nuanceur : l'ombre des feuilles bouge avec elles.
//
// 🔴 UNE SEULE SOURCE pour le nuanceur et pour son témoin : les constantes
// ci-dessous s'écrivent dans le texte GLSL à sa compilation.
namespace foliage_wind {

// Le sens du vent, à plat : un vecteur unitaire du plan du sol.
inline constexpr float kDirectionX = 0.8F;
inline constexpr float kDirectionZ = 0.6F;

// LA RAFALE : son ampleur, en unités du monde à pleine intensité, sa période,
// et ce que sa phase tourne par unité parcourue dans le sens du vent.
inline constexpr float kGustUnits = 0.8F;
inline constexpr float kGustPeriodSeconds = 4.0F;
inline constexpr float kGustRadiansPerUnit = 0.02F;

// LE FRÉMISSEMENT : plus petit, plus vif, et qui change d'une feuille à
// l'autre.
inline constexpr float kFlutterUnits = 0.3F;
inline constexpr float kFlutterPeriodSeconds = 0.8F;
inline constexpr float kFlutterRadiansPerUnitX = 0.15F;
inline constexpr float kFlutterRadiansPerUnitZ = 0.19F;

// LE PIED NE BOUGE PAS : le balancement croît avec la hauteur du sommet dans son
// modèle, nul sur cette part basse — racines, souche, bas du tronc —, plein à
// la cime. Une texture qui peint l'écorce avec les feuilles reste ainsi
// plantée dans le sol.
inline constexpr float kRootedShare = 0.3F;

// ⚠ L'HORLOGE DU VENT REBOUCLE à ce multiple des deux périodes : un sinus d'un
// grand nombre de secondes perd sa précision, et un rebouclage qui n'en
// serait pas un multiple ferait sauter chaque feuille.
inline constexpr float kClockWrapSeconds = 400.0F;

}  // namespace foliage_wind

// Vrai pour un modèle dont le nom de fichier dit un feuillage : arbre,
// buisson, liane, herbe, fleur, palmier. Le nom est celui du RSW, en CP949 ;
// le dossier ne compte pas, et un socle, un pilier, une caisse ou une clôture
// de bois n'ondulent pas.
[[nodiscard]] bool ModelSwaysInWind(std::string_view rsm_file);

// Vrai pour une texture découpée, déjà passée à sa couleur clé : au moins un
// texel vide. C'est une feuille ; l'écorce n'en a pas.
[[nodiscard]] bool TextureHasHoles(const formats::Image& image);

// L'horloge du vent, rebouclée, en secondes, à l'heure `now_ms` du jeu.
[[nodiscard]] float FoliageWindSeconds(std::uint64_t now_ms);

// Vrai pour une pose qui retourne son modèle : l'axe vertical du maillage y
// descend dans le monde, et son pied est en haut de son emprise.
[[nodiscard]] bool StandsUpsideDown(const glm::mat4& instance);

// LA HAUTEUR D'UN SOMMET DANS SON MODÈLE, de zéro au pied à un à la cime :
// `model_y` dans l'emprise verticale du maillage, de `low_y` à `high_y`. Un
// maillage plat est tout entier pied.
[[nodiscard]] float ModelHeightShare(float model_y, float low_y, float high_y, bool upside_down);

// Le texte GLSL à insérer dans un nuanceur de sommets :
// `FoliageWindOffset(vec3 world)` rend le déplacement d'un sommet, à
// l'intensité `u_wind` et à l'heure `u_wind_seconds`, et
// `FoliageSwayShare(float height_share)` la part qu'il en prend à sa hauteur.
[[nodiscard]] std::string FoliageWindGlsl();

// LES TÉMOINS DU NUANCEUR, calculés par le processeur.
[[nodiscard]] glm::vec3 FoliageWindOffset(const glm::vec3& world, float wind_seconds,
                                          float strength);
[[nodiscard]] float FoliageSwayShare(float height_share);

}  // namespace ro::render
