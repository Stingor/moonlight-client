#include "ro/render/water_depth_map.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include "ro/render/terrain_relief.h"

namespace ro::render {
namespace {

using formats::GndMap;

// Les coins d'un cube dans l'ordre du GND : proche-gauche, proche-droit,
// fond-gauche, fond-droit.
constexpr std::size_t kNearLeft = 0;
constexpr std::size_t kNearRight = 1;
constexpr std::size_t kBackLeft = 2;
constexpr std::size_t kBackRight = 3;

constexpr std::size_t kBytesPerPixel = 4;
constexpr float kFullChannel = 255.0F;

// Vrai si le cube a un dessus que le terrain dessine : ni sans carreau, ni
// troué par une texture toute transparente.
bool CubeHasTop(const GndMap& gnd, std::span<const std::uint8_t> invisible_tiles,
                std::int32_t cube_x, std::int32_t cube_y) {
  const std::int32_t tile = gnd.at(cube_x, cube_y).tile_up;
  const auto rank = static_cast<std::size_t>(tile);
  return tile >= 0 && !(rank < invisible_tiles.size() && invisible_tiles[rank] != 0);
}

}  // namespace

float FlatGroundHeightIn(const std::array<float, 4>& h, float across, float along) {
  if (across + along >= 1.0F) {
    // Le triangle du fond : fond-gauche, fond-droit, proche-droit.
    return h[kBackRight] + (across - 1.0F) * (h[kBackRight] - h[kBackLeft]) +
           (along - 1.0F) * (h[kBackRight] - h[kNearRight]);
  }
  // Le triangle proche : fond-gauche, proche-droit, proche-gauche.
  return h[kNearLeft] + across * (h[kNearRight] - h[kNearLeft]) +
         along * (h[kBackLeft] - h[kNearLeft]);
}

WaterDepthMap BuildWaterDepthMap(const GndMap& gnd, const WaterCover& cover,
                                 std::span<const std::uint8_t> invisible_tiles,
                                 std::int32_t ground_subdivisions, std::int32_t margin_cubes) {
  WaterDepthMap map;
  if (cover.cubes.empty()) {
    return map;
  }
  std::int32_t low_x = gnd.width();
  std::int32_t low_y = gnd.height();
  std::int32_t high_x = -1;
  std::int32_t high_y = -1;
  for (const WaterCube& cube : cover.cubes) {
    low_x = std::min(low_x, cube.cube_x);
    low_y = std::min(low_y, cube.cube_y);
    high_x = std::max(high_x, cube.cube_x);
    high_y = std::max(high_y, cube.cube_y);
  }
  low_x = std::max(0, low_x - margin_cubes);
  low_y = std::max(0, low_y - margin_cubes);
  high_x = std::min(gnd.width() - 1, high_x + margin_cubes);
  high_y = std::min(gnd.height() - 1, high_y + margin_cubes);

  constexpr std::int32_t kN = kWaterDepthSubdivisions;
  map.first_column = low_x * kN;
  map.first_row = low_y * kN;
  map.columns = (high_x - low_x + 1) * kN + 1;
  map.rows = (high_y - low_y + 1) * kN + 1;
  // Le bord PROCHE de la rangée de cubes 0 — sa rangée de points 0 — est à
  // un cube au-delà de toute la profondeur de la carte : voir `TerrainFaces`.
  map.row_zero_z = static_cast<float>(gnd.height() + 1) * kWorldUnitsPerCube;
  map.depth.assign(static_cast<std::size_t>(map.columns) * static_cast<std::size_t>(map.rows),
                   std::numeric_limits<float>::quiet_NaN());

  const bool rounded = ground_subdivisions > kFlatGroundSubdivisions;
  constexpr float kStep = 1.0F / static_cast<float>(kN);
  // Rangée par rangée puis colonne par colonne : le cube suivant récrit l'arête
  // qu'il partage avec le précédent, et le point d'arête appartient ainsi au
  // cube où il tombe par division. Un trou n'écrit rien, et laisse l'arête à
  // son voisin.
  for (std::int32_t y = low_y; y <= high_y; ++y) {
    for (std::int32_t x = low_x; x <= high_x; ++x) {
      if (!CubeHasTop(gnd, invisible_tiles, x, y)) {
        continue;
      }
      const std::size_t cube_rank =
          static_cast<std::size_t>(y) * static_cast<std::size_t>(gnd.width()) +
          static_cast<std::size_t>(x);
      const float level = cover.zones[cover.zone_by_cube[cube_rank]].level;
      const std::array<float, 4>& corners = gnd.at(x, y).corner_height;
      const std::optional<CubeRelief> relief =
          rounded ? std::optional<CubeRelief>(CubeReliefOf(gnd, x, y, invisible_tiles))
                  : std::nullopt;
      for (std::int32_t row = 0; row <= kN; ++row) {
        for (std::int32_t column = 0; column <= kN; ++column) {
          const float across = static_cast<float>(column) * kStep;
          const float along = static_cast<float>(row) * kStep;
          const float height = relief.has_value() ? ReliefHeightIn(*relief, across, along)
                                                  : FlatGroundHeightIn(corners, across, along);
          map.depth[map.IndexOf(x * kN + column, y * kN + row)] = height - level;
        }
      }
    }
  }
  return map;
}

std::optional<float> WaterHeightAbove(const WaterDepthMap& map,
                                      std::span<const WaterZoneMesh> zones, float ground_height,
                                      float world_x, float world_z) {
  if (map.empty() || zones.empty()) {
    return std::nullopt;
  }
  const float depth = map.At(
      static_cast<std::int32_t>(std::lround(world_x / kWaterDepthSpacing)),
      static_cast<std::int32_t>(std::lround((map.row_zero_z - world_z) / kWaterDepthSpacing)));
  // Écrit ainsi, un trou de la carte — NaN — est au sec.
  if (!(depth > 0.0F)) {
    return std::nullopt;
  }
  const float measured = ground_height + depth;
  // L'axe vertical du fichier descend, celui du monde monte.
  const auto gap = [measured](const WaterZoneMesh& zone) {
    return std::abs(-zone.settings.level - measured);
  };
  return -std::ranges::min_element(zones, {}, gap)->settings.level;
}

formats::Image WaterDepthImage(const WaterDepthMap& map) {
  formats::Image image;
  image.width = map.columns;
  image.height = map.rows;
  image.pixels.assign(map.depth.size() * kBytesPerPixel, 0);
  for (std::size_t index = 0; index < map.depth.size(); ++index) {
    const float depth = map.depth[index];
    if (std::isnan(depth)) {
      continue;
    }
    const float share = std::clamp(depth / kWaterDepthRange, 0.0F, 1.0F);
    std::uint8_t* pixel = &image.pixels[index * kBytesPerPixel];
    pixel[0] = static_cast<std::uint8_t>(std::lround(share * kFullChannel));
    pixel[1] = static_cast<std::uint8_t>(kFullChannel);
    pixel[3] = static_cast<std::uint8_t>(kFullChannel);
  }
  return image;
}

}  // namespace ro::render
