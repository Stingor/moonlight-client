#include "ro/render/tilt_shift_pass.h"

#include <string>
#include <string_view>
#include <utility>

#include <glad/glad.h>

namespace ro::render {
namespace {

// AUCUN SOMMET N'EST TÉLÉVERSÉ : le triangle plein écran se déduit du rang du
// sommet. Le rang 0 donne (-1, -1), le 1 (3, -1), le 2 (-1, 3), et le
// découpage rend exactement le rectangle.
constexpr std::string_view kVertexShader = R"GLSL(
#version 330 core
void main() {
    vec2 corner = vec2(float((gl_VertexID & 1) << 2), float((gl_VertexID & 2) << 1));
    gl_Position = vec4(corner - 1.0, 0.0, 1.0);
}
)GLSL";

constexpr int kFullScreenVertices = 3;

// L'alpha de la scène reste celui d'un pixel opaque : rien ne le relit.
constexpr std::string_view kBlurMain = R"GLSL(
uniform vec2 u_axis;
out vec4 frag_color;
void main() {
    frag_color = vec4(TiltShiftBlurredAt(gl_FragCoord.xy, u_axis), 1.0);
}
)GLSL";

}  // namespace

TiltShiftPass::TiltShiftPass(TiltShiftPass&& other) noexcept { *this = std::move(other); }

TiltShiftPass& TiltShiftPass::operator=(TiltShiftPass&& other) noexcept {
  if (this != &other) {
    Release();
    program_ = std::move(other.program_);
    vertex_array_ = std::exchange(other.vertex_array_, 0);
    sampler_ = std::exchange(other.sampler_, 0);
    across_texture_ = std::exchange(other.across_texture_, 0);
    across_framebuffer_ = std::exchange(other.across_framebuffer_, 0);
    width_ = std::exchange(other.width_, 0);
    height_ = std::exchange(other.height_, 0);
  }
  return *this;
}

TiltShiftPass::~TiltShiftPass() { Release(); }

void TiltShiftPass::ReleaseImage() noexcept {
  if (across_texture_ != 0) {
    glDeleteTextures(1, &across_texture_);
    across_texture_ = 0;
  }
  if (across_framebuffer_ != 0) {
    glDeleteFramebuffers(1, &across_framebuffer_);
    across_framebuffer_ = 0;
  }
  width_ = 0;
  height_ = 0;
}

void TiltShiftPass::Release() noexcept {
  ReleaseImage();
  if (sampler_ != 0) {
    glDeleteSamplers(1, &sampler_);
    sampler_ = 0;
  }
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
    vertex_array_ = 0;
  }
}

core::Result<TiltShiftPass> TiltShiftPass::Create() {
  auto program = GlProgram::Link(kVertexShader,
                                 "#version 330 core\n" + TiltShiftGlsl() + std::string(kBlurMain));
  if (!program) {
    return std::unexpected(program.error());
  }
  TiltShiftPass pass;
  pass.program_ = std::move(*program);
  // ⚠ UN TABLEAU DE SOMMETS VIDE, MAIS IL EN FAUT UN : le profil « core »
  // refuse de dessiner sans, même quand le nuanceur ne lit aucun attribut.
  glGenVertexArrays(1, &pass.vertex_array_);
  glGenSamplers(1, &pass.sampler_);
  glSamplerParameteri(pass.sampler_, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glSamplerParameteri(pass.sampler_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glSamplerParameteri(pass.sampler_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glSamplerParameteri(pass.sampler_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  return pass;
}

bool TiltShiftPass::EnsureImage(int width, int height) {
  if (width == width_ && height == height_ && across_framebuffer_ != 0) {
    return true;
  }
  ReleaseImage();
  glGenTextures(1, &across_texture_);
  glBindTexture(GL_TEXTURE_2D, across_texture_);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glBindTexture(GL_TEXTURE_2D, 0);
  glGenFramebuffers(1, &across_framebuffer_);
  glBindFramebuffer(GL_FRAMEBUFFER, across_framebuffer_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, across_texture_, 0);
  const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  if (!complete) {
    ReleaseImage();
    return false;
  }
  width_ = width;
  height_ = height;
  return true;
}

void TiltShiftPass::Apply(unsigned int scene_texture, unsigned int scene_framebuffer, int width,
                          int height, float strength) {
  if (strength <= 0.0F || vertex_array_ == 0 || !EnsureImage(width, height)) {
    return;
  }
  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_BLEND);
  glDisable(GL_STENCIL_TEST);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_CULL_FACE);
  glBindVertexArray(vertex_array_);
  glActiveTexture(GL_TEXTURE0);
  glBindSampler(0, sampler_);
  glViewport(0, 0, width, height);

  program_.Use();
  program_.SetInt("u_source", 0);
  program_.SetFloat("u_strength", strength);
  program_.SetVector2("u_size", glm::vec2(static_cast<float>(width), static_cast<float>(height)));
  const auto draw_into = [](unsigned int framebuffer, unsigned int source, glm::vec2 axis,
                            const GlProgram& program) {
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glBindTexture(GL_TEXTURE_2D, source);
    program.SetVector2("u_axis", axis);
    glDrawArrays(GL_TRIANGLES, 0, kFullScreenVertices);
  };
  draw_into(across_framebuffer_, scene_texture, glm::vec2(1.0F, 0.0F), program_);
  draw_into(scene_framebuffer, across_texture_, glm::vec2(0.0F, 1.0F), program_);

  glBindTexture(GL_TEXTURE_2D, 0);
  glBindSampler(0, 0);
  glBindVertexArray(0);
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
}

}  // namespace ro::render
