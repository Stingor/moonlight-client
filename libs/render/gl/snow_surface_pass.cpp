#include "ro/render/snow_surface_pass.h"

#include <string>
#include <string_view>
#include <utility>

#include <glad/glad.h>

#include "scene_surface_glsl.h"
#include "water_scene_copy.h"

namespace ro::render {
namespace {

constexpr std::string_view kVersion = "#version 330 core\n";
constexpr std::string_view kFragmentShader = R"GLSL(
uniform sampler2D u_color;
uniform float u_cover;
uniform vec3 u_sky_light;

out vec4 frag_color;

const vec3 kSnowColor = vec3(0.97, 0.985, 1.0);
// Ce que la neige laisse deviner de ce qu'elle couvre, au plus épais.
const float kDeepest = 0.93;
// Ce qu'une face verticale en garde : le haut d'un mur, une branche.
const float kSteepShare = 0.22;
// La luminosité de l'image sous laquelle la neige est à l'ombre, et la neige d'une
// ombre pleine.
const float kLitGround = 0.5;
const float kShadedSnow = 0.60;
// LE VENT POUSSE LA NEIGE SOUS LE BORD D'UN ABRI, de tant d'unités.
const float kShelterEdge = 17.0;

void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy);
    if (texelFetch(u_depth, texel, 0).r >= 1.0) {
        discard;
    }
    vec3 world = WorldAt(texel);
    vec3 normal = NormalAt(world, texel);
    float lying = mix(kSteepShare, 1.0, smoothstep(0.25, 0.75, normal.y));

    // ELLE PREND PAR PLAQUES : trois grains de taches, du large au fin.
    float patches = 0.5 * Patches(world.xz / 21.0) + 0.32 * Patches(world.xz / 6.0) +
                    0.18 * Patches(world.xz / 1.7);
    float reached = u_cover * lying * SkyExposure(world, normal, kShelterEdge);
    float amount = smoothstep(patches * 0.75, patches * 0.75 + 0.22, reached) * kDeepest;
    if (amount <= 0.0) {
        discard;
    }
    float brightness = dot(texelFetch(u_color, texel, 0).rgb, vec3(0.299, 0.587, 0.114));
    float lit = mix(kShadedSnow, 1.0, smoothstep(0.0, kLitGround, brightness));
    // Le modelé d'une couche épaisse, et le grain des cristaux.
    float relief = 0.97 + 0.05 * (Patches(world.xz / 4.0) - 0.5) + 0.05 * (Hash(floor(world.xz * 5.0)) - 0.5);
    frag_color = vec4(kSnowColor * u_sky_light * (lit * relief), amount);
}
)GLSL";

constexpr int kDepthUnit = 0;
constexpr int kColorUnit = 1;
constexpr int kCoverUnit = 2;

}  // namespace

SnowSurfacePass::SnowSurfacePass() = default;

SnowSurfacePass::SnowSurfacePass(SnowSurfacePass&& other) noexcept { *this = std::move(other); }

SnowSurfacePass& SnowSurfacePass::operator=(SnowSurfacePass&& other) noexcept {
  if (this != &other) {
    Release();
    program_ = std::move(other.program_);
    scene_ = std::move(other.scene_);
    vertex_array_ = std::exchange(other.vertex_array_, 0);
  }
  return *this;
}

SnowSurfacePass::~SnowSurfacePass() { Release(); }

void SnowSurfacePass::Release() noexcept {
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
    vertex_array_ = 0;
  }
}

core::Result<SnowSurfacePass> SnowSurfacePass::Create() {
  auto program = GlProgram::Link(std::string(kFullScreenVertexGlsl),
                                 std::string(kVersion) + std::string(kSkyCoverGlsl) +
                                     std::string(kSceneSurfaceGlsl) + std::string(kFragmentShader));
  if (!program) {
    return std::unexpected(program.error());
  }
  SnowSurfacePass pass;
  pass.program_ = std::move(*program);
  pass.scene_ = std::make_unique<WaterSceneCopy>();
  glGenVertexArrays(1, &pass.vertex_array_);
  return pass;
}

void SnowSurfacePass::Apply(const Camera& camera, float aspect_ratio, const SkyCoverMap& cover,
                            float cover_share, const glm::vec3& sky_light) {
  if (cover_share <= 0.0F || vertex_array_ == 0 || !scene_->Capture()) {
    return;
  }
  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);

  program_.Use();
  const auto bind = [this](int unit, unsigned int texture, std::string_view name) {
    glBindSampler(static_cast<GLuint>(unit), 0);
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    glBindTexture(GL_TEXTURE_2D, texture);
    program_.SetInt(name, unit);
  };
  bind(kDepthUnit, scene_->depth_texture(), "u_depth");
  bind(kColorUnit, scene_->color_texture(), "u_color");
  cover.SetUniforms(program_, kCoverUnit);
  program_.SetMatrix4("u_inverse_view_projection",
                      glm::inverse(camera.ProjectionMatrix(aspect_ratio) * camera.ViewMatrix()));
  program_.SetVector3("u_eye", camera.Position());
  program_.SetFloat("u_cover", cover_share);
  program_.SetVector3("u_sky_light", sky_light);
  glBindVertexArray(vertex_array_);
  glDrawArrays(GL_TRIANGLES, 0, kFullScreenVertexCount);

  glBindVertexArray(0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, 0);
  glDisable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
}

}  // namespace ro::render
