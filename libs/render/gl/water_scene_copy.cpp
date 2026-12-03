#include "water_scene_copy.h"

#include <array>
#include <utility>

#include <glad/glad.h>

namespace ro::render {
namespace {

// 🔴 LA LIAISON DE L'UNITÉ ACTIVE SE REND : l'eau a déjà lié sa grille des
// profondeurs quand la copie se crée, et la perdre lui ôterait sa teinte.
unsigned int CreateTexture(GLint format, int width, int height, GLenum layout, GLenum type) {
  GLint bound = 0;
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
  unsigned int texture = 0;
  glGenTextures(1, &texture);
  glBindTexture(GL_TEXTURE_2D, texture);
  glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, layout, type, nullptr);
  // ⚠ AU PLUS PROCHE : le nuanceur lit des texels entiers, et une profondeur
  // ne se mélange pas.
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(bound));
  return texture;
}

}  // namespace

WaterSceneCopy::WaterSceneCopy(WaterSceneCopy&& other) noexcept { *this = std::move(other); }

WaterSceneCopy& WaterSceneCopy::operator=(WaterSceneCopy&& other) noexcept {
  if (this != &other) {
    Release();
    color_texture_ = std::exchange(other.color_texture_, 0);
    depth_texture_ = std::exchange(other.depth_texture_, 0);
    framebuffer_ = std::exchange(other.framebuffer_, 0);
    width_ = std::exchange(other.width_, 0);
    height_ = std::exchange(other.height_, 0);
  }
  return *this;
}

WaterSceneCopy::~WaterSceneCopy() { Release(); }

void WaterSceneCopy::Release() noexcept {
  for (unsigned int* texture : {&color_texture_, &depth_texture_}) {
    if (*texture != 0) {
      glDeleteTextures(1, texture);
      *texture = 0;
    }
  }
  if (framebuffer_ != 0) {
    glDeleteFramebuffers(1, &framebuffer_);
    framebuffer_ = 0;
  }
  width_ = 0;
  height_ = 0;
}

bool WaterSceneCopy::EnsureTargets(int width, int height) {
  if (width == width_ && height == height_ && framebuffer_ != 0) {
    return true;
  }
  Release();
  color_texture_ = CreateTexture(GL_RGBA8, width, height, GL_RGBA, GL_UNSIGNED_BYTE);
  // LE FORMAT DE LA CIBLE DE LA SCÈNE : une copie de profondeur l'exige égal.
  depth_texture_ =
      CreateTexture(GL_DEPTH24_STENCIL8, width, height, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8);
  glGenFramebuffers(1, &framebuffer_);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_);
  glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_texture_,
                         0);
  glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D,
                         depth_texture_, 0);
  if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    Release();
    return false;
  }
  width_ = width;
  height_ = height;
  return true;
}

bool WaterSceneCopy::Capture() {
  GLint scene = 0;
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &scene);
  GLint read = 0;
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
  std::array<GLint, 4> viewport{};
  glGetIntegerv(GL_VIEWPORT, viewport.data());
  const int width = viewport[2];
  const int height = viewport[3];
  // ⚠ UNE ZONE D'AFFICHAGE À L'ORIGINE : la cible de la scène peut être
  // multiéchantillonnée, et une copie qui la résout exige des rectangles
  // identiques de part et d'autre.
  const bool at_origin = viewport[0] == 0 && viewport[1] == 0;
  if (scene == 0 || !at_origin || width <= 0 || height <= 0 || !EnsureTargets(width, height)) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(scene));
    return false;
  }
  glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(scene));
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_);
  glBlitFramebuffer(0, 0, width, height, 0, 0, width, height,
                    GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(scene));
  glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read));
  return true;
}

}  // namespace ro::render
