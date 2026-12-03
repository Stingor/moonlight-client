#pragma once

#include <array>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace ro::render {

// L'OCCLUSION AMBIANTE : un point que le décor proche entoure reçoit moins de
// la lumière diffuse du ciel. Le pied d'un mur, le dessous d'un auvent, le
// creux entre deux rochers s'assombrissent ; un sol dégagé ne bouge pas.
//
// Elle se lit dans la PROFONDEUR de l'image, une fois le sol et les modèles
// peints. Chaque pixel redevient un point de l'espace de la caméra ; autour de
// lui, une demi-sphère tournée vers sa normale porte quelques points d'essai.
// Un point d'essai que la surface peinte à son endroit cache est occulté. La
// part des points occultés assombrit le pixel.
//
// Le motif des points tourne d'un pixel à l'autre, selon une matrice de quatre
// sur quatre ; un flou de quatre sur quatre, qui respecte les ruptures de
// profondeur, efface ensuite ce motif.
//
// 🔴 UNE SEULE SOURCE pour le nuanceur et pour son témoin : les constantes
// ci-dessous s'écrivent dans le texte GLSL à sa compilation.
namespace ambient_occlusion {

// Les points d'essai autour de chaque pixel.
inline constexpr int kSampleCount = 12;

// Le rayon de la demi-sphère, en unités du monde : la moitié d'une case.
inline constexpr float kRadiusUnits = 5.0F;

// Un point d'essai n'est occulté que si la surface le cache d'au moins ceci, en
// unités du monde, plus ce que la profondeur change d'un pixel au voisin. Sans
// cette marge, l'imprécision de la profondeur et de la normale assombrirait un
// sol plat.
inline constexpr float kBiasUnits = 0.1F;

// La longueur du point d'essai le plus proche, en part du rayon. Les points se
// serrent vers le centre, où l'occlusion compte le plus.
inline constexpr float kNearestSampleShare = 0.1F;

// Les longueurs se distribuent dans un autre ordre que les directions : ce pas,
// premier avec `kSampleCount`, les décorrèle.
inline constexpr int kLengthStride = 5;

// LA ROTATION DU MOTIF, pixel par pixel : un rang de zéro à quinze dans une
// matrice de Bayer, deux voisins y tombant loin l'un de l'autre.
inline constexpr int kNoiseSide = 4;
inline constexpr std::array<int, kNoiseSide * kNoiseSide> kNoiseOrder = {
    0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

// LE FLOU ne mêle que des pixels dont la profondeur diffère de moins de ceci, en
// unités du monde : l'ombre d'un mur ne déborde pas sur le sol loin derrière.
inline constexpr float kBlurDepthUnits = 2.0F;

// Une profondeur de un est le fond : rien n'y a été peint, rien n'y s'occulte.
inline constexpr float kSkyDepth = 1.0F;

}  // namespace ambient_occlusion

// LES DIRECTIONS D'ESSAI, dans le repère de la normale (z vers l'extérieur),
// chacune déjà à sa longueur en part du rayon.
[[nodiscard]] std::array<glm::vec3, ambient_occlusion::kSampleCount> OcclusionKernel();

// Le texte GLSL des deux passes, à insérer dans un nuanceur de fragments :
// `OcclusionAt(ivec2)` rend la lumière ambiante gardée en un pixel, de zéro à
// un, et `OcclusionBlurAt(sampler2D, ivec2)` floute ce qu'une première passe en
// a écrit. Ils lisent les uniformes `u_depth`, `u_projection`,
// `u_inverse_projection` et `u_strength`.
[[nodiscard]] std::string AmbientOcclusionGlsl();

// UNE IMAGE DE PROFONDEUR, telle que le tampon la garde : de zéro (le plan
// proche) à un (le fond), rang par rang, le premier en bas.
struct DepthImage {
  int width = 0;
  int height = 0;
  std::vector<float> depths;
};

// LE TÉMOIN DU NUANCEUR, calculé par le processeur : ce que `OcclusionAt`
// rend en `pixel`, avant le flou.
[[nodiscard]] float OcclusionReference(const DepthImage& depth, glm::ivec2 pixel,
                                       const glm::mat4& projection, float strength);

}  // namespace ro::render
