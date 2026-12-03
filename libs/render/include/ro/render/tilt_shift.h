#pragma once

#include <array>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace ro::render {

// L'EFFET MAQUETTE : le haut et le bas de l'image se floutent, une bande au
// milieu reste nette, comme une photographie de maquette prise de près. La
// ville paraît une miniature posée sur une table.
//
// Le rayon du flou ne dépend que de la RANGÉE du pixel : nul dans la bande
// nette autour du joueur, qui se tient au milieu de l'écran, il grandit en
// douceur au-delà jusqu'à son plein. Deux passes, une par axe, prennent chacune
// neuf lectures pondérées, espacées d'un huitième du rayon de part et d'autre.
// À rayon nul, les neuf tombent sur le pixel : la bande nette est l'image même.
//
// 🔴 UNE SEULE SOURCE pour le nuanceur et pour son témoin : les constantes
// ci-dessous s'écrivent dans le texte GLSL à sa compilation.
namespace tilt_shift {

// La rangée nette, en part de la hauteur de l'image : le milieu.
inline constexpr float kFocusRow = 0.5F;

// La demi-hauteur de la bande nette, puis la hauteur de la rampe où le flou
// passe de rien à son plein, en part de la hauteur de l'image.
inline constexpr float kSharpHalfBand = 0.12F;
inline constexpr float kRampShare = 0.28F;

// Le rayon du flou à son plein, à pleine intensité, en part de la hauteur de
// l'image : neuf pixels en 1080 lignes.
inline constexpr float kFullRadiusShare = 0.008F;

// LES LECTURES D'UN AXE : le centre et quatre de chaque côté, pondérés par la
// huitième ligne du triangle de Pascal. Leur somme, le centre compté une fois
// et les côtés deux, vaut un.
inline constexpr int kTapReach = 4;
inline constexpr std::array<float, kTapReach + 1> kTapWeights = {
    70.0F / 256.0F, 56.0F / 256.0F, 28.0F / 256.0F, 8.0F / 256.0F, 1.0F / 256.0F};

}  // namespace tilt_shift

// Le texte GLSL de la passe, à insérer dans un nuanceur de fragments :
// `TiltShiftBlurredAt(vec2 pixel, vec2 axis)` floute selon un axe l'image liée
// à `u_source`, de taille `u_size` en pixels, à l'intensité `u_strength`.
[[nodiscard]] std::string TiltShiftGlsl();

// Le rayon du flou, en pixels, d'une rangée donnée en part de la hauteur.
[[nodiscard]] float TiltShiftRadiusPixels(float row_share, float height_pixels, float strength);

// UNE IMAGE EN COULEUR LINÉAIRE, rang par rang, du bas vers le haut comme une
// texture.
struct TiltShiftImage {
  int width = 0;
  int height = 0;
  std::vector<glm::vec3> texels;
};

// LE TÉMOIN DU NUANCEUR, calculé par le processeur : l'image après ses deux
// passes, l'horizontale puis la verticale.
[[nodiscard]] TiltShiftImage TiltShiftReference(const TiltShiftImage& image, float strength);

}  // namespace ro::render
