#include "ro/render/map_preview.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace ro::render {
namespace {

constexpr std::size_t kChannels = 4;
constexpr std::size_t kAlpha = 3;
constexpr std::uint8_t kOpaque = 255;

}  // namespace

std::optional<MapPreviewFrame> MapPreviewFrameOf(const formats::GndMap& gnd,
                                                 const TerrainMesh& terrain,
                                                 std::int32_t cells_width,
                                                 std::int32_t cells_height) {
  if (cells_width <= 0 || cells_height <= 0) {
    return std::nullopt;
  }
  const auto width_cells = static_cast<float>(cells_width);
  const auto height_cells = static_cast<float>(cells_height);
  const float longest_px =
      static_cast<float>(kMapPreviewLongestSidePx) * static_cast<float>(kMapPreviewSupersampling);
  const float pixels_per_cell = longest_px / std::max(width_cells, height_cells);

  MapPreviewFrame frame;
  frame.width_px =
      std::max(1, static_cast<std::int32_t>(std::lround(width_cells * pixels_per_cell)));
  frame.height_px =
      std::max(1, static_cast<std::int32_t>(std::lround(height_cells * pixels_per_cell)));
  frame.aspect_ratio = width_cells / height_cells;

  // Les bords de la grille dans le monde, par la règle de `CellPositionAt` :
  // l'axe des rangées y est retourné, et décalé d'un cube.
  const float world_width = width_cells * kWorldUnitsPerCell;
  const float world_depth = height_cells * kWorldUnitsPerCell;
  const float south_edge_z =
      static_cast<float>(gnd.height()) * kWorldUnitsPerCube + kWorldUnitsPerCube;
  const float lowest = terrain.empty() ? 0.0F : terrain.bounds_min[1];
  const float highest = terrain.empty() ? 0.0F : terrain.bounds_max[1];

  Camera& camera = frame.camera;
  camera.orthographic_half_height = world_depth * 0.5F;
  camera.pitch_degrees = 90.0F;
  camera.yaw_degrees = 0.0F;
  camera.look_at = {world_width * 0.5F, (lowest + highest) * 0.5F,
                    south_edge_z - world_depth * 0.5F};
  camera.distance = (highest - lowest) * 0.5F + kMapPreviewHeadroomUnits;
  camera.z_near = 1.0F;
  camera.z_far = camera.distance * 2.0F;
  return frame;
}

formats::Image ReduceMapPreview(const formats::Image& painted, std::int32_t factor) {
  formats::Image reduced;
  if (painted.empty() || factor <= 0) {
    return reduced;
  }
  reduced.width = std::max(1, painted.width / factor);
  reduced.height = std::max(1, painted.height / factor);
  reduced.pixels.assign(static_cast<std::size_t>(reduced.width) *
                            static_cast<std::size_t>(reduced.height) * kChannels,
                        0);
  const auto source_width = static_cast<std::size_t>(painted.width);
  for (std::int32_t row = 0; row < reduced.height; ++row) {
    for (std::int32_t column = 0; column < reduced.width; ++column) {
      std::array<std::uint32_t, kChannels> sum{};
      std::uint32_t taken = 0;
      for (std::int32_t dy = 0; dy < factor; ++dy) {
        const std::int32_t y = row * factor + dy;
        if (y >= painted.height) {
          break;
        }
        for (std::int32_t dx = 0; dx < factor; ++dx) {
          const std::int32_t x = column * factor + dx;
          if (x >= painted.width) {
            break;
          }
          const std::size_t at =
              (static_cast<std::size_t>(y) * source_width + static_cast<std::size_t>(x)) *
              kChannels;
          // CE QUI EST PEINT EST PLEIN : un décor qui écrit une couverture
          // partielle ne doit pas laisser voir le fond de la minimap au travers.
          const bool covered = painted.pixels[at + kAlpha] != 0;
          for (std::size_t channel = 0; channel < kAlpha; ++channel) {
            sum[channel] += painted.pixels[at + channel];
          }
          sum[kAlpha] += covered ? kOpaque : 0;
          ++taken;
        }
      }
      const std::size_t out =
          (static_cast<std::size_t>(row) * static_cast<std::size_t>(reduced.width) +
           static_cast<std::size_t>(column)) *
          kChannels;
      for (std::size_t channel = 0; channel < kChannels; ++channel) {
        reduced.pixels[out + channel] =
            static_cast<std::uint8_t>(sum[channel] / std::max(taken, 1U));
      }
    }
  }
  return reduced;
}

}  // namespace ro::render
