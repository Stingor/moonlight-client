#pragma once

#include <cstdint>
#include <string_view>

#include <glm/glm.hpp>

#include "ro/core/error.h"
#include "ro/render/gl_program.h"
#include "ro/render/model_renderer.h"
#include "ro/render/terrain_mesh.h"
#include "ro/render/terrain_renderer.h"

namespace ro::render {

// CE QUE LE CIEL VOIT DE LA CARTE : la hauteur de la première surface rencontrée
// en tombant, sol, toit ou feuillage. Une goutte s'y arrête, et ce qui est plus
// bas qu'elle est à l'abri.
//
// Une vue droite de dessus, sur un carré autour de ce que vise la caméra. Elle
// ne se repeint que quand la caméra s'en éloigne, ou quand le sol ou le décor
// changent : rien n'y bouge d'une image à l'autre.

// Le demi-côté du carré, en unités du monde, et sa finesse.
inline constexpr float kSkyCoverHalfSide = 400.0F;
inline constexpr int kSkyCoverTexels = 1024;

// Le cadre de la vue : où elle se tient, et les hauteurs qu'elle couvre.
struct SkyCoverFrame {
  glm::vec2 center{0.0F};
  float lowest = 0.0F;
  float height_span = 1.0F;
};

// La matrice qui regarde la carte de dessus : la surface la plus HAUTE a la
// profondeur la plus faible.
[[nodiscard]] glm::mat4 SkyCoverProjection(const SkyCoverFrame& frame);

class SkyCoverMap {
 public:
  SkyCoverMap() = default;
  SkyCoverMap(const SkyCoverMap&) = delete;
  SkyCoverMap& operator=(const SkyCoverMap&) = delete;
  SkyCoverMap(SkyCoverMap&& other) noexcept;
  SkyCoverMap& operator=(SkyCoverMap&& other) noexcept;
  ~SkyCoverMap();

  [[nodiscard]] static core::Result<SkyCoverMap> Create();

  // Repeint la carte si elle ne vaut plus pour `look_at`. `models` nul : un sol
  // sans décor. La cible liée et sa zone d'affichage le restent.
  void Refresh(const TerrainRenderer& terrain, const TerrainMesh& mesh, const ModelRenderer* models,
               const ModelClock* clock, const glm::vec3& look_at);

  // Pose ce que `kSkyCoverGlsl` lit dans `program`, en service, et lie la carte.
  void SetUniforms(const GlProgram& program, int texture_unit) const;

 private:
  // Ce que la carte peinte montrait : elle vaut tant que rien n'en change.
  struct Painted {
    const ModelRenderer* models = nullptr;
    std::uint64_t terrain_uploads = 0;
    std::uint64_t model_uploads = 0;
    bool valid = false;
  };

  void Release() noexcept;

  unsigned int framebuffer_ = 0;
  unsigned int depth_ = 0;
  SkyCoverFrame frame_;
  Painted painted_;
};

// LA HAUTEUR DE CE QUE LE CIEL VOIT à l'aplomb d'un point, et la part de ciel
// qu'un point reçoit. Hors de la carte, tout est à découvert.
inline constexpr std::string_view kSkyCoverGlsl = R"GLSL(
uniform sampler2D u_sky_cover;
// Le centre (x, z), puis le demi-côté.
uniform vec3 u_sky_cover_square;
// La hauteur la plus basse, puis l'étendue.
uniform vec2 u_sky_cover_heights;

vec2 SkyCoverUv(vec2 world_xz) {
    return (world_xz - u_sky_cover_square.xy) / u_sky_cover_square.z * 0.5 + 0.5;
}

bool SkyCoverHolds(vec2 uv) {
    return all(greaterThan(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0)));
}

float SkyCoverHeight(vec2 world_xz) {
    float depth = textureLod(u_sky_cover, SkyCoverUv(world_xz), 0.0).r;
    return u_sky_cover_heights.x + (1.0 - depth) * u_sky_cover_heights.y;
}

// Sous cet écart, en unités du monde, un point EST la surface que le ciel voit.
const float kSkyCoverTolerance = 2.5;

float SkyExposure(vec3 world) {
    if (!SkyCoverHolds(SkyCoverUv(world.xz))) {
        return 1.0;
    }
    float texel = 2.0 * u_sky_cover_square.z / float(textureSize(u_sky_cover, 0).x);
    float open = 0.0;
    for (int row = -1; row <= 1; ++row) {
        for (int column = -1; column <= 1; ++column) {
            vec2 near = world.xz + vec2(float(column), float(row)) * texel * 1.5;
            open += 1.0 - smoothstep(kSkyCoverTolerance, kSkyCoverTolerance * 2.0,
                                     SkyCoverHeight(near) - world.y);
        }
    }
    return open / 9.0;
}
)GLSL";

}  // namespace ro::render
