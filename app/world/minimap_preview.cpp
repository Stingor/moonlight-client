#include "world/minimap_preview.h"

#include <imgui.h>

#include "ro/core/log.h"
#include "ro/render/map_preview.h"

namespace moonclient {

void MinimapPreview::Refresh(std::string_view map_name, const Painted& painted,
                             const ro::render::MapScene& scene,
                             const ro::render::MapPreviewPainters& painters) {
  if (painted_ == painted && map_name_ == map_name) {
    return;
  }
  map_name_ = map_name;
  painted_ = painted;
  texture_ = ro::render::GlTexture();
  width_px_ = 0;
  height_px_ = 0;
  const std::optional<ro::render::MapPreviewFrame> frame = ro::render::MapPreviewFrameOf(
      scene.gnd, scene.terrain, painted.cells_width, painted.cells_height);
  if (!frame.has_value()) {
    return;
  }
  auto image = ro::render::PaintMapPreview(painters, *frame, scene.light);
  if (!image) {
    ro::core::LogWarning("aperçu de la carte {} : {}", map_name_,
                         ro::core::Describe(image.error()));
    return;
  }
  auto uploaded = ro::render::GlTexture::Upload(*image, ro::render::GlTexture::Filtering::kAtlas);
  if (!uploaded) {
    ro::core::LogWarning("aperçu de la carte {} : {}", map_name_,
                         ro::core::Describe(uploaded.error()));
    return;
  }
  texture_ = std::move(*uploaded);
  width_px_ = image->width;
  height_px_ = image->height;
}

ro::ui::SkinImage MinimapPreview::image() const {
  if (!texture_.valid()) {
    return {};
  }
  return ro::ui::SkinImage{.id = static_cast<ImTextureID>(texture_.name()),
                           .width = static_cast<float>(width_px_),
                           .height = static_cast<float>(height_px_)};
}

}  // namespace moonclient
