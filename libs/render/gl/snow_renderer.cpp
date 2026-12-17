#include "ro/render/snow_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>

#include <glad/glad.h>

#include "ro/render/point_light_shader.h"

#include "falling_weather_glsl.h"

namespace ro::render {
namespace {

constexpr std::string_view kVersion = "#version 330 core\n";
constexpr float kMostFlakes = 6500.0F;
constexpr int kVerticesPerQuad = 6;
constexpr std::uint32_t kClockWrapMs = 3600000;
constexpr int kCoverUnit = 0;
constexpr float kNoWater = -1.0e9F;

constexpr std::string_view kVertexShader = R"GLSL(
uniform float u_pixel_angle;
uniform vec3 u_sky_light;

out vec2 v_plane;
out float v_alpha;
flat out vec3 v_light;

const float kFallHeight = 190.0;
// En unités du monde par seconde.
const float kFallSpeed = 21.0;
const float kSmallest = 0.26;
const float kLargest = 0.62;
// Un flocon ne passe pas sous ce demi-côté à l'écran : il scintillerait.
const float kHalfPixels = 0.9;
// Son balancement, et ce que le vent l'emporte sur toute sa chute.
const float kSway = 3.4;
const vec2 kDrift = vec2(26.0, 11.0);

void main() {
    uint rank = uint(gl_InstanceID);
    vec3 fixed_draw = Draw3(rank, 3u);
    float speed = mix(0.7, 1.3, fixed_draw.y);
    float fall = u_seconds * kFallSpeed * speed / kFallHeight + fixed_draw.x;
    float share = fract(fall);
    vec3 drawn = Draw3(rank, uint(floor(fall)) + 23u);
    vec2 landing = PlaceInSquare(drawn.xy);
    float above = (1.0 - share) * kFallHeight;
    float swing = u_seconds * mix(0.8, 1.7, fixed_draw.z) + drawn.z * 6.2832;
    // Le balancement s'éteint vers le sol : il se pose où il devait.
    float free = smoothstep(0.0, 12.0, above);
    vec2 place = landing - kDrift * (above / kFallHeight) +
                 vec2(sin(swing), cos(swing * 0.83)) * kSway * free;
    vec3 center = vec3(place.x, LandingHeight(landing) + above, place.y);

    vec3 toward_eye = u_eye - center;
    float distance_to_eye = length(toward_eye);
    vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), toward_eye));
    vec3 up = normalize(cross(toward_eye, right));
    float own = mix(kSmallest, kLargest, drawn.z * drawn.z);
    float half_side = max(own, kHalfPixels * u_pixel_angle * distance_to_eye);
    vec2 corner = kCorners[gl_VertexID];
    v_plane = vec2(corner.x, corner.y * 2.0 - 1.0);
    // Il naît en haut et s'éteint en touchant.
    v_alpha = FadeToEdge(landing) * smoothstep(0.0, 0.08, share) * smoothstep(0.0, 1.5, above) *
              clamp(own / half_side, 0.4, 1.0);
    // IL PREND LA LUMIÈRE DES FEUX AU POINT DU SOL QU'IL CACHE : à sa propre hauteur,
    // hors de leur portée, il passerait en point noir devant la neige qu'ils éclairent.
    float ground = center.y - above;
    float down = u_eye.y - center.y;
    vec3 lit_at = down > 1.0 ? u_eye - toward_eye * ((u_eye.y - ground) / down) : center;
    v_light = u_sky_light + (1.0 - exp(-PointLightingPulled(lit_at, 0.0))) * (1.0 - u_sky_light);
    gl_Position = u_view_projection *
                  vec4(center + (right * v_plane.x + up * v_plane.y) * half_side, 1.0);
}
)GLSL";

constexpr std::string_view kFragmentShader = R"GLSL(
in vec2 v_plane;
in float v_alpha;
flat in vec3 v_light;
out vec4 frag_color;

void main() {
    float soft = 1.0 - smoothstep(0.25, 1.0, length(v_plane));
    frag_color = vec4(v_light, v_alpha * soft * 0.95);
}
)GLSL";

}  // namespace

SnowRenderer::SnowRenderer(SnowRenderer&& other) noexcept { *this = std::move(other); }

SnowRenderer& SnowRenderer::operator=(SnowRenderer&& other) noexcept {
  if (this != &other) {
    Release();
    program_ = std::move(other.program_);
    vertex_array_ = std::exchange(other.vertex_array_, 0);
  }
  return *this;
}

SnowRenderer::~SnowRenderer() { Release(); }

void SnowRenderer::Release() noexcept {
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
    vertex_array_ = 0;
  }
}

core::Result<SnowRenderer> SnowRenderer::Create() {
  auto program = GlProgram::Link(
      WithPointLights(std::string(kVersion) + std::string(kSkyCoverGlsl) +
                          std::string(kFallingWeatherGlsl) + std::string(kVertexShader),
                      kPointLightGlsl),
      WithPointLights(std::string(kVersion) + std::string(kFragmentShader), ""));
  if (!program) {
    return std::unexpected(program.error());
  }
  SnowRenderer renderer;
  renderer.program_ = std::move(*program);
  glGenVertexArrays(1, &renderer.vertex_array_);
  return renderer;
}

void SnowRenderer::Draw(const Camera& camera, float aspect_ratio, const SkyCoverMap& cover,
                        float strength, std::optional<float> water_height,
                        const glm::vec3& sky_light, std::uint32_t now_ms,
                        const PointLightSet& points) const {
  if (strength <= 0.0F || vertex_array_ == 0 || camera.orthographic()) {
    return;
  }
  std::array<GLint, 4> viewport{};
  glGetIntegerv(GL_VIEWPORT, viewport.data());
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
  glBindVertexArray(vertex_array_);
  program_.Use();
  program_.SetMatrix4("u_view_projection",
                      camera.ProjectionMatrix(aspect_ratio) * camera.ViewMatrix());
  program_.SetVector3("u_eye", camera.Position());
  program_.SetVector3("u_look_at", camera.look_at);
  program_.SetFloat("u_seconds", static_cast<float>(now_ms % kClockWrapMs) / 1000.0F);
  program_.SetFloat("u_water_height", water_height.value_or(kNoWater));
  program_.SetFloat("u_pixel_angle", 2.0F * std::tan(glm::radians(camera.fov_degrees) / 2.0F) /
                                         static_cast<float>(std::max(viewport[3], 1)));
  program_.SetVector3("u_sky_light", sky_light);
  SetPointLightUniforms(program_, points);
  cover.SetUniforms(program_, kCoverUnit);
  glDrawArraysInstanced(GL_TRIANGLES, 0, kVerticesPerQuad,
                        static_cast<GLsizei>(kMostFlakes * std::min(strength, 1.0F)));

  glBindVertexArray(0);
  glBindTexture(GL_TEXTURE_2D, 0);
  glDisable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_TRUE);
}

}  // namespace ro::render
