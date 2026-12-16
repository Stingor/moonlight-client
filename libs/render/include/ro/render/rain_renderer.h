#pragma once

#include <cstdint>
#include <optional>

#include <glm/glm.hpp>

#include "ro/core/error.h"
#include "ro/render/camera.h"
#include "ro/render/gl_program.h"
#include "ro/render/sky_cover_map.h"

namespace ro::render {

// LA PLUIE QUI TOMBE : des filets d'eau dans le carré que vise la caméra, et une
// éclaboussure là où chacun touche. Une goutte s'arrête à ce que le ciel voit —
// un toit, une branche, le sol — ou à la nappe d'eau, où elle fait un rond.
//
// AUCUN SOMMET N'EST TÉLÉVERSÉ : chaque goutte se déduit de son rang et de
// l'heure. Elle tient à sa place dans le monde, et le carré qui suit la caméra
// ne l'emporte pas.
//
// À peindre APRÈS les corps et les effets : elle éprouve la profondeur sans
// l'écrire.
class RainRenderer {
 public:
  RainRenderer() = default;
  RainRenderer(const RainRenderer&) = delete;
  RainRenderer& operator=(const RainRenderer&) = delete;
  RainRenderer(RainRenderer&& other) noexcept;
  RainRenderer& operator=(RainRenderer&& other) noexcept;
  ~RainRenderer();

  [[nodiscard]] static core::Result<RainRenderer> Create();

  // `strength` de zéro à un. `water_height` est celle de la nappe au repos, ou
  // rien. `sky_light` est ce que l'heure et l'averse laissent de la lumière.
  void Draw(const Camera& camera, float aspect_ratio, const SkyCoverMap& cover, float strength,
            std::optional<float> water_height, const glm::vec3& sky_light,
            std::uint32_t now_ms) const;

 private:
  void Release() noexcept;

  GlProgram drops_;
  GlProgram splashes_;
  unsigned int vertex_array_ = 0;
};

}  // namespace ro::render
