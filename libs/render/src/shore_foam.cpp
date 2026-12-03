#include "ro/render/shore_foam.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <tuple>

#include "ro/render/terrain_mesh.h"
#include "ro/render/terrain_relief.h"

namespace ro::render {
namespace {

using formats::GndMap;
using formats::GndWaterZone;

// Les coins d'un cube dans l'ordre du GND : proche-gauche, proche-droit,
// fond-gauche, fond-droit.
constexpr std::size_t kNearLeft = 0;
constexpr std::size_t kNearRight = 1;
constexpr std::size_t kBackLeft = 2;
constexpr std::size_t kBackRight = 3;

// LE SOL PLAT : les deux triangles du terrain, coupés par la diagonale qui va
// du coin du fond à gauche au coin proche à droite — celle que pose le
// maillage. Une interpolation bilinéaire s'en écarterait au milieu du cube.
float FlatGroundAt(const std::array<float, 4>& h, float across, float along) {
  if (across + along >= 1.0F) {
    // Le triangle du fond : fond-gauche, fond-droit, proche-droit.
    return h[kBackRight] + (across - 1.0F) * (h[kBackRight] - h[kBackLeft]) +
           (along - 1.0F) * (h[kBackRight] - h[kNearRight]);
  }
  // Le triangle proche : fond-gauche, proche-droit, proche-gauche.
  return h[kNearLeft] + across * (h[kNearRight] - h[kNearLeft]) +
         along * (h[kBackLeft] - h[kNearLeft]);
}

float RoundedGroundAt(const CubeRelief& relief, float across, float along) {
  return ReliefHeightIn(relief, across, along);
}

// Vrai si le cube a un dessus que le terrain dessine : ni sans carreau, ni
// troué par une texture toute transparente.
bool CubeHasTop(const GndMap& gnd, std::span<const std::uint8_t> invisible_tiles,
                std::int32_t cube_x, std::int32_t cube_y) {
  const std::int32_t tile = gnd.at(cube_x, cube_y).tile_up;
  const auto rank = static_cast<std::size_t>(tile);
  return tile >= 0 && !(rank < invisible_tiles.size() && invisible_tiles[rank] != 0);
}

// LA RIVE MESURÉE : la grille commune des profondeurs, de quatre points par côté
// de cube, et pour chaque point le point du rivage le plus proche.
//
// Les indices de point sont GLOBAUX : le point (i, j) tombe dans le cube
// (i / N, j / N), et la dernière colonne d'un cube est la première du suivant.
// C'est ce partage qui rend la distance continue d'un cube à l'autre.
class ShoreField {
 public:
  ShoreField(const GndMap& gnd, const WaterCover& cover,
             std::span<const std::uint8_t> invisible_tiles, std::int32_t ground_subdivisions);

  // La distance signée au rivage du point (i, j), en unités du monde, et la
  // pente moyenne du fond qui y mène.
  struct Reading {
    float distance = kShoreFoamFar;
    float slope = kShoreFoamMinSlope;
  };
  [[nodiscard]] Reading At(std::int32_t i, std::int32_t j) const;

 private:
  struct Point {
    float i = 0.0F;
    float j = 0.0F;
  };

  [[nodiscard]] std::size_t IndexOf(std::int32_t i, std::int32_t j) const {
    return static_cast<std::size_t>(j - first_j_) * static_cast<std::size_t>(columns_) +
           static_cast<std::size_t>(i - first_i_);
  }
  void FillDepths(const GndMap& gnd, const WaterCover& cover,
                  std::span<const std::uint8_t> invisible_tiles, std::int32_t ground_subdivisions,
                  std::int32_t last_cube_x, std::int32_t last_cube_y);
  void SeedCrossings();
  // Propose à `target` le rivage le plus proche de `source`.
  void Offer(std::size_t target, std::int32_t i, std::int32_t j, std::size_t source);
  void Propagate();

  std::int32_t first_i_ = 0;
  std::int32_t first_j_ = 0;
  std::int32_t columns_ = 0;
  std::int32_t rows_ = 0;
  // Sous la nappe au repos, en unités du fichier ; NaN sur un trou de la carte.
  std::vector<float> depth_;
  std::vector<Point> nearest_;
  std::vector<float> nearest_squared_;
};

// Les cubes de terre ferme qu'on mesure autour de l'eau : assez pour que le
// rivage d'un cube de bord soit trouvé même s'il passe dans le cube voisin.
constexpr std::int32_t kMarginCubes = 2;
constexpr float kNoCrossing = std::numeric_limits<float>::max();
// Le pas de la grille, en unités du monde.
constexpr float kSampleSpacing = kWorldUnitsPerCube / static_cast<float>(kShoreFoamSubdivisions);

ShoreField::ShoreField(const GndMap& gnd, const WaterCover& cover,
                       std::span<const std::uint8_t> invisible_tiles,
                       std::int32_t ground_subdivisions) {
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
  low_x = std::max(0, low_x - kMarginCubes);
  low_y = std::max(0, low_y - kMarginCubes);
  high_x = std::min(gnd.width() - 1, high_x + kMarginCubes);
  high_y = std::min(gnd.height() - 1, high_y + kMarginCubes);

  first_i_ = low_x * kShoreFoamSubdivisions;
  first_j_ = low_y * kShoreFoamSubdivisions;
  columns_ = (high_x - low_x + 1) * kShoreFoamSubdivisions + 1;
  rows_ = (high_y - low_y + 1) * kShoreFoamSubdivisions + 1;
  const auto count = static_cast<std::size_t>(columns_) * static_cast<std::size_t>(rows_);
  depth_.assign(count, std::numeric_limits<float>::quiet_NaN());
  nearest_.assign(count, Point{});
  nearest_squared_.assign(count, kNoCrossing);

  FillDepths(gnd, cover, invisible_tiles, ground_subdivisions, high_x, high_y);
  SeedCrossings();
  Propagate();
}

void ShoreField::FillDepths(const GndMap& gnd, const WaterCover& cover,
                            std::span<const std::uint8_t> invisible_tiles,
                            std::int32_t ground_subdivisions, std::int32_t last_cube_x,
                            std::int32_t last_cube_y) {
  const bool rounded = ground_subdivisions > kFlatGroundSubdivisions;
  constexpr float kStep = 1.0F / static_cast<float>(kShoreFoamSubdivisions);
  const std::int32_t first_cube_x = first_i_ / kShoreFoamSubdivisions;
  const std::int32_t first_cube_y = first_j_ / kShoreFoamSubdivisions;
  // Rangée par rangée puis colonne par colonne : le cube suivant récrit l'arête
  // qu'il partage avec le précédent, et le point d'arête appartient ainsi au
  // cube où il tombe par division. Un trou n'écrit rien, et laisse l'arête à
  // son voisin.
  for (std::int32_t y = first_cube_y; y <= last_cube_y; ++y) {
    for (std::int32_t x = first_cube_x; x <= last_cube_x; ++x) {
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
      for (std::int32_t row = 0; row <= kShoreFoamSubdivisions; ++row) {
        for (std::int32_t column = 0; column <= kShoreFoamSubdivisions; ++column) {
          const float across = static_cast<float>(column) * kStep;
          const float along = static_cast<float>(row) * kStep;
          const float height = relief.has_value() ? RoundedGroundAt(*relief, across, along)
                                                  : FlatGroundAt(corners, across, along);
          depth_[IndexOf(x * kShoreFoamSubdivisions + column, y * kShoreFoamSubdivisions + row)] =
              height - level;
        }
      }
    }
  }
}

void ShoreField::SeedCrossings() {
  // LE RIVAGE PASSE OÙ LA PROFONDEUR CHANGE DE SIGNE entre deux points voisins,
  // à l'endroit que l'interpolation linéaire désigne.
  const auto cross = [this](std::int32_t i, std::int32_t j, std::int32_t next_i,
                            std::int32_t next_j) {
    const std::size_t from = IndexOf(i, j);
    const std::size_t to = IndexOf(next_i, next_j);
    const float a = depth_[from];
    const float b = depth_[to];
    if (std::isnan(a) || std::isnan(b) || (a > 0.0F) == (b > 0.0F)) {
      return;
    }
    const float t = a / (a - b);
    const Point crossing{static_cast<float>(i) + t * static_cast<float>(next_i - i),
                         static_cast<float>(j) + t * static_cast<float>(next_j - j)};
    for (const auto& [rank, at_i, at_j] :
         {std::tuple{from, i, j}, std::tuple{to, next_i, next_j}}) {
      const float di = crossing.i - static_cast<float>(at_i);
      const float dj = crossing.j - static_cast<float>(at_j);
      const float squared = di * di + dj * dj;
      if (squared < nearest_squared_[rank]) {
        nearest_squared_[rank] = squared;
        nearest_[rank] = crossing;
      }
    }
  };
  for (std::int32_t j = first_j_; j < first_j_ + rows_; ++j) {
    for (std::int32_t i = first_i_; i < first_i_ + columns_; ++i) {
      if (i + 1 < first_i_ + columns_) cross(i, j, i + 1, j);
      if (j + 1 < first_j_ + rows_) cross(i, j, i, j + 1);
    }
  }
}

void ShoreField::Offer(std::size_t target, std::int32_t i, std::int32_t j, std::size_t source) {
  if (nearest_squared_[source] == kNoCrossing) {
    return;
  }
  const Point& candidate = nearest_[source];
  const float di = candidate.i - static_cast<float>(i);
  const float dj = candidate.j - static_cast<float>(j);
  const float squared = di * di + dj * dj;
  if (squared < nearest_squared_[target]) {
    nearest_squared_[target] = squared;
    nearest_[target] = candidate;
  }
}

void ShoreField::Propagate() {
  // DEUX BALAYAGES, aller puis retour, où chaque point essaie le rivage de ses
  // voisins déjà vus : la transformée de distance de Danielsson. L'écart à la
  // distance exacte reste sous le pas de la grille, et il varie continûment.
  const std::int32_t last_i = first_i_ + columns_ - 1;
  const std::int32_t last_j = first_j_ + rows_ - 1;
  for (std::int32_t j = first_j_; j <= last_j; ++j) {
    for (std::int32_t i = first_i_; i <= last_i; ++i) {
      const std::size_t here = IndexOf(i, j);
      if (i > first_i_) Offer(here, i, j, IndexOf(i - 1, j));
      if (j > first_j_) {
        Offer(here, i, j, IndexOf(i, j - 1));
        if (i > first_i_) Offer(here, i, j, IndexOf(i - 1, j - 1));
        if (i < last_i) Offer(here, i, j, IndexOf(i + 1, j - 1));
      }
    }
    for (std::int32_t i = last_i - 1; i >= first_i_; --i) {
      Offer(IndexOf(i, j), i, j, IndexOf(i + 1, j));
    }
  }
  for (std::int32_t j = last_j; j >= first_j_; --j) {
    for (std::int32_t i = last_i; i >= first_i_; --i) {
      const std::size_t here = IndexOf(i, j);
      if (i < last_i) Offer(here, i, j, IndexOf(i + 1, j));
      if (j < last_j) {
        Offer(here, i, j, IndexOf(i, j + 1));
        if (i < last_i) Offer(here, i, j, IndexOf(i + 1, j + 1));
        if (i > first_i_) Offer(here, i, j, IndexOf(i - 1, j + 1));
      }
    }
    for (std::int32_t i = first_i_ + 1; i <= last_i; ++i) {
      Offer(IndexOf(i, j), i, j, IndexOf(i - 1, j));
    }
  }
}

ShoreField::Reading ShoreField::At(std::int32_t i, std::int32_t j) const {
  const std::size_t here = IndexOf(i, j);
  const float depth = depth_[here];
  if (std::isnan(depth) || nearest_squared_[here] == kNoCrossing) {
    return {};
  }
  const float distance = std::sqrt(nearest_squared_[here]) * kSampleSpacing;
  // Au ras du rivage, la profondeur et la distance tendent ensemble vers zéro :
  // leur quotient ne se lit plus qu'à un quart de pas.
  constexpr float kClosestRead = kSampleSpacing / 4.0F;
  const float slope = std::abs(depth) / std::max(distance, kClosestRead);
  return {.distance = std::min(depth > 0.0F ? distance : -distance, kShoreFoamFar),
          .slope = std::clamp(slope, kShoreFoamMinSlope, kShoreFoamMaxSlope)};
}

// VRAI SI L'ÉCUME PEUT PARAÎTRE en ce point à un instant ou à un autre : la
// houle déplace la ligne d'au plus `hauteur / pente`, de part et d'autre.
bool FoamCanReach(const GndWaterZone& zone, const ShoreFoamVertex& vertex) {
  const float swing = std::abs(zone.wave_height) / vertex.shore_slope;
  return vertex.shore_distance - swing <= kShoreFoamReach && vertex.shore_distance + swing >= 0.0F;
}

}  // namespace

ShoreFoam BuildShoreFoam(const GndMap& gnd, const WaterCover& cover,
                         std::span<const std::uint8_t> invisible_tiles,
                         std::int32_t ground_subdivisions) {
  ShoreFoam foam;
  if (cover.cubes.empty()) {
    return foam;
  }
  const ShoreField field(gnd, cover, invisible_tiles, ground_subdivisions);
  const bool rounded = ground_subdivisions > kFlatGroundSubdivisions;
  const float depth = static_cast<float>(gnd.height()) * kWorldUnitsPerCube;
  constexpr std::int32_t kSide = kShoreFoamSubdivisions + 1;
  constexpr float kStep = 1.0F / static_cast<float>(kShoreFoamSubdivisions);

  std::vector<std::vector<ShoreFoamVertex>> by_zone(cover.zones.size());
  std::vector<ShoreFoamVertex> grid(static_cast<std::size_t>(kSide) * kSide);

  for (const WaterCube& water_cube : cover.cubes) {
    const std::int32_t x = water_cube.cube_x;
    const std::int32_t y = water_cube.cube_y;
    const GndWaterZone& zone = cover.zones[water_cube.zone];
    const std::array<float, 4>& corners = gnd.at(x, y).corner_height;
    const std::optional<CubeRelief> relief =
        rounded ? std::optional<CubeRelief>(CubeReliefOf(gnd, x, y, invisible_tiles))
                : std::nullopt;

    const float left = static_cast<float>(x) * kWorldUnitsPerCube;
    const float z_back = depth - static_cast<float>(y) * kWorldUnitsPerCube;
    const float u_base = static_cast<float>(x % kWaterTileCubes);
    const float v_base = static_cast<float>(y % kWaterTileCubes);

    bool reached = false;
    for (std::int32_t row = 0; row < kSide; ++row) {
      for (std::int32_t column = 0; column < kSide; ++column) {
        const float across = static_cast<float>(column) * kStep;
        const float along = static_cast<float>(row) * kStep;
        const float ground = relief.has_value() ? RoundedGroundAt(*relief, across, along)
                                                : FlatGroundAt(corners, across, along);
        const ShoreField::Reading shore =
            field.At(x * kShoreFoamSubdivisions + column, y * kShoreFoamSubdivisions + row);
        ShoreFoamVertex& vertex = grid[static_cast<std::size_t>(row * kSide + column)];
        // Le fond du cube est à `z_back` ; `along` y va de 0 au bord proche à 1.
        vertex.position = {left + across * kWorldUnitsPerCube, -zone.level,
                           z_back + (1.0F - along) * kWorldUnitsPerCube};
        vertex.texture_uv = {(u_base + across) / kWaterTileCubes,
                             (v_base + along) / kWaterTileCubes};
        vertex.cube_uv = {across, along};
        vertex.wave_step = static_cast<float>(x + y);
        // Les hauteurs du fichier descendent : un sol plus bas que la nappe a
        // un nombre plus GRAND que son niveau. Celle-ci est celle du cube
        // même, pas celle de la grille commune : au pied d'une paroi, le point
        // d'arête de la grille est le haut du mur.
        vertex.ground_depth = ground - zone.level;
        vertex.shore_distance = shore.distance;
        vertex.shore_slope = shore.slope;
        reached = reached || FoamCanReach(zone, vertex);
      }
    }
    if (!reached) {
      continue;
    }
    // 🔴 LA DIAGONALE DE CHAQUE SOUS-CARREAU VA DU PROCHE-GAUCHE AU FOND-DROIT,
    // comme celle de la nappe : chaque sous-triangle tombe alors dans un seul
    // triangle d'eau, et la houle qu'il interpole est exactement la sienne.
    // L'autre diagonale ferait flotter l'écume au-dessus ou au-dessous de
    // l'eau, d'un écart qui suivrait la vague.
    std::vector<ShoreFoamVertex>& out = by_zone[water_cube.zone];
    const auto at = [&grid](std::int32_t column, std::int32_t row) -> const ShoreFoamVertex& {
      return grid[static_cast<std::size_t>(row * kSide + column)];
    };
    for (std::int32_t row = 0; row < kShoreFoamSubdivisions; ++row) {
      for (std::int32_t column = 0; column < kShoreFoamSubdivisions; ++column) {
        const ShoreFoamVertex& near_left = at(column, row);
        const ShoreFoamVertex& near_right = at(column + 1, row);
        const ShoreFoamVertex& back_left = at(column, row + 1);
        const ShoreFoamVertex& back_right = at(column + 1, row + 1);
        out.push_back(back_left);
        out.push_back(back_right);
        out.push_back(near_left);
        out.push_back(back_right);
        out.push_back(near_right);
        out.push_back(near_left);
      }
    }
  }

  for (std::size_t index = 0; index < cover.zones.size(); ++index) {
    const std::vector<ShoreFoamVertex>& vertices = by_zone[index];
    if (vertices.empty()) {
      continue;
    }
    foam.zones.push_back(ShoreFoamZone{
        .settings = cover.zones[index],
        .first_vertex = static_cast<std::uint32_t>(foam.vertices.size()),
        .vertex_count = static_cast<std::uint32_t>(vertices.size()),
    });
    foam.vertices.insert(foam.vertices.end(), vertices.begin(), vertices.end());
  }
  return foam;
}

float ShoreFoamCycleAt(std::uint32_t elapsed_ms) {
  return static_cast<float>(elapsed_ms % kShoreFoamCycleMs) / static_cast<float>(kShoreFoamCycleMs);
}

}  // namespace ro::render
