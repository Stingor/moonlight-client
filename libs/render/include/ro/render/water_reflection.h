#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace ro::render {

// LES REFLETS DANS L'EAU : la berge, les arbres, les maisons et les
// personnages se mirent dans la nappe.
//
// Le reflet se cherche DANS L'IMAGE DÉJÀ PEINTE : la couleur et la profondeur
// de la scène se copient juste avant l'eau. Pour chaque point de la nappe, le
// rayon de l'œil se réfléchit sur l'eau, plane et horizontale, puis avance à
// pas croissants ; chaque pas se projette à l'écran et se compare à la
// profondeur de la scène. Un pas qui passe DERRIÈRE une surface, alors que le
// précédent était devant, borne peut-être un impact. 🔴 TOUT COMME UN PAS QUI
// TOMBE SUR UNE SURFACE PLUS LOINTAINE que celle que voyait le précédent, le
// ciel par exemple : entre les deux, le rayon a pu franchir le bord d'une
// silhouette — le haut d'une tête — que le pas, trop long, a enjambé. Le pas
// se découpe alors en tranches, dont la première qui passe derrière la scène
// borne l'impact, et quatre bissections affinent le point.
//
// 🔴 L'IMPACT N'EST RETENU QUE SI LE RAYON TRAVERSE LA SURFACE : au point
// affiné, il doit la toucher, à la largeur de la bissection près, ET le
// dernier point devant elle doit voir la même surface, pas une plus lointaine.
// Un rayon qui passe DERRIÈRE un objet — un cordage, une herbe, un corps — ne
// le touche pas, et un rayon passé sous un objet qui remonte derrière lui
// jusqu'à son bord bas ne l'a pas traversé : il poursuit sa marche, et l'objet
// ne se reflète ni plusieurs fois, ni en traînée, ni à la place de ce qu'il
// cache. Un rayon qui sort de l'image, ou qui ne touche rien, ne reflète rien :
// l'eau garde sa couleur.
//
// Le reflet s'efface vers les bords de l'image et avec la distance parcourue,
// pour qu'un reflet qui s'interrompt ne coupe pas net.
//
// 🔴 UNE SEULE SOURCE pour le nuanceur et pour son témoin : les constantes
// ci-dessous s'écrivent dans le texte GLSL à sa compilation.
namespace water_reflection {

// LA MARCHE : son nombre de pas, le premier en unités du monde, et ce que
// chaque pas grandit sur le précédent. Elle couvre ainsi quatre cents unités.
inline constexpr int kMarchSteps = 32;
inline constexpr float kFirstStepUnits = 2.0F;
inline constexpr float kStepGrowth = 1.1F;
// Les tranches d'un pas qui a franchi une surface, puis les bissections de la
// tranche qui la borne.
inline constexpr int kSliceSteps = 8;
inline constexpr int kRefineSteps = 4;

// Ce qu'un impact peut manquer la surface, en unités de distance à l'œil, en
// plus de la largeur de sa bissection : l'arrondi de la profondeur copiée.
inline constexpr float kHitToleranceUnits = 2.0F;

// La distance parcourue au-delà de laquelle un reflet s'est effacé.
inline constexpr float kFarthestUnits = 300.0F;

// La part du bord de l'image où le reflet s'efface.
inline constexpr float kEdgeFadeShare = 0.08F;

// Ce que le reflet prend de l'eau, à pleine intensité et en plein milieu.
inline constexpr float kReflectionShare = 0.6F;

// L'INTENSITÉ LA PLUS FORTE que la page propose : au-delà, l'eau ne montre
// presque plus que l'image reflétée.
inline constexpr float kStrengthMax = 0.5F;

}  // namespace water_reflection

// Le texte GLSL à insérer dans un nuanceur de fragments :
// `WaterReflectionAt(vec3 world)` rend la couleur reflétée en un point de la
// nappe et sa part, de zéro à un. Il lit ses uniformes `u_reflect_*`,
// `u_scene_color` et `u_scene_depth` : voir `WaterRenderer`.
[[nodiscard]] std::string WaterReflectionGlsl();

// LA SCÈNE COPIÉE, telle que le nuanceur la relit : sa couleur et sa
// profondeur de fenêtre (de zéro à un), rang par rang, du bas vers le haut.
struct ReflectionScene {
  int width = 0;
  int height = 0;
  std::vector<glm::vec3> color;
  std::vector<float> depth;
  glm::mat4 view_projection{1.0F};
  // Les deux termes de la projection qui rendent la distance à l'œil d'une
  // profondeur : `projection[2][2]` et `projection[3][2]`.
  glm::vec2 depth_terms{0.0F};
  glm::vec3 eye{0.0F};
};

// LE TÉMOIN DU NUANCEUR, calculé par le processeur : la couleur reflétée et sa
// part, en un point de la nappe.
[[nodiscard]] glm::vec4 WaterReflectionReference(const ReflectionScene& scene,
                                                 const glm::vec3& world, float strength);

}  // namespace ro::render
