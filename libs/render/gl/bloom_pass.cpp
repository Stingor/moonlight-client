#include "ro/render/bloom_pass.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>

#include <glad/glad.h>

namespace ro::render {
namespace {

using namespace bloom;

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
// Une unité de texture par niveau, de zéro à deux.
constexpr auto kLevelUnits = static_cast<GLuint>(kLevelCount);

constexpr std::string_view kReduceMain = R"GLSL(
uniform sampler2D u_source;
out vec4 frag_color;
void main() {
    frag_color = vec4(BloomReducedAt(u_source, ivec2(gl_FragCoord.xy)), 1.0);
}
)GLSL";

constexpr std::string_view kBlurMain = R"GLSL(
uniform sampler2D u_source;
uniform vec2 u_step;
out vec4 frag_color;
void main() {
    frag_color = vec4(BloomBlurredAt(u_source, ivec2(gl_FragCoord.xy), ivec2(u_step)), 1.0);
}
)GLSL";

// LE HALO S'AJOUTE à la couleur de la scène, et laisse son alpha tel quel.
constexpr std::string_view kHaloMain = R"GLSL(
uniform vec2 u_size;
out vec4 frag_color;
void main() {
    frag_color = vec4(BloomHaloAt(gl_FragCoord.xy / u_size), 0.0);
}
)GLSL";

constexpr std::array<GLenum, 2> kSceneAndGlow = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
constexpr GLenum kSceneOnly = GL_COLOR_ATTACHMENT0;
constexpr std::array<float, 4> kBlack = {0.0F, 0.0F, 0.0F, 0.0F};
// La lueur n'a pas de plafond : vingt effets empilés ne la saturent pas.
constexpr GLint kGlowFormat = GL_RGBA16F;

void DeleteTexture(unsigned int& texture) {
  if (texture != 0) {
    glDeleteTextures(1, &texture);
    texture = 0;
  }
}

void DeleteFramebuffer(unsigned int& framebuffer) {
  if (framebuffer != 0) {
    glDeleteFramebuffers(1, &framebuffer);
    framebuffer = 0;
  }
}

unsigned int CreateGlowTexture(int width, int height) {
  unsigned int texture = 0;
  glGenTextures(1, &texture);
  glBindTexture(GL_TEXTURE_2D, texture);
  glTexImage2D(GL_TEXTURE_2D, 0, kGlowFormat, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
  // ⚠ LINÉAIRE : le halo agrandit les niveaux par ce filtrage.
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);
  return texture;
}

// Une image et le tampon qui la porte, ou rien quand la carte graphique refuse.
bool CreateTarget(unsigned int& texture, unsigned int& framebuffer, int width, int height) {
  texture = CreateGlowTexture(width, height);
  glGenFramebuffers(1, &framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
  return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

// La taille du niveau qui suit : la moitié, au moins un texel.
int Half(int side) { return std::max(1, side / 2); }

}  // namespace

BloomPass::BloomPass(BloomPass&& other) noexcept { *this = std::move(other); }

BloomPass& BloomPass::operator=(BloomPass&& other) noexcept {
  if (this != &other) {
    Release();
    reduce_program_ = std::move(other.reduce_program_);
    blur_program_ = std::move(other.blur_program_);
    halo_program_ = std::move(other.halo_program_);
    vertex_array_ = std::exchange(other.vertex_array_, 0);
    glow_texture_ = std::exchange(other.glow_texture_, 0);
    glow_buffer_ = std::exchange(other.glow_buffer_, 0);
    resolve_framebuffer_ = std::exchange(other.resolve_framebuffer_, 0);
    resolved_glow_ = std::exchange(other.resolved_glow_, 0);
    level_textures_ = std::exchange(other.level_textures_, {});
    level_framebuffers_ = std::exchange(other.level_framebuffers_, {});
    across_textures_ = std::exchange(other.across_textures_, {});
    across_framebuffers_ = std::exchange(other.across_framebuffers_, {});
    width_ = std::exchange(other.width_, 0);
    height_ = std::exchange(other.height_, 0);
    samples_ = std::exchange(other.samples_, 0);
    prepared_ = std::exchange(other.prepared_, false);
  }
  return *this;
}

BloomPass::~BloomPass() { Release(); }

void BloomPass::ReleaseImages() noexcept {
  DeleteTexture(glow_texture_);
  if (glow_buffer_ != 0) {
    glDeleteRenderbuffers(1, &glow_buffer_);
    glow_buffer_ = 0;
  }
  DeleteFramebuffer(resolve_framebuffer_);
  DeleteTexture(resolved_glow_);
  for (std::size_t rank = 0; rank < level_textures_.size(); ++rank) {
    DeleteTexture(level_textures_[rank]);
    DeleteFramebuffer(level_framebuffers_[rank]);
    DeleteTexture(across_textures_[rank]);
    DeleteFramebuffer(across_framebuffers_[rank]);
  }
  width_ = 0;
  height_ = 0;
  samples_ = 0;
  prepared_ = false;
}

void BloomPass::Release() noexcept {
  ReleaseImages();
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
    vertex_array_ = 0;
  }
}

core::Result<BloomPass> BloomPass::Create() {
  const std::string shared = "#version 330 core\n" + BloomGlsl();
  auto reduce = GlProgram::Link(kVertexShader, shared + std::string(kReduceMain));
  if (!reduce) {
    return std::unexpected(reduce.error());
  }
  auto blur = GlProgram::Link(kVertexShader, shared + std::string(kBlurMain));
  if (!blur) {
    return std::unexpected(blur.error());
  }
  auto halo = GlProgram::Link(kVertexShader, shared + std::string(kHaloMain));
  if (!halo) {
    return std::unexpected(halo.error());
  }
  BloomPass pass;
  pass.reduce_program_ = std::move(*reduce);
  pass.blur_program_ = std::move(*blur);
  pass.halo_program_ = std::move(*halo);
  // ⚠ UN TABLEAU DE SOMMETS VIDE, MAIS IL EN FAUT UN : le profil « core »
  // refuse de dessiner sans, même quand le nuanceur ne lit aucun attribut.
  glGenVertexArrays(1, &pass.vertex_array_);
  return pass;
}

bool BloomPass::EnsureImages(int width, int height, int samples) {
  if (width == width_ && height == height_ && samples == samples_ &&
      level_framebuffers_.front() != 0) {
    return true;
  }
  ReleaseImages();
  bool complete = true;
  if (samples > 1) {
    glGenRenderbuffers(1, &glow_buffer_);
    glBindRenderbuffer(GL_RENDERBUFFER, glow_buffer_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, kGlowFormat, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    complete = CreateTarget(resolved_glow_, resolve_framebuffer_, width, height);
  } else {
    glow_texture_ = CreateGlowTexture(width, height);
  }
  int level_width = width;
  int level_height = height;
  for (std::size_t rank = 0; complete && rank < level_textures_.size(); ++rank) {
    level_width = Half(level_width);
    level_height = Half(level_height);
    complete =
        CreateTarget(level_textures_[rank], level_framebuffers_[rank], level_width, level_height) &&
        CreateTarget(across_textures_[rank], across_framebuffers_[rank], level_width, level_height);
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  if (!complete) {
    ReleaseImages();
    return false;
  }
  width_ = width;
  height_ = height;
  samples_ = samples;
  return true;
}

void BloomPass::Prepare(unsigned int scene_framebuffer, int width, int height, int samples,
                        bool wanted) {
  prepared_ = false;
  // ⚠ LES IMAGES D'ABORD, LE TAMPON DE LA SCÈNE ENSUITE : les créer lie les
  // tampons des niveaux, et la lueur s'attacherait à l'un d'eux.
  const bool ready = wanted && vertex_array_ != 0 && EnsureImages(width, height, samples);
  glBindFramebuffer(GL_FRAMEBUFFER, scene_framebuffer);
  if (!ready) {
    // Retirée : un effet n'y écrit plus rien.
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_RENDERBUFFER, 0);
    glDrawBuffer(kSceneOnly);
    return;
  }
  if (glow_buffer_ != 0) {
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_RENDERBUFFER, glow_buffer_);
  } else {
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, glow_texture_, 0);
  }
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_RENDERBUFFER, 0);
    glDrawBuffer(kSceneOnly);
    return;
  }
  // ⚠ UNE COULEUR N'EST EFFACÉE QUE SI ELLE EST EN ÉCRITURE : la lueur l'est le
  // temps de son effacement, puis la scène redevient seule.
  glDrawBuffers(static_cast<GLsizei>(kSceneAndGlow.size()), kSceneAndGlow.data());
  glClearBufferfv(GL_COLOR, 1, kBlack.data());
  glDrawBuffer(kSceneOnly);
  prepared_ = true;
}

void BloomPass::Apply(unsigned int scene_framebuffer, unsigned int target_framebuffer,
                      float strength) {
  if (!prepared_ || strength <= 0.0F) {
    return;
  }
  unsigned int glow = glow_texture_;
  if (glow_buffer_ != 0) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, scene_framebuffer);
    glReadBuffer(GL_COLOR_ATTACHMENT1);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolve_framebuffer_);
    glBlitFramebuffer(0, 0, width_, height_, 0, 0, width_, height_, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, scene_framebuffer);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glow = resolved_glow_;
  }

  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_BLEND);
  glDisable(GL_STENCIL_TEST);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_CULL_FACE);
  for (GLuint unit = 0; unit < kLevelUnits; ++unit) {
    glBindSampler(unit, 0);
  }
  glBindVertexArray(vertex_array_);
  glActiveTexture(GL_TEXTURE0);

  const auto draw_into = [](unsigned int framebuffer, unsigned int source, int width, int height) {
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, width, height);
    glBindTexture(GL_TEXTURE_2D, source);
    glDrawArrays(GL_TRIANGLES, 0, kFullScreenVertices);
  };
  int level_width = width_;
  int level_height = height_;
  unsigned int source = glow;
  for (std::size_t rank = 0; rank < level_textures_.size(); ++rank) {
    level_width = Half(level_width);
    level_height = Half(level_height);
    reduce_program_.Use();
    reduce_program_.SetInt("u_source", 0);
    draw_into(level_framebuffers_[rank], source, level_width, level_height);
    blur_program_.Use();
    blur_program_.SetInt("u_source", 0);
    blur_program_.SetVector2("u_step", glm::vec2(1.0F, 0.0F));
    draw_into(across_framebuffers_[rank], level_textures_[rank], level_width, level_height);
    blur_program_.SetVector2("u_step", glm::vec2(0.0F, 1.0F));
    draw_into(level_framebuffers_[rank], across_textures_[rank], level_width, level_height);
    source = level_textures_[rank];
  }

  glBindFramebuffer(GL_FRAMEBUFFER, target_framebuffer);
  glViewport(0, 0, width_, height_);
  glEnable(GL_BLEND);
  glBlendEquation(GL_FUNC_ADD);
  glBlendFunc(GL_ONE, GL_ONE);
  halo_program_.Use();
  for (GLuint unit = 0; unit < kLevelUnits; ++unit) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, level_textures_[unit]);
  }
  halo_program_.SetInt("u_level0", 0);
  halo_program_.SetInt("u_level1", 1);
  halo_program_.SetInt("u_level2", 2);
  halo_program_.SetFloat("u_strength", strength);
  halo_program_.SetVector2("u_size",
                           glm::vec2(static_cast<float>(width_), static_cast<float>(height_)));
  glDrawArrays(GL_TRIANGLES, 0, kFullScreenVertices);

  for (GLuint unit = kLevelUnits; unit-- > 0;) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, 0);
  }
  glBindVertexArray(0);
  glDisable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
}

}  // namespace ro::render
