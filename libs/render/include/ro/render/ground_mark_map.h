#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

#include "ro/core/error.h"
#include "ro/render/gl_program.h"
#include "ro/render/ground_marks.h"

namespace ro::render {

// LES MARQUES DU SOL, imprimées à chaque image dans une texture vue de dessus,
// autour de ce que vise la caméra : le rouge dit la neige tassée, le vert la neige
// fondue, le bleu le glaçon, l'alpha la neige posée par un sort. Le voile de neige
// la relit : voir `SnowSurfacePass`.
inline constexpr float kGroundMarkHalfSide = 230.0F;
inline constexpr int kGroundMarkTexels = 2048;

class GroundMarkMap {
 public:
  GroundMarkMap() = default;
  GroundMarkMap(const GroundMarkMap&) = delete;
  GroundMarkMap& operator=(const GroundMarkMap&) = delete;
  GroundMarkMap(GroundMarkMap&& other) noexcept;
  GroundMarkMap& operator=(GroundMarkMap&& other) noexcept;
  ~GroundMarkMap();

  [[nodiscard]] static core::Result<GroundMarkMap> Create();

  // Imprime les marques à l'instant `now_ms`. La cible liée et sa zone d'affichage
  // le restent.
  void Print(const GroundMarks& marks, const glm::vec3& look_at, std::uint32_t now_ms);

  // Pose ce que `kGroundMarkGlsl` lit dans `program`, en service, et lie la carte.
  void SetUniforms(const GlProgram& program, int texture_unit) const;

 private:
  struct Instance {
    // La place et les demi-côtés.
    glm::vec4 box;
    // Le cosinus et le sinus de sa direction, sa force, sa sorte.
    glm::vec4 look;
  };
  void Release() noexcept;

  GlProgram program_;
  unsigned int framebuffer_ = 0;
  unsigned int texture_ = 0;
  unsigned int vertex_array_ = 0;
  unsigned int vertex_buffer_ = 0;
  glm::vec2 center_{0.0F};
  bool empty_ = true;
  std::vector<Instance> instances_;
};

inline constexpr std::string_view kGroundMarkGlsl = R"GLSL(
uniform sampler2D u_ground_marks;
// Le centre (x, z), puis le demi-côté.
uniform vec3 u_ground_mark_square;

vec4 GroundMarksAt(vec2 world_xz) {
    vec2 uv = (world_xz - u_ground_mark_square.xy) / u_ground_mark_square.z * 0.5 + 0.5;
    vec2 edge = min(uv, 1.0 - uv);
    float held = smoothstep(0.0, 0.04, min(edge.x, edge.y));
    return texture(u_ground_marks, uv) * held;
}
)GLSL";

}  // namespace ro::render
