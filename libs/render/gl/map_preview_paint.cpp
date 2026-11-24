#include "ro/render/map_preview_paint.h"

#include <array>

#include <glad/glad.h>

#include "ro/render/offscreen_target.h"

namespace ro::render {
namespace {

// Le vide hors du sol reste transparent : la minimap y montre son fond.
constexpr std::array<float, 4> kPreviewClearColor = {0.0F, 0.0F, 0.0F, 0.0F};

// LA CIBLE ET LA FENÊTRE DE DESSIN DE L'APPELANT, relevées à la construction et
// rétablies à la destruction.
class HeldDrawState {
 public:
  HeldDrawState() {
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_framebuffer_);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_framebuffer_);
    glGetIntegerv(GL_VIEWPORT, viewport_.data());
  }
  HeldDrawState(const HeldDrawState&) = delete;
  HeldDrawState& operator=(const HeldDrawState&) = delete;
  HeldDrawState(HeldDrawState&&) = delete;
  HeldDrawState& operator=(HeldDrawState&&) = delete;
  ~HeldDrawState() {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw_framebuffer_));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read_framebuffer_));
    glViewport(viewport_[0], viewport_[1], viewport_[2], viewport_[3]);
  }

 private:
  GLint draw_framebuffer_ = 0;
  GLint read_framebuffer_ = 0;
  std::array<GLint, 4> viewport_{};
};

}  // namespace

core::Result<formats::Image> PaintMapPreview(const MapPreviewPainters& painters,
                                             const MapPreviewFrame& frame,
                                             const SceneLight& light) {
  const HeldDrawState held;
  auto target = OffscreenTarget::Create(frame.width_px, frame.height_px);
  if (!target) {
    return std::unexpected(target.error());
  }
  target->Bind();
  if (painters.terrain != nullptr) {
    painters.terrain->Draw(frame.camera, light, frame.aspect_ratio, kPreviewClearColor);
  } else {
    glClearColor(kPreviewClearColor[0], kPreviewClearColor[1], kPreviewClearColor[2],
                 kPreviewClearColor[3]);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  }
  if (painters.models != nullptr) {
    painters.models->Draw(frame.camera, light, frame.aspect_ratio);
  }
  if (painters.water != nullptr) {
    painters.water->Draw(frame.camera, frame.aspect_ratio, 0);
  }
  auto painted = target->ReadPixels();
  if (!painted) {
    return std::unexpected(painted.error());
  }
  return ReduceMapPreview(*painted, kMapPreviewSupersampling);
}

}  // namespace ro::render
