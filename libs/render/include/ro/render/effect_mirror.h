#pragma once

#include <functional>
#include <optional>

#include <glm/glm.hpp>

#include "ro/render/effect_node_world.h"

namespace ro::render {

// LE REFLET DES EFFETS DANS L'EAU. Un effet se peint après la nappe et n'écrit
// pas sa profondeur : le reflet cherché dans l'image (`water_reflection.h`) ne
// peut pas le trouver. Il se peint donc une seconde fois, RETOURNÉ sous le plan
// de l'eau, dans une image à part que la nappe relit.

// PEINT LES EFFETS RETOURNÉS sous le plan d'eau de hauteur `water_level`, en
// coordonnées du monde, dans la cible liée. Faux quand il n'y avait rien à
// peindre. Vide : aucun effet ne se reflète.
using MirroredEffectsPaint = std::function<bool(float water_level)>;

// La symétrie par rapport au plan horizontal de hauteur `water_level`, et l'œil
// qu'elle retourne. Sans niveau, rien ne bouge.
[[nodiscard]] glm::mat4 MirrorAcrossWater(std::optional<float> water_level);
[[nodiscard]] glm::vec3 MirroredEye(const glm::vec3& eye, std::optional<float> water_level);

// SOUS QUELLE HAUTEUR rien ne se peint : le plan de l'eau, un rien plus haut, pour que
// le sol qui la porte ne s'y reflète pas. Sans niveau, tout se peint.
[[nodiscard]] float LowestMirroredHeight(std::optional<float> water_level);

// REDRESSE UN COIN DE PANNEAU pour son reflet : le point que l'œil voit au même
// endroit de l'écran, mais dans le plan VERTICAL qui passe par `foot` et fait
// face à la caméra. Un panneau face à l'écran penche en arrière avec la
// plongée : retourné tel quel, il s'écraserait jusqu'à disparaître à
// quarante-cinq degrés. Pris sur la ligne de vue, le reflet tombe sous ce que
// l'écran montre, jusqu'à ses bords. `view_forward` est l'axe de visée. Une vue
// presque d'aplomb ne voit plus ce plan : le coin y reste où il est.
[[nodiscard]] glm::vec3 StandOnSightLine(const glm::vec3& corner, const glm::vec3& eye,
                                         const glm::vec3& foot, const glm::vec3& view_forward);

// Redresse autour de son centre un quad qui fait face à la caméra. Voir
// `EffectQuadFacesCamera`.
[[nodiscard]] EffectWorldQuad StandQuadUp(const EffectWorldQuad& quad, const glm::vec3& eye,
                                          const glm::vec3& view_forward);

}  // namespace ro::render
