#include "ro/render/lava_glow.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <numbers>
#include <string_view>

#include "ro/render/water_depth_map.h"

namespace ro::render {
namespace {

using namespace lava_glow;

constexpr std::size_t kBytesPerPixel = 4;
constexpr float kFullChannel = 255.0F;

// LE CALCUL, tel que le nuanceur l'écrit. `LavaHeatOf` en est la copie : une
// retouche de l'un se reporte dans l'autre.
constexpr std::string_view kHeatBody = R"GLSL(
float LavaHeat(vec3 color) {
    return smoothstep(kHotRedFloor, kHotRedFull, color.r) *
           smoothstep(kHotSpreadFloor, kHotSpreadFull, color.r - color.b);
}
)GLSL";

std::string Glsl(float value) { return std::format("{:#.9g}", value); }

// Le `smoothstep` du GLSL.
float SmoothStep(float low, float high, float value) {
  const float share = std::clamp((value - low) / (high - low), 0.0F, 1.0F);
  return share * share * (3.0F - 2.0F * share);
}

// Le rayon de la cloche, en points de grille : la portée, au point le plus
// proche.
constexpr float kRoundingHalf = 0.5F;
constexpr std::int32_t kBellRadius =
    static_cast<std::int32_t>(kReachWorld / kSpacingWorld + kRoundingHalf);

// LA CLOCHE, coupée à la portée, de somme un : le poids de chaque point à
// `rang − kBellRadius` pas du centre.
std::vector<float> BellWeights() {
  const float deviation = kReachWorld * kSpreadShare / kSpacingWorld;
  std::vector<float> weights(static_cast<std::size_t>(2 * kBellRadius + 1));
  float sum = 0.0F;
  for (std::int32_t step = -kBellRadius; step <= kBellRadius; ++step) {
    const float away = static_cast<float>(step) / deviation;
    const float weight = std::exp(-0.5F * away * away);
    weights[static_cast<std::size_t>(step + kBellRadius)] = weight;
    sum += weight;
  }
  for (float& weight : weights) {
    weight /= sum;
  }
  return weights;
}

// `field` étalé par la cloche, le long des colonnes puis des rangées. Hors de
// la grille, rien : elle déborde déjà de tout ce qui s'y sème.
std::vector<float> Spread(const std::vector<float>& field, std::int32_t columns, std::int32_t rows,
                          const std::vector<float>& weights) {
  const auto at = [columns](std::int32_t column, std::int32_t row) {
    return static_cast<std::size_t>(row) * static_cast<std::size_t>(columns) +
           static_cast<std::size_t>(column);
  };
  std::vector<float> across(field.size(), 0.0F);
  for (std::int32_t row = 0; row < rows; ++row) {
    for (std::int32_t column = 0; column < columns; ++column) {
      const float seeded = field[at(column, row)];
      if (seeded == 0.0F) {
        continue;
      }
      const std::int32_t first = std::max(column - kBellRadius, 0);
      const std::int32_t last = std::min(column + kBellRadius, columns - 1);
      for (std::int32_t target = first; target <= last; ++target) {
        across[at(target, row)] +=
            seeded * weights[static_cast<std::size_t>(target - column + kBellRadius)];
      }
    }
  }
  std::vector<float> spread(field.size(), 0.0F);
  for (std::int32_t row = 0; row < rows; ++row) {
    for (std::int32_t column = 0; column < columns; ++column) {
      const float carried = across[at(column, row)];
      if (carried == 0.0F) {
        continue;
      }
      const std::int32_t first = std::max(row - kBellRadius, 0);
      const std::int32_t last = std::min(row + kBellRadius, rows - 1);
      for (std::int32_t target = first; target <= last; ++target) {
        spread[at(column, target)] +=
            carried * weights[static_cast<std::size_t>(target - row + kBellRadius)];
      }
    }
  }
  return spread;
}

// La lueur de l'animation du type `type`, ou aucune s'il n'a pas d'image.
LavaGlow GlowOfType(std::span<const WaterAnimation> animations, std::int32_t type) {
  const auto found = std::ranges::find(animations, type, &WaterAnimation::type);
  return found != animations.end() ? LavaGlowOf(*found) : LavaGlow();
}

}  // namespace

float LavaHeatOf(const glm::vec3& color) {
  return SmoothStep(kHotRedFloor, kHotRedFull, color.r) *
         SmoothStep(kHotSpreadFloor, kHotSpreadFull, color.r - color.b);
}

std::string LavaGlowGlsl() {
  std::string text;
  text += std::format("const float kHotRedFloor = {};\n", Glsl(kHotRedFloor));
  text += std::format("const float kHotRedFull = {};\n", Glsl(kHotRedFull));
  text += std::format("const float kHotSpreadFloor = {};\n", Glsl(kHotSpreadFloor));
  text += std::format("const float kHotSpreadFull = {};\n", Glsl(kHotSpreadFull));
  text += std::format("const float kLavaEmission = {};\n", Glsl(kEmission));
  text += std::format("const float kLavaHaloShare = {};\n", Glsl(kHaloShare));
  text += kHeatBody;
  return text;
}

LavaGlow LavaGlowOfImage(const formats::Image& image) {
  const std::size_t texels = image.pixels.size() / kBytesPerPixel;
  if (texels == 0) {
    return LavaGlow();
  }
  glm::dvec3 color_sum(0.0);
  double heat_sum = 0.0;
  for (std::size_t texel = 0; texel < texels; ++texel) {
    const std::uint8_t* pixel = &image.pixels[texel * kBytesPerPixel];
    const glm::vec3 color = glm::vec3(pixel[0], pixel[1], pixel[2]) / kFullChannel;
    const double heat = LavaHeatOf(color);
    color_sum += glm::dvec3(color) * heat;
    heat_sum += heat;
  }
  const auto heat = static_cast<float>(heat_sum / static_cast<double>(texels));
  if (heat < kLavaMinHeat) {
    return LavaGlow();
  }
  return LavaGlow{.color = glm::vec3(color_sum / heat_sum), .heat = heat};
}

LavaGlow LavaGlowOf(const WaterAnimation& animation) {
  return animation.frames.empty() ? LavaGlow() : LavaGlowOfImage(animation.frames.front());
}

LavaGlowMap BuildLavaGlowMap(const formats::GndMap& gnd, const WaterCover& cover,
                             std::span<const WaterAnimation> animations) {
  std::vector<LavaGlow> zone_glows;
  zone_glows.reserve(cover.zones.size());
  for (const formats::GndWaterZone& zone : cover.zones) {
    zone_glows.push_back(GlowOfType(animations, zone.type));
  }
  std::int32_t low_x = gnd.width();
  std::int32_t low_y = gnd.height();
  std::int32_t high_x = -1;
  std::int32_t high_y = -1;
  for (const WaterCube& cube : cover.cubes) {
    if (!zone_glows[cube.zone].lava()) {
      continue;
    }
    low_x = std::min(low_x, cube.cube_x);
    low_y = std::min(low_y, cube.cube_y);
    high_x = std::max(high_x, cube.cube_x);
    high_y = std::max(high_y, cube.cube_y);
  }
  if (high_x < low_x) {
    return LavaGlowMap();
  }

  LavaGlowMap map;
  // Un point de plus que la portée : le dernier que la cloche atteint n'est pas
  // encore le bord.
  constexpr std::int32_t kN = kSubdivisions;
  const std::int32_t margin = kBellRadius + 1;
  map.first_column = low_x * kN - margin;
  map.first_row = low_y * kN - margin;
  map.columns = (high_x - low_x + 1) * kN + 1 + 2 * margin;
  map.rows = (high_y - low_y + 1) * kN + 1 + 2 * margin;
  map.row_zero_z = static_cast<float>(gnd.height() + 1) * kWorldUnitsPerCube;
  const std::size_t points =
      static_cast<std::size_t>(map.columns) * static_cast<std::size_t>(map.rows);

  // LE SEMIS : sur chaque point que la lave recouvre, sa chaleur, et cette
  // chaleur fois son altitude. Une arête que deux nappes se partagent prend la
  // plus chaude.
  std::vector<float> heat(points, 0.0F);
  std::vector<float> heat_level(points, 0.0F);
  map.covered.assign(points, 0.0F);
  glm::dvec3 color_sum(0.0);
  double heat_sum = 0.0;
  double level_sum = 0.0;
  float level_low = std::numeric_limits<float>::max();
  float level_high = std::numeric_limits<float>::lowest();
  constexpr float kStep = 1.0F / static_cast<float>(kN);
  for (const WaterCube& cube : cover.cubes) {
    const LavaGlow& glow = zone_glows[cube.zone];
    if (!glow.lava()) {
      continue;
    }
    // Les hauteurs du fichier descendent, l'axe vertical de la scène monte.
    const float file_level = cover.zones[cube.zone].level;
    const float level_world = -file_level;
    const std::array<float, 4>& corners = gnd.at(cube.cube_x, cube.cube_y).corner_height;
    for (std::int32_t row = 0; row <= kN; ++row) {
      for (std::int32_t column = 0; column <= kN; ++column) {
        const float ground = FlatGroundHeightIn(corners, static_cast<float>(column) * kStep,
                                                static_cast<float>(row) * kStep);
        // Un sol plus bas que la nappe a un nombre plus GRAND que son niveau.
        if (ground <= file_level) {
          continue;
        }
        level_low = std::min(level_low, level_world);
        level_high = std::max(level_high, level_world);
        color_sum += glm::dvec3(glow.color) * static_cast<double>(glow.heat);
        heat_sum += static_cast<double>(glow.heat);
        level_sum += static_cast<double>(glow.heat) * static_cast<double>(level_world);
        const std::size_t rank = map.IndexOf(cube.cube_x * kN + column, cube.cube_y * kN + row);
        map.covered[rank] = 1.0F;
        if (glow.heat > heat[rank]) {
          heat[rank] = glow.heat;
          heat_level[rank] = glow.heat * level_world;
        }
      }
    }
  }
  // Une lave que seule sa houle fait déborder ne recouvre aucun point au repos.
  if (heat_sum == 0.0) {
    return LavaGlowMap();
  }

  const std::vector<float> weights = BellWeights();
  map.share = Spread(heat, map.columns, map.rows, weights);
  const std::vector<float> spread_level = Spread(heat_level, map.columns, map.rows, weights);
  map.level_low_world = level_low;
  map.level_span_world = level_high - level_low;
  map.color = glm::vec3(color_sum / heat_sum);
  // Là où aucune lave n'arrive, l'altitude moyenne : un texel voisin d'un texel
  // éclairé ne tire pas son altitude ailleurs.
  const auto mean_level = static_cast<float>(level_sum / heat_sum);
  map.level.resize(points);
  for (std::size_t rank = 0; rank < points; ++rank) {
    const float level_world =
        map.share[rank] > 0.0F ? spread_level[rank] / map.share[rank] : mean_level;
    map.level[rank] = map.level_span_world > 0.0F
                          ? std::clamp((level_world - level_low) / map.level_span_world, 0.0F, 1.0F)
                          : 0.0F;
  }
  return map;
}

formats::Image LavaGlowImage(const LavaGlowMap& map) {
  formats::Image image;
  image.width = map.columns;
  image.height = map.rows;
  image.pixels.assign(map.share.size() * kBytesPerPixel, 0);
  for (std::size_t rank = 0; rank < map.share.size(); ++rank) {
    std::uint8_t* pixel = &image.pixels[rank * kBytesPerPixel];
    pixel[0] = static_cast<std::uint8_t>(
        std::lround(std::clamp(map.share[rank], 0.0F, 1.0F) * kFullChannel));
    pixel[1] = static_cast<std::uint8_t>(
        std::lround(std::clamp(map.level[rank], 0.0F, 1.0F) * kFullChannel));
    pixel[2] = static_cast<std::uint8_t>(
        std::lround(std::clamp(map.covered[rank], 0.0F, 1.0F) * kFullChannel));
    pixel[3] = static_cast<std::uint8_t>(kFullChannel);
  }
  return image;
}

glm::vec4 LavaGlowBoxOf(const LavaGlowMap& map) {
  if (map.empty()) {
    return glm::vec4(0.0F);
  }
  // Le centre du premier texel tombe sur le premier point : le coin de l'image
  // est un demi-pas avant lui. Les rangées descendent en Z.
  constexpr float kHalfTexel = 0.5F;
  const float origin_x = (static_cast<float>(map.first_column) - kHalfTexel) * kSpacingWorld;
  const float origin_z =
      map.row_zero_z - (static_cast<float>(map.first_row) - kHalfTexel) * kSpacingWorld;
  return {origin_x, origin_z, 1.0F / (static_cast<float>(map.columns) * kSpacingWorld),
          -1.0F / (static_cast<float>(map.rows) * kSpacingWorld)};
}

float LavaPulseAt(std::uint32_t elapsed_ms) {
  const float phase =
      static_cast<float>(elapsed_ms % kPulsePeriodMs) / static_cast<float>(kPulsePeriodMs);
  constexpr float kTurn = 2.0F * std::numbers::pi_v<float>;
  return 1.0F - kPulseDepth * (0.5F - 0.5F * std::cos(kTurn * phase));
}

glm::vec3 LavaLightColorAt(const glm::vec3& color, std::uint32_t elapsed_ms) {
  return color * (kLightGain * LavaPulseAt(elapsed_ms));
}

glm::vec3 LavaSelfLightAt(const LavaGlow& glow, std::uint32_t elapsed_ms) {
  return LavaLightColorAt(glow.color, elapsed_ms) * glow.heat;
}

glm::vec3 LavaLightingAt(const LavaGlowMap& map, const glm::vec3& light,
                         const glm::vec3& world_position) {
  if (map.empty()) {
    return glm::vec3(0.0F);
  }
  const glm::vec4 box = LavaGlowBoxOf(map);
  // Le texel sous le point, bordé comme la texture l'est.
  constexpr float kHalfTexel = 0.5F;
  const float column =
      std::clamp((world_position.x - box.x) * box.z * static_cast<float>(map.columns) - kHalfTexel,
                 0.0F, static_cast<float>(map.columns - 1));
  const float row =
      std::clamp((world_position.z - box.y) * box.w * static_cast<float>(map.rows) - kHalfTexel,
                 0.0F, static_cast<float>(map.rows - 1));
  const auto first_column = static_cast<std::int32_t>(column);
  const auto first_row = static_cast<std::int32_t>(row);
  const std::int32_t next_column = std::min(first_column + 1, map.columns - 1);
  const std::int32_t next_row = std::min(first_row + 1, map.rows - 1);
  const float across = column - static_cast<float>(first_column);
  const float along = row - static_cast<float>(first_row);
  const auto read = [&](const std::vector<float>& field) {
    const auto at = [&](std::int32_t at_column, std::int32_t at_row) {
      return field[static_cast<std::size_t>(at_row) * static_cast<std::size_t>(map.columns) +
                   static_cast<std::size_t>(at_column)];
    };
    return glm::mix(glm::mix(at(first_column, first_row), at(next_column, first_row), across),
                    glm::mix(at(first_column, next_row), at(next_column, next_row), across), along);
  };
  const float above =
      world_position.y - (map.level_low_world + map.level_span_world * read(map.level));
  const float kept = std::clamp(1.0F - above / kRiseWorld, 0.0F, 1.0F);
  const float drowned = read(map.covered) * std::clamp(-above / kSinkWorld, 0.0F, 1.0F);
  return light * (read(map.share) * kept * kept * (1.0F - drowned));
}

}  // namespace ro::render
