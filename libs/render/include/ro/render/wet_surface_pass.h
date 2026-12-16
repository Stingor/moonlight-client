#pragma once

#include <glm/glm.hpp>

#include "ro/core/error.h"
#include "ro/render/camera.h"
#include "ro/render/gl_program.h"
#include "ro/render/sky_cover_map.h"

namespace ro::render {

// CE QUE LA PLUIE MOUILLE, peint dans l'image : le sol, les toits et les arbres
// foncent là où le ciel les voit, et luisent du ciel sous un angle rasant. Ce
// qui est à l'abri reste sec, et un mur se mouille moins qu'un toit.
//
// Elle se pose APRÈS le sol et les modèles, AVANT les corps et l'eau, comme
// l'occlusion ambiante — et sous la même condition : le tampon lié porte une
// profondeur de 24 bits et un stencil de 8. Voir `AmbientOcclusionPass`.
class WetSurfacePass {
 public:
  WetSurfacePass() = default;
  WetSurfacePass(const WetSurfacePass&) = delete;
  WetSurfacePass& operator=(const WetSurfacePass&) = delete;
  WetSurfacePass(WetSurfacePass&& other) noexcept;
  WetSurfacePass& operator=(WetSurfacePass&& other) noexcept;
  ~WetSurfacePass();

  [[nodiscard]] static core::Result<WetSurfacePass> Create();

  // Mouille le tampon lié. `wetness` de zéro à un ; nulle, elle ne coûte rien.
  // `sky_light` est ce que l'heure et l'averse laissent de la lumière.
  void Apply(const Camera& camera, float aspect_ratio, const SkyCoverMap& cover, float wetness,
             const glm::vec3& sky_light);

 private:
  void Release() noexcept;
  void ReleaseDepth() noexcept;
  bool EnsureDepth(int width, int height);

  GlProgram program_;
  unsigned int vertex_array_ = 0;
  unsigned int framebuffer_ = 0;
  unsigned int depth_texture_ = 0;
  int width_ = 0;
  int height_ = 0;
};

}  // namespace ro::render
