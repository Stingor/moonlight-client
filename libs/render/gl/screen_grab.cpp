#include "ro/render/screen_grab.h"

#include <cstring>
#include <utility>

#include <glad/glad.h>

namespace ro::render {
namespace {

using core::ErrorCode;
using core::Fail;

constexpr std::size_t kRgbaBytes = 4;

// Recopie `zone` de l'écran dans la cible, à la taille de celle-ci.
void BlitZone(const OffscreenTarget& target, const ScreenRegion& zone, int drawable_height) {
  // Le repère d'OpenGL a son origine EN BAS : la rangée du haut de la zone est
  // la plus éloignée du zéro.
  const int gl_bottom = drawable_height - (zone.top + zone.height);
  const int gl_top = drawable_height - zone.top;

  glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
  target.BindAsDrawTarget();
  // ⚠ NEAREST QUAND RIEN NE CHANGE DE TAILLE : à l'échelle un pour un, le filtre
  // linéaire échantillonne quand même entre deux pixels et adoucit une capture
  // qui devait être exacte.
  const bool same_size = zone.width == target.width() && zone.height == target.height();
  glBlitFramebuffer(zone.left, gl_bottom, zone.left + zone.width, gl_top, 0, 0, target.width(),
                    target.height(), GL_COLOR_BUFFER_BIT, same_size ? GL_NEAREST : GL_LINEAR);
}

}  // namespace

core::Result<ScreenGrab> ScreenGrab::Create(int width, int height) {
  auto target = OffscreenTarget::Create(width, height);
  if (!target) {
    return std::unexpected(target.error());
  }
  return ScreenGrab(std::move(*target));
}

core::Result<formats::Image> ScreenGrab::Take(const ScreenRegion& zone, int drawable_height) const {
  if (zone.empty()) {
    return Fail(ErrorCode::kInvalidArgument, "zone de capture vide");
  }

  BlitZone(target_, zone, drawable_height);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  return target_.ReadPixels();
}

core::Result<std::unique_ptr<ScreenStream>> ScreenStream::Create(int width, int height) {
  auto target = OffscreenTarget::Create(width, height);
  if (!target) {
    return std::unexpected(target.error());
  }
  std::unique_ptr<ScreenStream> stream(new ScreenStream(std::move(*target)));
  const auto bytes =
      static_cast<GLsizeiptr>(width) * static_cast<GLsizeiptr>(height) * GLsizeiptr{kRgbaBytes};
  for (Transfer& transfer : stream->transfers_) {
    glGenBuffers(1, &transfer.buffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, transfer.buffer);
    glBufferData(GL_PIXEL_PACK_BUFFER, bytes, nullptr, GL_STREAM_READ);
  }
  // 🔴 TOUJOURS DÉLIÉ DERRIÈRE SOI : un tampon resté lié détournerait toutes les
  // relectures d'écran du client, qui recevraient une image noire.
  glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  return stream;
}

ScreenStream::~ScreenStream() {
  for (const Transfer& transfer : transfers_) {
    if (transfer.finished != nullptr) {
      glDeleteSync(static_cast<GLsync>(transfer.finished));
    }
    if (transfer.buffer != 0) {
      glDeleteBuffers(1, &transfer.buffer);
    }
  }
}

void ScreenStream::Ask(const ScreenRegion& zone, int drawable_height, std::uint32_t at_ms) {
  Transfer& transfer = transfers_[next_ask_];
  if (zone.empty() || transfer.finished != nullptr) {
    return;
  }
  BlitZone(target_, zone, drawable_height);
  target_.Bind();
  glBindBuffer(GL_PIXEL_PACK_BUFFER, transfer.buffer);
  glPixelStorei(GL_PACK_ALIGNMENT, 4);
  glReadPixels(0, 0, target_.width(), target_.height(), GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  transfer.finished = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
  transfer.at_ms = at_ms;
  next_ask_ = (next_ask_ + 1) % kBuffers;
}

std::optional<TimedImage> ScreenStream::Collect() {
  Transfer& transfer = transfers_[next_collect_];
  if (transfer.finished == nullptr) {
    return std::nullopt;
  }
  const auto signal = static_cast<GLsync>(transfer.finished);
  const GLenum state = glClientWaitSync(signal, GL_SYNC_FLUSH_COMMANDS_BIT, 0);
  if (state == GL_TIMEOUT_EXPIRED) {
    return std::nullopt;
  }
  glDeleteSync(signal);
  transfer.finished = nullptr;
  next_collect_ = (next_collect_ + 1) % kBuffers;

  const std::size_t row = static_cast<std::size_t>(target_.width()) * kRgbaBytes;
  const auto rows = static_cast<std::size_t>(target_.height());
  TimedImage taken;
  taken.at_ms = transfer.at_ms;
  glBindBuffer(GL_PIXEL_PACK_BUFFER, transfer.buffer);
  const void* held = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, static_cast<GLsizeiptr>(row * rows),
                                      GL_MAP_READ_BIT);
  if (held != nullptr) {
    taken.image.width = target_.width();
    taken.image.height = target_.height();
    taken.image.pixels.resize(row * rows);
    // La première rangée d'OpenGL est celle du BAS : remise à l'endroit.
    const auto* from = static_cast<const std::uint8_t*>(held);
    for (std::size_t y = 0; y < rows; ++y) {
      std::memcpy(taken.image.pixels.data() + y * row, from + (rows - 1 - y) * row, row);
    }
    glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
  }
  glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  if (held == nullptr) {
    return std::nullopt;
  }
  return taken;
}

}  // namespace ro::render
