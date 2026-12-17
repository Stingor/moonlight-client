#pragma once

#include <memory>

#include <glm/glm.hpp>

#include "ro/core/error.h"
#include "ro/render/camera.h"
#include "ro/render/gl_program.h"
#include "ro/render/ground_mark_map.h"
#include "ro/render/point_lights.h"
#include "ro/render/sky_cover_map.h"

namespace ro::render {

class WaterSceneCopy;

// LE VOILE DE NEIGE, peint dans l'image sur le sol, les toits et les arbres : là
// où le ciel les voit, et d'autant plus qu'ils sont à plat. Il prend par
// plaques, puis se rejoint. Ce qui est à l'abri reste nu.
//
// LES OMBRES DE LA CARTE RESTENT DESSOUS : la neige s'assombrit là où l'image
// l'était, sans quoi une place blanchie perdrait tout relief.
//
// Elle se pose APRÈS le sol et le décor, avant les corps. ⚠ DANS LA CIBLE DE LA
// SCÈNE SEULEMENT, la seule dont la profondeur se copie.
class SnowSurfacePass {
 public:
  SnowSurfacePass();
  SnowSurfacePass(const SnowSurfacePass&) = delete;
  SnowSurfacePass& operator=(const SnowSurfacePass&) = delete;
  SnowSurfacePass(SnowSurfacePass&& other) noexcept;
  SnowSurfacePass& operator=(SnowSurfacePass&& other) noexcept;
  ~SnowSurfacePass();

  [[nodiscard]] static core::Result<SnowSurfacePass> Create();

  // `cover_share`, l'épaisseur du voile, de zéro à un. `marks` y imprime les pas,
  // les fontes, les glaçons et la neige des sorts, que `marked` annonce : ceux-là
  // se voient même sans voile, et même à l'abri. `sky_light` est ce que l'heure et
  // le ciel laissent de la lumière ; `points`, les lampes et les feux, qui
  // l'éclairent comme ils éclairent le sol.
  void Apply(const Camera& camera, float aspect_ratio, const SkyCoverMap& cover,
             const GroundMarkMap& marks, bool marked, float cover_share, const glm::vec3& sky_light,
             const PointLightSet& points = PointLightSet());

 private:
  void Release() noexcept;

  GlProgram program_;
  std::unique_ptr<WaterSceneCopy> scene_;
  unsigned int vertex_array_ = 0;
};

}  // namespace ro::render
