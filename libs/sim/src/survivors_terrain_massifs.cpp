#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "ro/sim/survivors_terrain.h"

#include "survivors_terrain_detail.h"

namespace ro::sim::terrain_detail {
namespace {

// ── LES MASSIFS ET LES COULÉES (voir kTerrainRegionCells).

// « SURVMASS » pour ce que porte une région, « SURVCRET » pour ses nœuds.
constexpr std::uint64_t kMassifSalt = 0x5355'5256'4D41'5353ULL;
constexpr std::uint64_t kNodeSalt = 0x5355'5256'4352'4554ULL;

// Une région se compte en CUBES du sol, de deux cases : le rocher et la lave
// se dessinent d'un bloc, comme les murs d'une salle.
constexpr std::int32_t kCubeCells = kTerrainWallCells;
constexpr std::int32_t kRegionCubes = kTerrainRegionCells / kCubeCells;
constexpr std::int32_t kRegionChunks = kTerrainRegionCells / kTerrainChunkCells;
constexpr std::int32_t kMarginCubes = kTerrainRegionMarginCells / kCubeCells;
constexpr std::int32_t kSpanCubes = kRegionCubes - 2 * kMarginCubes;
constexpr std::int32_t kFirstCube = kMarginCubes;
constexpr std::int32_t kEndCube = kRegionCubes - kMarginCubes;

// Les largeurs et les écarts se comptent en seizièmes de cube.
constexpr std::int32_t kSixteenths = 16;
// Un nœud tous les quatre cubes : l'axe y plie, les largeurs y changent.
constexpr std::int32_t kNodeCubes = 4;
constexpr std::size_t kNodes = static_cast<std::size_t>(kRegionCubes / kNodeCubes) + 1;
constexpr std::int32_t kMostBend = 2 * kSixteenths;
// La demi-épaisseur d'un massif : de cinq à onze cases.
constexpr std::int32_t kLeastHalfRock = 5 * kSixteenths / 2;
constexpr std::int32_t kMostHalfRock = 11 * kSixteenths / 2;
// La largeur d'une coulée : de cinq à neuf cases.
constexpr std::int32_t kLeastLava = 5 * kSixteenths / 2;
constexpr std::int32_t kMostLava = 9 * kSixteenths / 2;
// La longueur d'un massif, en cubes ; une coulée traverse toute sa région.
constexpr std::int32_t kLeastRockCubes = 16;
static_assert(kLeastRockCubes <= kSpanCubes);
// L'axe entre et sort entre ces cubes ; plus large pour une coulée seule, et
// décalé à l'opposé de la coulée qui longe un massif.
constexpr std::int32_t kAxisFirstCube = 12;
constexpr std::int32_t kAxisLastCube = 20;
constexpr std::int32_t kLoneLavaAxisFirstCube = 8;
constexpr std::int32_t kLoneLavaAxisLastCube = 24;
constexpr std::int32_t kAxisAside = 2 * kSixteenths;
// L'amincissement d'un bout, en seizièmes, cube par cube depuis ce bout.
constexpr std::array<std::int32_t, 3> kTaper = {6, 11, 14};

// Un entier de [least, most], tiré de `mixed`.
[[nodiscard]] std::int32_t Between(std::uint64_t mixed, std::int32_t least,
                                   std::int32_t most) noexcept {
  return least + static_cast<std::int32_t>(mixed % static_cast<std::uint64_t>(most - least + 1));
}

// Des cubes d'un seul tenant, [low, high) ; vide si high <= low.
struct CubeSpan {
  std::int32_t low = 0;
  std::int32_t high = 0;
  [[nodiscard]] bool Holds(std::int32_t cube) const noexcept { return cube >= low && cube < high; }
};

[[nodiscard]] CubeSpan Clamped(std::int32_t low, std::int32_t high) noexcept {
  return CubeSpan{.low = std::max(low, kFirstCube), .high = std::min(high, kEndCube)};
}

// Ce que couvre chaque colonne d'une région : son rocher et sa lave, qui se
// touchent quand elle a les deux, si bien qu'ils ne font qu'un intervalle.
struct RegionCover {
  std::array<CubeSpan, static_cast<std::size_t>(kRegionCubes)> rock{};
  std::array<CubeSpan, static_cast<std::size_t>(kRegionCubes)> lava{};
  // Vrai si les colonnes de la région sont ses rangées : un massif du sud au nord.
  bool turned = false;
};

using Nodes = std::array<std::int32_t, kNodes>;

[[nodiscard]] Nodes DrawNodes(std::uint64_t mix, std::uint64_t kind, std::int32_t least,
                              std::int32_t most) noexcept {
  Nodes nodes{};
  for (std::size_t node = 0; node < nodes.size(); ++node) {
    nodes[node] = Between(MixStep(MixStep(mix, kind), node), least, most);
  }
  return nodes;
}

[[nodiscard]] std::int32_t NodeAt(const Nodes& nodes, std::int32_t column) noexcept {
  const auto node = static_cast<std::size_t>(column / kNodeCubes);
  const std::int32_t past = column % kNodeCubes;
  return (nodes[node] * (kNodeCubes - past) + nodes[node + 1] * past) / kNodeCubes;
}

// La part, en seizièmes, qu'un bout laisse à une largeur dans [first, end).
[[nodiscard]] std::int32_t TaperAt(std::int32_t column, std::int32_t first,
                                   std::int32_t end) noexcept {
  const auto from_end = static_cast<std::size_t>(std::min(column - first, end - 1 - column));
  return from_end < kTaper.size() ? kTaper[from_end] : kSixteenths;
}

[[nodiscard]] std::int32_t Rounded(std::int32_t sixteenths) noexcept {
  return (sixteenths + kSixteenths / 2) / kSixteenths;
}

[[nodiscard]] RegionCover CoverOf(const TerrainRule& rule, std::uint64_t run_seed,
                                  std::int64_t region_x, std::int64_t region_y) {
  const std::uint64_t mix = Mix(run_seed, kMassifSalt, region_x, region_y);
  // Une composante par tirage : aucun ne se lit sur les bits d'un autre.
  std::uint64_t drawn = 0;
  const auto draw = [&] { return MixStep(mix, ++drawn); };
  const bool has_rock = draw() % kTerrainPerMille < rule.massif_per_mille;
  const bool has_lava = draw() % kTerrainPerMille < rule.lava_flow_per_mille;
  RegionCover cover;
  cover.turned = draw() % 2 != 0;
  const bool lava_below = draw() % 2 != 0;
  const std::int32_t axis_first = has_rock ? kAxisFirstCube : kLoneLavaAxisFirstCube;
  const std::int32_t axis_last = has_rock ? kAxisLastCube : kLoneLavaAxisLastCube;
  const std::int32_t enters = Between(draw(), axis_first, axis_last) * kSixteenths;
  const std::int32_t leaves = Between(draw(), axis_first, axis_last) * kSixteenths;
  const std::int32_t rock_cubes = Between(draw(), kLeastRockCubes, kSpanCubes);
  const std::int32_t rock_first = Between(draw(), kFirstCube, kEndCube - rock_cubes);
  const std::int32_t rock_end = rock_first + rock_cubes;
  if (!has_rock && !has_lava) return cover;

  const std::uint64_t node_mix = Mix(run_seed, kNodeSalt, region_x, region_y);
  const Nodes bends = DrawNodes(node_mix, 0, -kMostBend, kMostBend);
  const Nodes halves = DrawNodes(node_mix, 1, kLeastHalfRock, kMostHalfRock);
  const Nodes widths = DrawNodes(node_mix, 2, kLeastLava, kMostLava);
  const std::int32_t aside = has_rock && has_lava ? (lava_below ? kAxisAside : -kAxisAside) : 0;
  for (std::int32_t column = kFirstCube; column < kEndCube; ++column) {
    const std::int32_t axis =
        (enters * (kEndCube - column) + leaves * (column - kFirstCube)) / kSpanCubes +
        NodeAt(bends, column) + aside;
    const auto rank = static_cast<std::size_t>(column);
    const bool on_rock = has_rock && column >= rock_first && column < rock_end;
    const std::int32_t half =
        on_rock ? NodeAt(halves, column) * TaperAt(column, rock_first, rock_end) / kSixteenths : 0;
    if (on_rock) cover.rock[rank] = Clamped(Rounded(axis - half), Rounded(axis + half));
    if (!has_lava) continue;
    const std::int32_t width = std::max(
        1, Rounded(NodeAt(widths, column) * TaperAt(column, kFirstCube, kEndCube) / kSixteenths));
    if (!has_rock) {
      const std::int32_t low = Rounded(axis - width * kSixteenths / 2);
      cover.lava[rank] = Clamped(low, low + width);
    } else if (lava_below) {
      const std::int32_t foot = Rounded(axis - half);
      cover.lava[rank] = Clamped(foot - width, foot);
    } else {
      const std::int32_t foot = Rounded(axis + half);
      cover.lava[rank] = Clamped(foot, foot + width);
    }
  }
  return cover;
}

}  // namespace

bool HasMassifs(const TerrainRule& rule) noexcept {
  return rule.massif_per_mille > 0 || rule.lava_flow_per_mille > 0;
}

void PaintMassifs(const TerrainRule& rule, std::uint64_t run_seed, TerrainChunk& chunk) {
  if (!HasMassifs(rule)) return;
  // Un rang de régions sur deux se décale d'un morceau : la région contient
  // toujours le morceau entier.
  const std::int64_t region_y = FloorDivide(chunk.chunk_y, kRegionChunks);
  const std::int64_t shift = region_y % 2 != 0 ? 1 : 0;
  const std::int64_t region_x = FloorDivide(std::int64_t{chunk.chunk_x} - shift, kRegionChunks);
  const RegionCover cover = CoverOf(rule, run_seed, region_x, region_y);
  constexpr std::int32_t kChunkCubes = kTerrainChunkCells / kCubeCells;
  const auto first_x =
      static_cast<std::int32_t>(std::int64_t{chunk.chunk_x} - shift - region_x * kRegionChunks) *
      kChunkCubes;
  const auto first_y =
      static_cast<std::int32_t>(std::int64_t{chunk.chunk_y} - region_y * kRegionChunks) *
      kChunkCubes;
  const std::int64_t west = std::int64_t{chunk.chunk_x} * kTerrainChunkCells;
  const std::int64_t south = std::int64_t{chunk.chunk_y} * kTerrainChunkCells;
  for (std::int32_t y = 0; y < kChunkCubes; ++y) {
    for (std::int32_t x = 0; x < kChunkCubes; ++x) {
      const std::int32_t along = cover.turned ? first_y + y : first_x + x;
      const std::int32_t across = cover.turned ? first_x + x : first_y + y;
      const auto column = static_cast<std::size_t>(along);
      const bool rock = cover.rock[column].Holds(across);
      const bool lava = !rock && cover.lava[column].Holds(across);
      if (!rock && !lava) continue;
      const std::int32_t cell_x = x * kCubeCells;
      const std::int32_t cell_y = y * kCubeCells;
      if (DistanceFromStart(west + cell_x, south + cell_y, west + cell_x + kCubeCells - 1,
                            south + cell_y + kCubeCells - 1) < rule.clearing_cells) {
        continue;
      }
      for (std::int32_t dy = 0; dy < kCubeCells; ++dy) {
        for (std::int32_t dx = 0; dx < kCubeCells; ++dx) {
          const std::size_t cell = LocalCell(cell_x + dx, cell_y + dy);
          chunk.passable[cell] = 0U;
          chunk.wall[cell] = rock ? 1U : 0U;
          chunk.lava[cell] = lava ? 1U : 0U;
        }
      }
    }
  }
}

}  // namespace ro::sim::terrain_detail
