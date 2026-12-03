#include "ro/render/shore_foam.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ro/formats/gnd.h"
#include "ro/formats/rsw.h"
#include "ro/render/terrain_mesh.h"
#include "ro/render/terrain_relief.h"
#include "ro/render/water_plane.h"

#include "support/map_builder.h"

using ro::formats::GndMap;
using ro::formats::RswScene;
using ro::render::BuildShoreFoam;
using ro::render::kFlatGroundSubdivisions;
using ro::render::kRoundedGroundSubdivisions;
using ro::render::kWorldUnitsPerCube;
using ro::render::ShoreFoam;
using ro::render::ShoreFoamCycleAt;
using ro::render::ShoreFoamVertex;
using ro::render::WaterCoverOf;
using ro::test_support::BuildGnd;
using ro::test_support::BuildRsw;
using ro::test_support::GndBuildOptions;
using ro::test_support::GndCubeSpec;
using ro::test_support::RswBuildOptions;

namespace {

constexpr std::int32_t kWidth = 4;
constexpr std::int32_t kHeight = 2;
// Le niveau de la nappe, en unités du FICHIER : un sol plus bas porte un
// nombre plus grand.
constexpr float kLevel = 5.0F;
constexpr float kWaveHeight = 1.0F;

// UNE PLAGE QUI MONTE VERS LA DROITE, d'un bout à l'autre de chaque rangée :
// la hauteur du fichier au bord gauche de chaque colonne de cubes, puis au
// bord droit du dernier.
//
// - le cube 0 est un fond plat et profond, loin de tout rivage ;
// - le cube 1 est le talus sous l'eau, qui remonte vers la surface ;
// - le cube 2 traverse la surface : c'est là qu'est le rivage ;
// - le cube 3 est hors de l'eau, à aucun instant atteint.
constexpr std::array<float, kWidth + 1> kBeach = {40.0F, 40.0F, 8.0F, 2.0F, -10.0F};

GndBuildOptions BeachGround() {
  GndBuildOptions options;
  options.major = 1;
  options.minor = 7;
  options.width = kWidth;
  options.height = kHeight;
  options.tile_count = 1;
  for (std::int32_t y = 0; y < kHeight; ++y) {
    for (std::int32_t x = 0; x < kWidth; ++x) {
      const float left = kBeach[static_cast<std::size_t>(x)];
      const float right = kBeach[static_cast<std::size_t>(x) + 1];
      // Proche-gauche, proche-droit, fond-gauche, fond-droit.
      options.cubes.push_back(GndCubeSpec{{left, right, left, right}, 0, -1, -1});
    }
  }
  return options;
}

RswBuildOptions BeachScene() {
  RswBuildOptions options;
  options.water_level = kLevel;
  options.water_type = 3;
  options.wave_height = kWaveHeight;
  options.wave_speed = 2.0F;
  options.wave_pitch = 50.0F;
  options.texture_cycling = 3;
  return options;
}

ShoreFoam FoamOf(const GndBuildOptions& ground, std::int32_t subdivisions) {
  auto gnd = GndMap::Parse(BuildGnd(ground));
  REQUIRE(gnd.has_value());
  auto rsw = RswScene::Parse(BuildRsw(BeachScene()));
  REQUIRE(rsw.has_value());
  return BuildShoreFoam(*gnd, WaterCoverOf(*gnd, *rsw), {}, subdivisions);
}

// Les sommets d'écume posés sur la colonne de cubes `x`.
std::vector<ShoreFoamVertex> OnColumn(const ShoreFoam& foam, std::int32_t x) {
  const float left = static_cast<float>(x) * kWorldUnitsPerCube;
  std::vector<ShoreFoamVertex> found;
  // Un sommet sur l'arête commune appartient aux deux voisins par sa position :
  // c'est donc par le centre du cube, et non par l'arête, qu'on le range.
  for (const ShoreFoamVertex& vertex : foam.vertices) {
    const float cube_left = vertex.position[0] - vertex.cube_uv[0] * kWorldUnitsPerCube;
    if (std::abs(cube_left - left) < 0.01F) {
      found.push_back(vertex);
    }
  }
  return found;
}

}  // namespace

TEST_CASE("Écume : seul le cube que le rivage touche en reçoit", "[render][water][foam]") {
  const ShoreFoam foam = FoamOf(BeachGround(), kFlatGroundSubdivisions);

  // Le fond plat et profond : à trente-cinq unités sous la surface, aucune
  // écume ne l'atteint.
  CHECK(OnColumn(foam, 0).empty());
  // Le talus qui remonte : sa crête est à trois unités de la surface, sur une
  // pente raide, donc à portée.
  CHECK_FALSE(OnColumn(foam, 1).empty());
  // Le rivage lui-même.
  CHECK_FALSE(OnColumn(foam, 2).empty());
  // Le sol émergé n'a pas d'eau, donc pas d'écume.
  CHECK(OnColumn(foam, 3).empty());
}

TEST_CASE("Écume : une carte sans eau n'en a pas", "[render][water][foam]") {
  auto gnd = GndMap::Parse(BuildGnd(BeachGround()));
  REQUIRE(gnd.has_value());
  RswBuildOptions dry = BeachScene();
  // La section d'eau du RSW a déménagé en 2.6, et ce GND est trop ancien pour
  // en porter une.
  dry.major = 2;
  dry.minor = 6;
  auto rsw = RswScene::Parse(BuildRsw(dry));
  REQUIRE(rsw.has_value());

  const ShoreFoam foam = BuildShoreFoam(*gnd, WaterCoverOf(*gnd, *rsw), {}, 1);
  CHECK(foam.empty());
  CHECK(foam.zones.empty());
}

TEST_CASE("Écume : la profondeur part du niveau de la nappe, dans le sens du fichier",
          "[render][water][foam]") {
  // 🔴 LE SIGNE. Un sol sous l'eau a une profondeur POSITIVE : le shader jette
  // tout ce qui est négatif. À l'envers, l'écume moussait sur la terre ferme,
  // derrière le terrain, et l'eau restait nue.
  const ShoreFoam foam = FoamOf(BeachGround(), kFlatGroundSubdivisions);
  const std::vector<ShoreFoamVertex> shore = OnColumn(foam, 2);
  REQUIRE_FALSE(shore.empty());
  for (const ShoreFoamVertex& vertex : shore) {
    const float expected = std::lerp(kBeach[2], kBeach[3], vertex.cube_uv[0]) - kLevel;
    CHECK(vertex.ground_depth == Catch::Approx(expected).margin(1e-4));
    // Et la position, à la nappe au repos.
    CHECK(vertex.position[1] == Catch::Approx(-kLevel));
  }
}

TEST_CASE("Écume : la distance au rivage se mesure à l'horizontale, signée",
          "[render][water][foam]") {
  // Le fond du cube 2 passe de 8 à 2 : il croise le niveau 5 en son MILIEU.
  // La ligne d'eau est donc droite, à mi-cube, et la distance d'un sommet est
  // son écart à elle — positive côté eau, négative côté terre.
  const ShoreFoam foam = FoamOf(BeachGround(), kFlatGroundSubdivisions);
  const std::vector<ShoreFoamVertex> shore = OnColumn(foam, 2);
  REQUIRE_FALSE(shore.empty());
  constexpr float kShoreAcross = 0.5F;
  for (const ShoreFoamVertex& vertex : shore) {
    const float expected = (kShoreAcross - vertex.cube_uv[0]) * kWorldUnitsPerCube;
    CHECK(vertex.shore_distance == Catch::Approx(expected).margin(1e-3));
    if (vertex.cube_uv[0] != kShoreAcross) {
      // Six unités de fond par cube, dites par unité du monde.
      CHECK(vertex.shore_slope == Catch::Approx(6.0F / kWorldUnitsPerCube));
    }
  }
}

TEST_CASE("Écume : deux cubes voisins lisent la même rive sur leur arête commune",
          "[render][water][foam]") {
  // 🔴 LA CONTINUITÉ. Une distance tirée de la pente locale sautait à chaque
  // arête de triangle, et les rouleaux se cassaient en marches droites d'un
  // cube à l'autre. Sur un fond vrillé et arrondi, chaque position partagée
  // doit porter la même distance et la même pente, à la décimale près.
  GndBuildOptions ground = BeachGround();
  ground.cubes[1] = GndCubeSpec{{30.0F, 9.0F, 14.0F, 6.0F}, 0, -1, -1};
  ground.cubes[2] = GndCubeSpec{{9.0F, 1.0F, 6.0F, 3.0F}, 0, -1, -1};
  ground.cubes[kWidth + 1] = GndCubeSpec{{40.0F, 7.0F, 30.0F, 9.0F}, 0, -1, -1};
  ground.cubes[kWidth + 2] = GndCubeSpec{{7.0F, 0.0F, 9.0F, 1.0F}, 0, -1, -1};
  for (const std::int32_t subdivisions : {kFlatGroundSubdivisions, kRoundedGroundSubdivisions}) {
    const ShoreFoam foam = FoamOf(ground, subdivisions);
    std::size_t shared = 0;
    for (const ShoreFoamVertex& a : foam.vertices) {
      for (const ShoreFoamVertex& b : foam.vertices) {
        const bool same_place = std::abs(a.position[0] - b.position[0]) < 0.01F &&
                                std::abs(a.position[2] - b.position[2]) < 0.01F;
        const bool other_cube = a.wave_step != b.wave_step;
        if (same_place && other_cube) {
          ++shared;
          CHECK(a.shore_distance == b.shore_distance);
          CHECK(a.shore_slope == b.shore_slope);
        }
      }
    }
    // L'essai ne passe pas sur un maillage sans arête commune.
    CHECK(shared > 0);
  }
}

TEST_CASE("Écume : le sol plat se lit sur les triangles du terrain, pas en bilinéaire",
          "[render][water][foam]") {
  // Un cube VRILLÉ : deux coins opposés hauts, deux bas. Au centre, la
  // diagonale du terrain (fond-gauche, proche-droit) passe par les deux coins
  // bas, et le sol y est au plus bas ; une lecture bilinéaire le mettrait à
  // mi-hauteur, et l'écume y mousserait à côté de la ligne d'eau.
  GndBuildOptions ground = BeachGround();
  constexpr float kHigh = 0.0F;
  constexpr float kLow = 10.0F;
  ground.cubes[2] = GndCubeSpec{{kHigh, kLow, kLow, kHigh}, 0, -1, -1};
  const ShoreFoam foam = FoamOf(ground, kFlatGroundSubdivisions);

  // La rangée 0 est la plus LOIN en Z : l'axe du monde remonte les rangées, et
  // son bord du fond est à toute la profondeur de la carte.
  const float row_zero_back = static_cast<float>(kHeight) * kWorldUnitsPerCube;
  bool centre_seen = false;
  for (const ShoreFoamVertex& vertex : foam.vertices) {
    const bool on_cube = std::abs(vertex.position[0] - vertex.cube_uv[0] * kWorldUnitsPerCube -
                                  2.0F * kWorldUnitsPerCube) < 0.01F &&
                         vertex.position[2] > row_zero_back;
    const bool centre = vertex.cube_uv[0] == 0.5F && vertex.cube_uv[1] == 0.5F;
    if (on_cube && centre) {
      centre_seen = true;
      CHECK(vertex.ground_depth == Catch::Approx(kLow - kLevel));
    }
  }
  CHECK(centre_seen);
}

TEST_CASE("Écume : le sol arrondi passe encore par les coins du fichier", "[render][water][foam]") {
  const ShoreFoam foam = FoamOf(BeachGround(), kRoundedGroundSubdivisions);
  const std::vector<ShoreFoamVertex> shore = OnColumn(foam, 2);
  REQUIRE_FALSE(shore.empty());
  for (const ShoreFoamVertex& vertex : shore) {
    if (vertex.cube_uv[0] == 0.0F) {
      CHECK(vertex.ground_depth == Catch::Approx(kBeach[2] - kLevel));
    } else if (vertex.cube_uv[0] == 1.0F) {
      CHECK(vertex.ground_depth == Catch::Approx(kBeach[3] - kLevel));
    }
  }
}

TEST_CASE("Écume : chaque sous-triangle tombe dans un seul triangle de la nappe",
          "[render][water][foam]") {
  // 🔴 LA DIAGONALE. La nappe coupe son cube du proche-gauche au fond-droit, et
  // la houle est linéaire de part et d'autre. Un sous-triangle qui
  // chevaucherait cette coupe interpolerait une houle que l'eau n'a pas, et
  // l'écume flotterait au-dessus d'elle ou passerait dessous.
  const ShoreFoam foam = FoamOf(BeachGround(), kFlatGroundSubdivisions);
  REQUIRE(foam.vertices.size() % 3 == 0);
  for (std::size_t base = 0; base < foam.vertices.size(); base += 3) {
    bool above = false;
    bool below = false;
    for (std::size_t corner = 0; corner < 3; ++corner) {
      const auto& uv = foam.vertices[base + corner].cube_uv;
      above = above || uv[1] > uv[0];
      below = below || uv[1] < uv[0];
    }
    CHECK_FALSE((above && below));
  }
}

TEST_CASE("Écume : le cycle des rouleaux reste dans [0, 1) et boucle", "[render][water][foam]") {
  CHECK(ShoreFoamCycleAt(0) == 0.0F);
  for (const std::uint32_t elapsed_ms : {1U, ro::render::kShoreFoamCycleMs - 1,
                                         ro::render::kShoreFoamCycleMs, 123456789U, 0xFFFFFFFFU}) {
    const float cycle = ShoreFoamCycleAt(elapsed_ms);
    CHECK(cycle >= 0.0F);
    CHECK(cycle < 1.0F);
  }
  CHECK(ShoreFoamCycleAt(ro::render::kShoreFoamCycleMs) == ShoreFoamCycleAt(0));
}
