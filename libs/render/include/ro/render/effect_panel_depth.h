#pragma once

#include <array>

#include <glm/glm.hpp>

#include "ro/render/sprite_billboard.h"

namespace ro::render {

// LA PROFONDEUR D'UN PANNEAU D'EFFET, celle qui le fait cacher par le décor
// sans que le sol le coupe.
//
// Un panneau d'effet fait face à l'écran, ancré en l'air au-dessus de son point
// au sol. La caméra plonge : ce que le panneau montre SOUS le niveau de ce
// point recouvre à l'écran du terrain plus proche que lui, et ce terrain
// mangerait sa moitié basse. Le panneau prend donc UNE profondeur pour ses
// quatre coins : la plus proche du terrain plat qu'il recouvre, moins une
// marge. Le sol ne l'entame plus ; un arbre, un mur ou une statue qui se
// dressent devant lui le cachent.
//
// L'écran ne bouge pas : chaque coin glisse le long de son propre rayon de
// visée. Ce qui en sort est la position dont le renderer tire la profondeur.

// La marge prise sur le terrain, en unités du monde : une demi-cellule, pour
// qu'une pente douce sous l'effet ne l'entame pas non plus.
inline constexpr float kEffectPanelGroundClearance = 2.5F;

// `forward` est l'axe de visée, unitaire ; `ground` le point au sol sous
// l'ancre.
[[nodiscard]] std::array<glm::vec3, 4> EffectPanelDepthCorners(
    const std::array<glm::vec3, 4>& corners, glm::vec3 ground, glm::vec3 eye, glm::vec3 forward);

// UN PANNEAU D'EFFET PASSE DEVANT LE CORPS QUI SE TIENT SUR SON POINT D'APPUI.
//
// Le client peint l'image d'un `.str` au plan proche : aucun acteur ne la
// cache, et l'enclume d'un affinage se dessine sur le torse de l'affineur. Ici
// le décor la cache encore — voir plus haut —, mais un corps debout ne doit
// pas. Or un corps prend la profondeur de son PLAN VERTICAL, qui se rapproche
// de l'œil à mesure qu'il monte (`BillboardDepthCorners`), alors que le panneau
// reste à celle de son point au sol : le haut du porteur passait devant.
//
// Chaque coin prend donc au plus la profondeur que prendrait, au même pixel,
// un corps debout sur `ground`, moins `kEffectAheadOfBearer`. Rien ne bouge à
// l'écran ; seul ce qui était plus loin que le porteur se rapproche.
//
// `pixels_from_ground` sont les coins du quad en pixels de sprite autour de
// `ground`, l'ordonnée vers le bas, comme ceux d'un sprite.
//
// La marge vaut un dixième de cellule devant le corps, son avance comprise :
// assez pour trancher, trop peu pour passer devant un décor que le porteur a
// devant lui.
inline constexpr float kEffectAheadOfBearer = kSpriteGroundClearance;

[[nodiscard]] std::array<glm::vec3, 4> EffectAheadOfBearerDepthCorners(
    const std::array<glm::vec3, 4>& depth_corners,
    const std::array<glm::vec2, 4>& pixels_from_ground, glm::vec3 ground, glm::vec3 eye,
    const BillboardBasis& basis);

}  // namespace ro::render
