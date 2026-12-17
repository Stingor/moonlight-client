#pragma once

#include <cstdint>
#include <optional>

#include <glm/glm.hpp>

#include "ro/core/error.h"
#include "ro/render/camera.h"
#include "ro/render/gl_program.h"
#include "ro/render/point_lights.h"
#include "ro/render/sky_cover_map.h"

namespace ro::render {

// LES FLOCONS, dans le carré que vise la caméra : chacun descend à son pas en se
// balançant, et s'éteint sur ce qu'il touche. Comme la pluie, ils se déduisent de
// leur rang et de l'heure, et tiennent à leur place dans le monde. Voir
// `RainRenderer`.
class SnowRenderer {
 public:
  SnowRenderer() = default;
  SnowRenderer(const SnowRenderer&) = delete;
  SnowRenderer& operator=(const SnowRenderer&) = delete;
  SnowRenderer(SnowRenderer&& other) noexcept;
  SnowRenderer& operator=(SnowRenderer&& other) noexcept;
  ~SnowRenderer();

  [[nodiscard]] static core::Result<SnowRenderer> Create();

  void Draw(const Camera& camera, float aspect_ratio, const SkyCoverMap& cover, float strength,
            std::optional<float> water_height, const glm::vec3& sky_light, std::uint32_t now_ms,
            const PointLightSet& points = PointLightSet()) const;

 private:
  void Release() noexcept;

  GlProgram program_;
  unsigned int vertex_array_ = 0;
};

}  // namespace ro::render
