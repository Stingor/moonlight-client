#pragma once

#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "ro/render/camera.h"
#include "ro/render/puddle_map.h"
#include "ro/render/sprite_renderer.h"

namespace ro::render {

// LE REFLET DES CORPS DANS LES FLAQUES. Il ne se cherche pas dans l'image peinte,
// comme celui du décor : un sprite y est un panneau, dont le bas, sous ses pieds, a
// la profondeur du sol ; aucun rayon ne le touche, et le reflet commencerait à côté
// des pieds. Les corps se peignent donc une seconde fois, RETOURNÉS sous le bas de
// ce qu'ils montrent : le reflet y touche son porteur.

// Le point du sol que l'œil voit au bas du corps, qui peint jusqu'à `bottom_pixels` sous
// son origine : voir `SpriteRenderer::PaintedBottomPixels`.
[[nodiscard]] glm::vec3 PaintedFoot(const DrawnActor& body, const Camera& camera,
                                    float bottom_pixels);

// LES PIEDS DE L'IMAGE, et la flaque où chacun se mire. ⚠ LA CARTE EST PRÊTÉE.
class PuddleFeet {
 public:
  // `bottom_of` rend le bas peint d'un corps.
  using BottomOf = std::function<float(const ComposedActor& body)>;
  PuddleFeet(const PuddleMap& puddles, const Camera& camera, BottomOf bottom_of)
      : puddles_(&puddles), camera_(&camera), bottom_of_(std::move(bottom_of)) {}

  // Les corps dont les halos et les voiles prennent les pieds.
  void Learn(std::span<const DrawnActor> bodies);

  // Les pieds de `actor` et la hauteur de l'eau devant lui, du côté de l'œil ; rien
  // s'il n'y en a pas d'assez proche pour montrer son reflet.
  [[nodiscard]] std::optional<MirrorFoot> Of(const DrawnActor& actor) const;

 private:
  [[nodiscard]] glm::vec3 FootOf(const DrawnActor& actor) const;
  struct Known {
    glm::vec3 ground_position{0.0F};
    glm::vec3 foot{0.0F};
  };
  const PuddleMap* puddles_;
  const Camera* camera_;
  BottomOf bottom_of_;
  std::vector<Known> known_;
};

// La hauteur du sol sous une flaque en ce point, ou rien s'il est sec.
[[nodiscard]] std::optional<float> PuddleLevelAt(const PuddleMap& puddles, float world_x,
                                                 float world_z);

// La hauteur de la flaque la plus proche de ce point, ou rien s'il n'y en a pas d'assez
// proche.
[[nodiscard]] std::optional<float> NearestPuddleLevel(const PuddleMap& puddles,
                                                      const glm::vec3& place);

// CE QUI SE MIRE DANS LES FLAQUES, peint dans la cible liée.
struct PuddleMirrorPaint {
  // Les corps et les effets, chacun sous ses pieds. Faux quand il n'y avait rien.
  std::function<bool(const PuddleMap& puddles)> bodies;
  // LE SOL ET LE DÉCOR retournés sous UN plan, celui de la flaque que vise la caméra.
  // ⚠ IL EFFACE LA CIBLE. Une flaque d'une autre hauteur cherche les siens dans
  // l'image.
  std::function<void(float water_level)> decor;
};

}  // namespace ro::render
