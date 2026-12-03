#pragma once

#include <array>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace ro::render {

// LE HALO DES EFFETS : la lumière qu'un sort AJOUTE à l'image déborde autour
// de lui, comme un éclat trop vif pour l'œil. Un Storm Gust, un Magnus, une
// Warp Portal brillent ; le décor, les personnages et les fumées, qui ne
// s'ajoutent pas à l'image, n'en reçoivent aucun.
//
// La lumière des effets mélangés en ADDITION s'accumule à part, dans une
// image de lueur. Elle se réduit trois fois de moitié ; chaque réduction se
// floute ; et la somme pondérée des trois, agrandie à la taille de la scène,
// s'ajoute à l'image. Les réductions donnent au halo sa portée sans multiplier
// les lectures : le flou d'un niveau couvre deux fois plus d'écran que celui
// du précédent.
//
// 🔴 UNE SEULE SOURCE pour le nuanceur et pour son témoin : les constantes
// ci-dessous s'écrivent dans le texte GLSL à sa compilation.
namespace bloom {

// Les réductions : un demi, un quart, un huitième de la scène.
inline constexpr int kLevelCount = 3;

// Le poids de chaque réduction dans le halo. Le premier niveau le serre autour
// de l'effet, le dernier le porte loin ; leur somme vaut un.
inline constexpr std::array<float, kLevelCount> kLevelWeights = {0.5F, 0.3F, 0.2F};

// LE FLOU D'UN NIVEAU, en deux passes, une par axe : sept texels pondérés par
// la sixième ligne du triangle de Pascal, du centre vers un bord. Leur somme,
// le centre compté une fois et les côtés deux, vaut un.
inline constexpr int kBlurReach = 3;
inline constexpr std::array<float, kBlurReach + 1> kBlurWeights = {20.0F / 64.0F, 15.0F / 64.0F,
                                                                   6.0F / 64.0F, 1.0F / 64.0F};

// Le halo à pleine intensité, en part de la lueur qui l'a produit : plus d'un,
// pour qu'il se voie aussi autour d'un effet pâle.
inline constexpr float kFullStrengthGain = 1.5F;

}  // namespace bloom

// Le texte GLSL des passes, à insérer dans un nuanceur de fragments :
// `BloomReducedAt(sampler2D, ivec2)` réduit de moitié, `BloomBlurredAt(sampler2D,
// ivec2, ivec2)` floute selon un axe, `BloomHaloAt(vec2)` somme les niveaux
// liés à `u_levels[]` et rend ce qui s'ajoute à la scène, à l'intensité
// `u_strength`.
[[nodiscard]] std::string BloomGlsl();

// UNE IMAGE DE LUEUR, en couleur linéaire et sans plafond, rang par rang.
struct GlowImage {
  int width = 0;
  int height = 0;
  std::vector<glm::vec3> texels;
};

// LE TÉMOIN DU NUANCEUR, calculé par le processeur : le halo qui s'ajoute à
// chaque pixel de la scène, à la taille de la lueur.
[[nodiscard]] GlowImage BloomReference(const GlowImage& glow, float strength);

}  // namespace ro::render
