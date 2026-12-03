#pragma once

#include <array>
#include <string>

#include <glm/glm.hpp>

#include "ro/formats/image.h"

namespace ro::render {

// LE LISSAGE DES TEXTURES AGRANDIES : une image qui garde ses aplats nets et
// dont les contours en escalier deviennent des diagonales. Les sprites, le sol
// et les modèles s'en servent, chacun sous son propre réglage.
//
// Chaque pixel de l'écran tombe dans un quart d'un texel `E`. Ce quart touche
// deux voisins, `F` à côté et `H` au-dessus ou en dessous. Quand une arête
// passe entre `F` et `H` sans passer par `E`, le coin de `E` du côté de
// l'arête est repeint de la couleur du voisin qui ressemble le plus à `E`.
// L'arête se lit en comparant les différences de couleur de part et d'autre
// des deux diagonales du voisinage : celle où les couleurs changent le moins
// est la direction du contour. Un contour à pente douce ou raide repeint un
// coin plus large, coupé selon sa pente.
//
// Hors des coins repeints, le pixel prend la couleur de `E` telle quelle : les
// aplats ne se brouillent pas comme sous le filtrage linéaire.
//
// `strength` mêle ce résultat à l'échantillon linéaire ordinaire : zéro laisse
// l'image d'origine au bit près, un la donne entièrement lissée. Le lissage
// s'efface aussi quand la texture n'est pas agrandie : un texel plus petit qu'un
// pixel n'a pas de coin à repeindre.
//
// 🔴 UNE SEULE SOURCE pour le nuanceur et pour son témoin : les constantes
// ci-dessous s'écrivent dans le texte GLSL à sa compilation.
namespace texel_smoothing {

// La couleur se compare en luminance et en deux chrominances, comme un signal
// vidéo d'avant le HD.
inline constexpr std::array<float, 3> kLuma = {0.299F, 0.587F, 0.114F};
inline constexpr std::array<float, 3> kBlueChroma = {-0.169F, -0.331F, 0.5F};
inline constexpr std::array<float, 3> kRedChroma = {0.5F, -0.419F, -0.081F};

// Le poids de chaque écart dans la différence de deux couleurs, sur des canaux
// de zéro à un. La luminance pèse le plus : l'œil y lit les contours. L'alpha
// pèse autant qu'elle, pour que la silhouette se lisse comme un contour.
inline constexpr float kLumaWeight = 48.0F;
inline constexpr float kBlueChromaWeight = 7.0F;
inline constexpr float kRedChromaWeight = 6.0F;
inline constexpr float kAlphaWeight = 48.0F;

// Deux couleurs plus proches que ceci sont la même. Deux entrées distinctes
// d'une palette diffèrent d'au moins un deux-cent-cinquante-cinquième sur un
// canal, ce qui donne une différence d'au moins le double de ce seuil.
inline constexpr float kSameColorDistance = 0.01F;

// LA DIAGONALE DE L'ARÊTE l'emporte d'autant sur les quatre autres écarts.
inline constexpr float kEdgeDiagonalWeight = 4.0F;

// UNE PENTE DOUCE OU RAIDE se reconnaît à une diagonale au moins deux fois plus
// semblable que l'autre.
inline constexpr float kSlopeRatio = 2.0F;

// ET LE COIN SE COUPE ALORS selon une droite de pente un demi ou deux : celle
// qui joint le milieu d'un côté du texel à un coin du côté opposé.
inline constexpr float kSlopedLineGain = 2.0F;

// LE GROSSISSEMENT, en pixels d'écran par texel, où le lissage commence, puis
// celui où il est entier.
inline constexpr float kOnsetMagnification = 1.0F;
inline constexpr float kFullMagnification = 2.0F;

// Le plus petit pas de texel par pixel retenu : un quad vu par la tranche ne
// divise pas par zéro.
inline constexpr float kSmallestFootprint = 1.0e-4F;

}  // namespace texel_smoothing

// CE QUE LE LISSAGE LIT AU-DELÀ DU BORD DE LA TEXTURE : le texel du bord, ou
// celui du bord opposé pour une texture qui se répète. Il suit l'échantillonneur
// de la texture, sans quoi un motif répété se raccorderait mal à chaque tour.
enum class TexelEdges : int {
  kClamped = 0,
  kRepeated = 1,
};

// Le texte GLSL de `SmoothedTexel(sampler2D, vec2)`, à insérer dans un
// nuanceur de fragments. Il déclare ses deux uniformes : `u_smoothing`,
// l'intensité, et `u_smoothing_edges`, un `TexelEdges`. ⚠ TOUS DEUX VALENT ZÉRO
// tant que personne ne les pose : pas de lissage, bords bornés.
[[nodiscard]] std::string TexelSmoothingGlsl();

// LE TÉMOIN DU NUANCEUR, calculé par le processeur : la couleur que
// `SmoothedTexel` rend en `uv` d'une image RGBA, quand un pixel d'écran couvre
// `texels_per_pixel` texels. Canaux de zéro à un.
[[nodiscard]] std::array<float, 4> SmoothedTexelReference(const formats::Image& image, glm::vec2 uv,
                                                          glm::vec2 texels_per_pixel,
                                                          float strength,
                                                          TexelEdges edges = TexelEdges::kClamped);

}  // namespace ro::render
