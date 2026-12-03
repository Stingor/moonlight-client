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
// profondeur de la scène. Le premier pas qui passe DERRIÈRE une surface,
// d'au plus l'épaisseur admise, a touché : quatre bissections affinent le
// point, et sa couleur se mêle à l'eau. Un rayon qui sort de l'image, ou qui
// ne touche rien, ne reflète rien : l'eau garde sa couleur.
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
inline constexpr int kRefineSteps = 4;

// L'épaisseur qu'on prête à une surface, en unités de distance à l'œil : un
// rayon passé derrière elle de plus que cela est passé sous elle, pas dedans.
inline constexpr float kThicknessUnits = 20.0F;

// La distance parcourue au-delà de laquelle un reflet s'est effacé.
inline constexpr float kFarthestUnits = 300.0F;

// La part du bord de l'image où le reflet s'efface.
inline constexpr float kEdgeFadeShare = 0.08F;

// Ce que le reflet prend de l'eau, à pleine intensité et en plein milieu.
inline constexpr float kReflectionShare = 0.6F;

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
