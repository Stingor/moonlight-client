#pragma once

#include <cstdint>
#include <memory>

#include <glm/glm.hpp>

#include "ro/core/error.h"
#include "ro/render/camera.h"
#include "ro/render/gl_program.h"
#include "ro/render/puddle_map.h"
#include "ro/render/puddle_mirror.h"
#include "ro/render/sky_cover_map.h"

namespace ro::render {

class WaterEffectMirror;
class WaterSceneCopy;

// LES FLAQUES, peintes sur le sol de l'image : elles s'étendent des creux vers
// leurs bords à mesure que l'eau monte, renvoient le ciel, le décor et les
// personnages, et se rident sous les gouttes.
//
// Le reflet du DÉCOR se cherche dans l'image déjà peinte, comme celui d'une nappe :
// voir `water_reflection.h` — sauf là où l'eau est à la hauteur de la flaque que vise
// la caméra, où le sol et le décor se peignent retournés eux aussi : rien n'y manque. Celui des
// CORPS se peint à part, retourné sous leurs pieds : voir `puddle_mirror.h`. 🔴 ELLES SE PEIGNENT
// DONC AVANT LES CORPS, qui se refléteraient sinon deux fois, et qui se tiennent dessus. Seul le
// SOL en porte : un toit, un pont ou un corps n'est pas à sa hauteur, et ce qui est à l'abri reste
// sec.
//
// ⚠ DANS LA CIBLE DE LA SCÈNE SEULEMENT, la seule dont la profondeur se copie.
class PuddlePass {
 public:
  PuddlePass();
  PuddlePass(const PuddlePass&) = delete;
  PuddlePass& operator=(const PuddlePass&) = delete;
  PuddlePass(PuddlePass&& other) noexcept;
  PuddlePass& operator=(PuddlePass&& other) noexcept;
  ~PuddlePass();

  [[nodiscard]] static core::Result<PuddlePass> Create();

  // Les flaques d'une carte. Une carte vide n'en montre aucune.
  void Upload(PuddleMap map);

  // `fullness` de zéro à un : des creux à sec aux flaques pleines. `rain` ride
  // leur surface. `sky_light` est ce que l'heure et l'averse laissent de lumière.
  // `mirror` peint ce qui s'y mire ; vide, le décor seul s'y reflète.
  void Draw(const Camera& camera, float aspect_ratio, const SkyCoverMap& cover, float fullness,
            float rain, const glm::vec3& sky_light, std::uint32_t now_ms,
            const PuddleMirrorPaint& mirror = PuddleMirrorPaint());

 private:
  void Release() noexcept;

  GlProgram program_;
  std::unique_ptr<WaterSceneCopy> scene_;
  std::unique_ptr<WaterEffectMirror> bodies_;
  std::unique_ptr<WaterEffectMirror> decor_;
  PuddleMap map_;
  unsigned int vertex_array_ = 0;
  unsigned int map_texture_ = 0;
  glm::vec2 map_size_{0.0F};
  float row_zero_z_ = 0.0F;
};

}  // namespace ro::render
