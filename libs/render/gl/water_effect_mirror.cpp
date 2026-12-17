#include "water_effect_mirror.h"

#include <algorithm>
#include <array>
#include <utility>

#include <glad/glad.h>

namespace ro::render {
WaterEffectMirror::WaterEffectMirror(WaterEffectMirror&& other) noexcept {
  *this = std::move(other);
}

WaterEffectMirror& WaterEffectMirror::operator=(WaterEffectMirror&& other) noexcept {
  if (this != &other) {
    Release();
    reduction_ = other.reduction_;
    deep_ = other.deep_;
    depth_buffer_ = std::exchange(other.depth_buffer_, 0);
    texture_ = std::exchange(other.texture_, 0);
    framebuffer_ = std::exchange(other.framebuffer_, 0);
    width_ = std::exchange(other.width_, 0);
    height_ = std::exchange(other.height_, 0);
  }
  return *this;
}

WaterEffectMirror::~WaterEffectMirror() { Release(); }

void WaterEffectMirror::Release() noexcept {
  if (texture_ != 0) {
    glDeleteTextures(1, &texture_);
    texture_ = 0;
  }
  if (framebuffer_ != 0) {
    glDeleteFramebuffers(1, &framebuffer_);
    framebuffer_ = 0;
  }
  if (depth_buffer_ != 0) {
    glDeleteRenderbuffers(1, &depth_buffer_);
    depth_buffer_ = 0;
  }
  width_ = 0;
  height_ = 0;
}

bool WaterEffectMirror::EnsureTarget(int width, int height) {
  if (width == width_ && height == height_ && framebuffer_ != 0) {
    return true;
  }
  Release();
  GLint bound = 0;
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
  glGenTextures(1, &texture_);
  glBindTexture(GL_TEXTURE_2D, texture_);
  // EN FLOTTANTS : des lueurs qui s'ajoutent passent un avant que la nappe ne
  // les pèse.
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(bound));
  glGenFramebuffers(1, &framebuffer_);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_);
  glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture_, 0);
  if (deep_) {
    glGenRenderbuffers(1, &depth_buffer_);
    glBindRenderbuffer(GL_RENDERBUFFER, depth_buffer_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
                              depth_buffer_);
  }
  if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    Release();
    return false;
  }
  width_ = width;
  height_ = height;
  return true;
}

bool WaterEffectMirror::Paint(float water_level, const MirroredEffectsPaint& paint,
                              const WaterEffectMirror* behind) {
  GLint scene = 0;
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &scene);
  std::array<GLint, 4> viewport{};
  glGetIntegerv(GL_VIEWPORT, viewport.data());
  const int width = std::max(viewport[2] / reduction_, 1);
  const int height = std::max(viewport[3] / reduction_, 1);
  bool painted = false;
  if (EnsureTarget(width, height)) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_);
    glViewport(0, 0, width, height);
    constexpr std::array<GLfloat, 4> kNothing = {0.0F, 0.0F, 0.0F, 0.0F};
    glClearBufferfv(GL_COLOR, 0, kNothing.data());
    if (deep_) {
      glDepthMask(GL_TRUE);
      glClearBufferfi(GL_DEPTH_STENCIL, 0, 1.0F, 0);
      if (behind != nullptr && behind->deep_ && behind->width_ == width &&
          behind->height_ == height) {
        GLint read = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, behind->framebuffer_);
        glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_DEPTH_BUFFER_BIT,
                          GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read));
      }
    }
    painted = paint(water_level);
  }
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(scene));
  glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
  return painted;
}

}  // namespace ro::render
