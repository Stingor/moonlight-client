#include "ro/render/sky_cover_map.h"

#include <array>
#include <utility>

#include <glad/glad.h>

namespace ro::render {
namespace {

// Ce que la vue garde au-dessus du point le plus haut du sol — les toits, les
// tours, les arbres — et au-dessous du plus bas.
constexpr float kRoomAbove = 600.0F;
constexpr float kRoomBelow = 50.0F;
// La part du demi-côté dont la caméra s'écarte avant que la carte ne se
// repeigne : la pluie tombe dans un carré plus étroit que ce qui reste.
constexpr float kDriftShare = 0.25F;

}  // namespace

SkyCoverMap::SkyCoverMap(SkyCoverMap&& other) noexcept { *this = std::move(other); }

SkyCoverMap& SkyCoverMap::operator=(SkyCoverMap&& other) noexcept {
  if (this != &other) {
    Release();
    framebuffer_ = std::exchange(other.framebuffer_, 0);
    depth_ = std::exchange(other.depth_, 0);
    frame_ = other.frame_;
    painted_ = std::exchange(other.painted_, Painted());
  }
  return *this;
}

SkyCoverMap::~SkyCoverMap() { Release(); }

void SkyCoverMap::Release() noexcept {
  if (framebuffer_ != 0) {
    glDeleteFramebuffers(1, &framebuffer_);
    framebuffer_ = 0;
  }
  if (depth_ != 0) {
    glDeleteTextures(1, &depth_);
    depth_ = 0;
  }
}

core::Result<SkyCoverMap> SkyCoverMap::Create() {
  GLint texture = 0;
  GLint framebuffer = 0;
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
  SkyCoverMap map;
  glGenTextures(1, &map.depth_);
  glBindTexture(GL_TEXTURE_2D, map.depth_);
  // EN FLOTTANTS : l'étendue des hauteurs se compte en centaines d'unités, et
  // l'abri se juge à deux près.
  glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, kSkyCoverTexels, kSkyCoverTexels, 0,
               GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
  glGenFramebuffers(1, &map.framebuffer_);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, map.framebuffer_);
  glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, map.depth_, 0);
  glDrawBuffer(GL_NONE);
  const bool complete = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(framebuffer));
  if (!complete) {
    return core::Fail(core::ErrorCode::kIoFailure, "carte du ciel : cible incomplète");
  }
  return map;
}

void SkyCoverMap::Refresh(const TerrainRenderer& terrain, const TerrainMesh& mesh,
                          const ModelRenderer* models, const ModelClock* clock,
                          const glm::vec3& look_at) {
  if (framebuffer_ == 0) {
    return;
  }
  const std::uint64_t model_uploads = models != nullptr ? models->uploads() : 0;
  const glm::vec2 drift = glm::abs(glm::vec2(look_at.x, look_at.z) - frame_.center);
  const bool near =
      drift.x < kSkyCoverHalfSide * kDriftShare && drift.y < kSkyCoverHalfSide * kDriftShare;
  if (painted_.valid && near && painted_.models == models &&
      painted_.terrain_uploads == terrain.uploads() && painted_.model_uploads == model_uploads) {
    return;
  }
  frame_.center = glm::vec2(look_at.x, look_at.z);
  frame_.lowest = mesh.bounds_min[1] - kRoomBelow;
  frame_.height_span = mesh.bounds_max[1] + kRoomAbove - frame_.lowest;

  GLint framebuffer = 0;
  std::array<GLint, 4> viewport{};
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
  glGetIntegerv(GL_VIEWPORT, viewport.data());
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_);
  glViewport(0, 0, kSkyCoverTexels, kSkyCoverTexels);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glClear(GL_DEPTH_BUFFER_BIT);
  const glm::mat4 from_above = SkyCoverProjection(frame_);
  terrain.DrawDepth(from_above);
  if (models != nullptr) {
    models->DrawDepth(from_above, clock);
  }
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(framebuffer));
  glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
  painted_ = Painted{.models = models,
                     .terrain_uploads = terrain.uploads(),
                     .model_uploads = model_uploads,
                     .valid = true};
}

void SkyCoverMap::SetUniforms(const GlProgram& program, int texture_unit) const {
  glBindSampler(static_cast<GLuint>(texture_unit), 0);
  glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(texture_unit));
  glBindTexture(GL_TEXTURE_2D, depth_);
  glActiveTexture(GL_TEXTURE0);
  program.SetInt("u_sky_cover", texture_unit);
  program.SetVector3("u_sky_cover_square",
                     glm::vec3(frame_.center.x, frame_.center.y, kSkyCoverHalfSide));
  program.SetVector2("u_sky_cover_heights", glm::vec2(frame_.lowest, frame_.height_span));
}

}  // namespace ro::render
