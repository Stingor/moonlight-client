#include "world/minimap_preview.h"

#include <utility>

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

void GreyWorldMinimap::Refresh(std::string_view map_name, const ro::formats::GndMap& gnd,
                               const ro::formats::GatMap& gat,
                               std::span<const ro::mapedit::BlockedCell> blocked_cells,
                               const ro::render::GreyWorldLook& look) {
  Painted wanted{.map_name = std::string(map_name),
                 .cells_width = gat.width(),
                 .cells_height = gat.height(),
                 .blocked_cells = {blocked_cells.begin(), blocked_cells.end()},
                 .ground_color = look.ground_color,
                 .walk_color = look.walk_color,
                 .wall_color = look.wall_color,
                 .snipe_color = look.snipe_color};
  if (painted_ == wanted) {
    return;
  }
  painted_ = std::move(wanted);
  texture_ = ro::render::GlTexture();
  width_px_ = 0;
  height_px_ = 0;
  const ro::formats::Image image =
      ro::render::ComposeGreyWorldMinimap(gnd, gat, blocked_cells, look);
  if (image.empty()) {
    return;
  }
  auto uploaded = ro::render::GlTexture::Upload(image, ro::render::GlTexture::Filtering::kAtlas);
  if (!uploaded) {
    ro::core::LogWarning("minimap en cases de {} : {}", painted_->map_name,
                         ro::core::Describe(uploaded.error()));
    return;
  }
  texture_ = std::move(*uploaded);
  width_px_ = image.width;
  height_px_ = image.height;
}

ro::ui::SkinImage GreyWorldMinimap::image() const {
  if (!texture_.valid()) {
    return {};
  }
  return ro::ui::SkinImage{.id = static_cast<ImTextureID>(texture_.name()),
                           .width = static_cast<float>(width_px_),
                           .height = static_cast<float>(height_px_)};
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
