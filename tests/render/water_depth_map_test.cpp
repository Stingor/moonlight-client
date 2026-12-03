#include "ro/render/water_depth_map.h"

#include <cmath>
#include <cstdint>
#include <limits>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ro/formats/gnd.h"
#include "ro/formats/rsw.h"
#include "ro/render/terrain_mesh.h"
#include "ro/render/water_plane.h"

#include "support/map_builder.h"

using ro::formats::GndMap;
using ro::formats::RswScene;
using ro::render::BuildWaterDepthMap;
using ro::render::kFlatGroundSubdivisions;
using ro::render::kWaterDepthRange;
using ro::render::kWaterDepthSpacing;
using ro::render::kWaterDepthSubdivisions;
using ro::render::kWorldUnitsPerCube;
using ro::render::WaterCoverOf;
using ro::render::WaterDepthImage;
using ro::render::WaterDepthMap;
using ro::test_support::BuildGnd;
using ro::test_support::BuildRsw;
using ro::test_support::GndBuildOptions;
using ro::test_support::GndCubeSpec;
using ro::test_support::RswBuildOptions;

namespace {

constexpr std::int32_t kSide = 6;
constexpr float kLevel = 5.0F;
constexpr float kDry = -20.0F;

// Une carte sèche, sauf un bassin de deux cubes sur deux au milieu : ses coins
// descendent de plus en plus vers la droite.
GndBuildOptions PondGround() {
  GndBuildOptions options;
  options.major = 1;
  options.minor = 7;
  options.width = kSide;
  options.height = kSide;
  options.tile_count = 1;
  options.cubes.assign(static_cast<std::size_t>(kSide) * kSide,
                       GndCubeSpec{{kDry, kDry, kDry, kDry}, 0, -1, -1});
  for (std::int32_t y = 2; y <= 3; ++y) {
    for (std::int32_t x = 2; x <= 3; ++x) {
      const auto left = static_cast<float>(10 * x);
      const float right = left + 10.0F;
      options.cubes[static_cast<std::size_t>(y * kSide + x)] =
          GndCubeSpec{{left, right, left, right}, 0, -1, -1};
    }
  }
  return options;
}

WaterDepthMap MapOf(const GndBuildOptions& ground, std::int32_t margin_cubes) {
  auto gnd = GndMap::Parse(BuildGnd(ground));
  REQUIRE(gnd.has_value());
  RswBuildOptions scene;
  scene.water_level = kLevel;
  scene.water_type = 3;
  scene.wave_height = 1.0F;
  auto rsw = RswScene::Parse(BuildRsw(scene));
  REQUIRE(rsw.has_value());
  return BuildWaterDepthMap(*gnd, WaterCoverOf(*gnd, *rsw), {}, kFlatGroundSubdivisions,
                            margin_cubes);
}

}  // namespace

TEST_CASE("Profondeur : la grille couvre l'eau et sa marge, pas toute la carte",
          "[render][water][depth]") {
  const WaterDepthMap map = MapOf(PondGround(), 1);
  // Le bassin occupe les cubes 2 et 3 ; une marge d'un cube va de 1 à 4.
  CHECK(map.first_column == 1 * kWaterDepthSubdivisions);
  CHECK(map.first_row == 1 * kWaterDepthSubdivisions);
  CHECK(map.columns == 4 * kWaterDepthSubdivisions + 1);
  CHECK(map.rows == 4 * kWaterDepthSubdivisions + 1);
  CHECK(std::isnan(map.At(0, 0)));
}

TEST_CASE("Profondeur : un point de la grille porte le sol sous la nappe",
          "[render][water][depth]") {
  const WaterDepthMap map = MapOf(PondGround(), 1);
  // Le coin proche-gauche du cube (3, 2) est à 30 : 25 sous la nappe.
  CHECK(map.At(3 * kWaterDepthSubdivisions, 2 * kWaterDepthSubdivisions) ==
        Catch::Approx(30.0F - kLevel));
  // Au milieu de sa rangée proche, le sol plat est à mi-chemin de 30 et 40.
  CHECK(map.At(3 * kWaterDepthSubdivisions + 2, 2 * kWaterDepthSubdivisions) ==
        Catch::Approx(35.0F - kLevel));
  // La terre ferme est NÉGATIVE.
  CHECK(map.At(1 * kWaterDepthSubdivisions, 1 * kWaterDepthSubdivisions) ==
        Catch::Approx(kDry - kLevel));
}

TEST_CASE("Profondeur : la rangée se retrouve depuis la coordonnée Z du monde",
          "[render][water][depth]") {
  // 🔴 LE SENS DE L'AXE Z, que le shader refait pour lire la grille : les
  // rangées descendent en Z. Le bord proche du cube de rangée y est à
  // `hauteur·c − y·c + c`, et doit tomber sur la rangée de points y·N.
  const WaterDepthMap map = MapOf(PondGround(), 1);
  const float depth = static_cast<float>(kSide) * kWorldUnitsPerCube;
  for (std::int32_t y = 0; y < kSide; ++y) {
    const float z_front = depth - static_cast<float>(y) * kWorldUnitsPerCube + kWorldUnitsPerCube;
    CHECK((map.row_zero_z - z_front) / kWaterDepthSpacing ==
          Catch::Approx(static_cast<float>(y * kWaterDepthSubdivisions)));
  }
}

TEST_CASE("Profondeur : l'image se prémultiplie par la mesure", "[render][water][depth]") {
  WaterDepthMap map;
  map.columns = 4;
  map.rows = 1;
  map.depth = {std::numeric_limits<float>::quiet_NaN(), -3.0F, kWaterDepthRange / 2.0F,
               kWaterDepthRange * 2.0F};
  const ro::formats::Image image = WaterDepthImage(map);
  REQUIRE(image.width == 4);
  REQUIRE(image.height == 1);
  const auto red = [&image](std::size_t texel) { return image.pixels[texel * 4]; };
  const auto green = [&image](std::size_t texel) { return image.pixels[texel * 4 + 1]; };
  // Un trou : rien de mesuré, et rien à diviser.
  CHECK(red(0) == 0);
  CHECK(green(0) == 0);
  // La terre ferme : mesurée, d'une profondeur nulle.
  CHECK(red(1) == 0);
  CHECK(green(1) == 255);
  // À mi-portée, et bornée au-delà.
  CHECK(red(2) == 128);
  CHECK(red(3) == 255);
  CHECK(green(3) == 255);
}
