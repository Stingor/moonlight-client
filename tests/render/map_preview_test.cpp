#include "ro/render/map_preview.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include "ro/formats/gnd.h"
#include "ro/render/terrain_mesh.h"

#include "support/map_builder.h"

using ro::formats::GndMap;
using ro::render::CellPositionAt;
using ro::render::MapPreviewFrame;
using ro::render::MapPreviewFrameOf;
using ro::render::ReduceMapPreview;
using ro::render::TerrainMesh;
using ro::test_support::BuildGnd;
using ro::test_support::GndBuildOptions;
using ro::test_support::GndCubeSpec;

namespace {

// Une carte plate de vingt cubes sur dix : quarante cellules sur vingt. Plus
// large que haute, pour qu'un axe échangé se voie.
constexpr std::int32_t kCubesWide = 20;
constexpr std::int32_t kCubesHigh = 10;
constexpr std::int32_t kCellsWide = kCubesWide * 2;
constexpr std::int32_t kCellsHigh = kCubesHigh * 2;

GndMap FlatMap() {
  GndBuildOptions options;
  options.width = kCubesWide;
  options.height = kCubesHigh;
  options.texture_paths = {"sol.bmp"};
  options.tile_count = 1;
  options.cubes.assign(static_cast<std::size_t>(kCubesWide * kCubesHigh),
                       GndCubeSpec{.corner_height = {0.0F, 0.0F, 0.0F, 0.0F}, .tile_up = 0});
  auto gnd = GndMap::Parse(BuildGnd(options));
  REQUIRE(gnd.has_value());
  return std::move(*gnd);
}

// Où le coin d'une cellule tombe dans l'image, en fractions depuis le haut à
// gauche. `CellPositionAt` vise le centre : le coin bas-gauche est un
// demi-cellule avant.
glm::vec2 ImageFractionOfCorner(const MapPreviewFrame& frame, const GndMap& gnd, float corner_x,
                                float corner_y) {
  const std::array<float, 3> world = CellPositionAt(gnd, corner_x - 0.5F, corner_y - 0.5F);
  const glm::vec4 clip = frame.camera.ProjectionMatrix(frame.aspect_ratio) *
                         frame.camera.ViewMatrix() * glm::vec4(world[0], world[1], world[2], 1.0F);
  const glm::vec3 ndc = glm::vec3(clip) / clip.w;
  return {(ndc.x + 1.0F) * 0.5F, (1.0F - ndc.y) * 0.5F};
}

bool Near(float actual, float expected) { return std::abs(actual - expected) < 1e-4F; }

}  // namespace

TEST_CASE("l'aperçu couvre la grille bord à bord, le nord en haut", "[render][map_preview]") {
  const GndMap gnd = FlatMap();
  const std::optional<MapPreviewFrame> frame =
      MapPreviewFrameOf(gnd, TerrainMesh{}, kCellsWide, kCellsHigh);
  REQUIRE(frame.has_value());

  // Le coin sud-ouest de la grille en bas à gauche, le nord-est en haut à droite.
  const glm::vec2 south_west = ImageFractionOfCorner(*frame, gnd, 0.0F, 0.0F);
  CHECK(Near(south_west.x, 0.0F));
  CHECK(Near(south_west.y, 1.0F));
  const glm::vec2 north_east = ImageFractionOfCorner(*frame, gnd, static_cast<float>(kCellsWide),
                                                     static_cast<float>(kCellsHigh));
  CHECK(Near(north_east.x, 1.0F));
  CHECK(Near(north_east.y, 0.0F));

  // La règle de la minimap : (x / largeur, (hauteur − y) / hauteur).
  const glm::vec2 inside = ImageFractionOfCorner(*frame, gnd, 10.0F, 5.0F);
  CHECK(Near(inside.x, 10.0F / kCellsWide));
  CHECK(Near(inside.y, (kCellsHigh - 5.0F) / kCellsHigh));
}

TEST_CASE("l'aperçu garde les proportions de la grille", "[render][map_preview]") {
  const GndMap gnd = FlatMap();
  const std::optional<MapPreviewFrame> frame =
      MapPreviewFrameOf(gnd, TerrainMesh{}, kCellsWide, kCellsHigh);
  REQUIRE(frame.has_value());
  CHECK(frame->width_px ==
        ro::render::kMapPreviewLongestSidePx * ro::render::kMapPreviewSupersampling);
  CHECK(frame->width_px == frame->height_px * 2);
}

TEST_CASE("une grille vide n'a pas d'aperçu", "[render][map_preview]") {
  const GndMap gnd = FlatMap();
  CHECK_FALSE(MapPreviewFrameOf(gnd, TerrainMesh{}, 0, kCellsHigh).has_value());
}

TEST_CASE("la réduction moyenne et rend plein ce qui est peint", "[render][map_preview]") {
  // Deux pixels sur un : un rouge à demi couvert, un vide.
  ro::formats::Image painted;
  painted.width = 2;
  painted.height = 1;
  painted.pixels = {200, 0, 0, 128, 0, 0, 0, 0};
  const ro::formats::Image reduced = ReduceMapPreview(painted, 2);
  REQUIRE(reduced.width == 1);
  REQUIRE(reduced.height == 1);
  CHECK(reduced.pixels == std::vector<std::uint8_t>{100, 0, 0, 127});
}
