#include "ro/render/puddle_map.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <optional>
#include <queue>
#include <utility>

#include "ro/render/terrain_relief.h"

namespace ro::render {
namespace {

// LA RUGOSITÉ : une ondulation large, qui fait les flaques, et une plus fine, qui
// en découpe les bords. Leur longueur et leur hauteur, en unités du monde.
constexpr float kBroadLength = 27.0F;
constexpr float kBroadHeight = 0.75F;
constexpr float kFineLength = 11.0F;
constexpr float kFineHeight = 0.34F;

// CE QU'UN BASSIN GARDE TOUJOURS au-dessus de son creux le plus profond : une
// petite fosse dont le fond tombe sur une bosse resterait sinon à sec.
constexpr float kLeastPuddle = 0.2F;

// Les quatre voisins d'un point.
constexpr std::array<std::pair<std::int32_t, std::int32_t>, 4> kNeighbours = {
    {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};

float Hash(std::int32_t x, std::int32_t y) {
  std::uint32_t state =
      static_cast<std::uint32_t>(x) * 0x8DA6B343U ^ static_cast<std::uint32_t>(y) * 0xD8163841U;
  state = (state ^ (state >> 13U)) * 0x5BD1E995U;
  state ^= state >> 15U;
  return static_cast<float>(state >> 8U) / 16777216.0F;
}

float SmoothNoise(float x, float y) {
  const float cell_x = std::floor(x);
  const float cell_y = std::floor(y);
  const auto soften = [](float share) { return share * share * (3.0F - 2.0F * share); };
  const float across = soften(x - cell_x);
  const float along = soften(y - cell_y);
  const auto column = static_cast<std::int32_t>(cell_x);
  const auto row = static_cast<std::int32_t>(cell_y);
  return std::lerp(std::lerp(Hash(column, row), Hash(column + 1, row), across),
                   std::lerp(Hash(column, row + 1), Hash(column + 1, row + 1), across), along);
}

// Le niveau où l'eau s'arrête en chaque point : elle monte depuis les sorties, la
// plus basse d'abord, et un creux se remplit jusqu'à son seuil.
std::vector<float> FilledLevels(const PuddleGround& ground, const std::vector<float>& rough) {
  using Reached = std::pair<float, std::size_t>;
  std::priority_queue<Reached, std::vector<Reached>, std::greater<>> front;
  std::vector<float> level(rough.size(), std::numeric_limits<float>::quiet_NaN());
  const auto dry_exit = [&ground](std::int32_t column, std::int32_t row) {
    return column < 0 || row < 0 || column >= ground.columns || row >= ground.rows ||
           std::isnan(ground.height[ground.IndexOf(column, row)]);
  };
  for (std::int32_t row = 0; row < ground.rows; ++row) {
    for (std::int32_t column = 0; column < ground.columns; ++column) {
      const std::size_t index = ground.IndexOf(column, row);
      if (std::isnan(rough[index])) {
        continue;
      }
      const bool drains = std::ranges::any_of(kNeighbours, [&](const auto& step) {
        return dry_exit(column + step.first, row + step.second);
      });
      if (drains) {
        level[index] = rough[index];
        front.emplace(level[index], index);
      }
    }
  }
  while (!front.empty()) {
    const auto [reached, index] = front.top();
    front.pop();
    const auto column = static_cast<std::int32_t>(index % static_cast<std::size_t>(ground.columns));
    const auto row = static_cast<std::int32_t>(index / static_cast<std::size_t>(ground.columns));
    for (const auto& [across, along] : kNeighbours) {
      if (dry_exit(column + across, row + along)) {
        continue;
      }
      const std::size_t next = ground.IndexOf(column + across, row + along);
      if (std::isnan(level[next])) {
        level[next] = std::max(rough[next], reached);
        front.emplace(level[next], next);
      }
    }
  }
  return level;
}

}  // namespace

float GroundRoughness(float world_x, float world_z) {
  return SmoothNoise(world_x / kBroadLength, world_z / kBroadLength) * kBroadHeight +
         SmoothNoise(world_x / kFineLength, world_z / kFineLength) * kFineHeight;
}

PuddleGround ReadPuddleGround(const formats::GndMap& gnd, const WaterDepthMap& water,
                              std::span<const std::uint8_t> invisible_tiles,
                              std::int32_t ground_subdivisions) {
  constexpr std::int32_t kN = kPuddleSubdivisions;
  PuddleGround ground;
  ground.columns = gnd.width() * kN;
  ground.rows = gnd.height() * kN;
  ground.row_zero_z = static_cast<float>(gnd.height() + 1) * kWorldUnitsPerCube;
  ground.height.assign(
      static_cast<std::size_t>(ground.columns) * static_cast<std::size_t>(ground.rows),
      std::numeric_limits<float>::quiet_NaN());
  const bool rounded = ground_subdivisions > kFlatGroundSubdivisions;
  for (std::int32_t y = 0; y < gnd.height(); ++y) {
    for (std::int32_t x = 0; x < gnd.width(); ++x) {
      const std::int32_t tile = gnd.at(x, y).tile_up;
      const auto rank = static_cast<std::size_t>(tile);
      if (tile < 0 || (rank < invisible_tiles.size() && invisible_tiles[rank] != 0)) {
        continue;
      }
      const std::optional<CubeRelief> relief =
          rounded ? std::optional<CubeRelief>(CubeReliefOf(gnd, x, y, invisible_tiles))
                  : std::nullopt;
      for (std::int32_t row = 0; row < kN; ++row) {
        for (std::int32_t column = 0; column < kN; ++column) {
          // LES DEUX GRILLES ONT LE MÊME PAS : le point de la profondeur est au
          // coin du quart de cube dont ce point-ci est le milieu.
          const float depth =
              water.At(x * kWaterDepthSubdivisions + column, y * kWaterDepthSubdivisions + row);
          if (depth > 0.0F) {
            continue;
          }
          const float across = (static_cast<float>(column) + 0.5F) / static_cast<float>(kN);
          const float along = (static_cast<float>(row) + 0.5F) / static_cast<float>(kN);
          const float height = relief.has_value()
                                   ? ReliefHeightIn(*relief, across, along)
                                   : FlatGroundHeightIn(gnd.at(x, y).corner_height, across, along);
          // L'axe vertical du fichier descend, celui du monde monte.
          ground.height[ground.IndexOf(x * kN + column, y * kN + row)] = -height;
        }
      }
    }
  }
  return ground;
}

PuddleMap FillPuddles(PuddleGround ground) {
  PuddleMap map;
  std::vector<float> rough(ground.height.size());
  for (std::int32_t row = 0; row < ground.rows; ++row) {
    for (std::int32_t column = 0; column < ground.columns; ++column) {
      const std::size_t index = ground.IndexOf(column, row);
      rough[index] =
          ground.height[index] +
          GroundRoughness((static_cast<float>(column) + 0.5F) * kPuddleSpacing,
                          ground.row_zero_z - (static_cast<float>(row) + 0.5F) * kPuddleSpacing);
    }
  }
  const std::vector<float> level = FilledLevels(ground, rough);
  map.depth.assign(rough.size(), 0.0F);

  // UN BASSIN APRÈS L'AUTRE : son eau ne dépasse son sol le plus bas que de
  // `kDeepestPuddle`. 🔴 LE SOL, et non son creux le plus profond : une plaine n'est
  // qu'un seul bassin, où un creux plus marqué assécherait tous les autres.
  std::vector<bool> seen(rough.size(), false);
  std::vector<std::size_t> pool;
  const auto holds_water = [&](std::size_t index) { return level[index] > rough[index]; };
  for (std::size_t start = 0; start < rough.size(); ++start) {
    if (seen[start] || !holds_water(start)) {
      continue;
    }
    pool.assign(1, start);
    seen[start] = true;
    float lowest_ground = ground.height[start];
    float lowest_hollow = rough[start];
    for (std::size_t rank = 0; rank < pool.size(); ++rank) {
      const std::size_t index = pool[rank];
      lowest_ground = std::min(lowest_ground, ground.height[index]);
      lowest_hollow = std::min(lowest_hollow, rough[index]);
      const auto column =
          static_cast<std::int32_t>(index % static_cast<std::size_t>(ground.columns));
      const auto row = static_cast<std::int32_t>(index / static_cast<std::size_t>(ground.columns));
      for (const auto& [across, along] : kNeighbours) {
        const std::int32_t next_column = column + across;
        const std::int32_t next_row = row + along;
        if (next_column < 0 || next_row < 0 || next_column >= ground.columns ||
            next_row >= ground.rows) {
          continue;
        }
        const std::size_t next = ground.IndexOf(next_column, next_row);
        if (!seen[next] && holds_water(next)) {
          seen[next] = true;
          pool.push_back(next);
        }
      }
    }
    const float highest = std::max(lowest_ground + kDeepestPuddle, lowest_hollow + kLeastPuddle);
    for (const std::size_t index : pool) {
      const float surface = std::min(level[index], highest);
      map.depth[index] = std::max(surface - rough[index], 0.0F);
    }
  }
  map.ground = std::move(ground);
  return map;
}

}  // namespace ro::render
