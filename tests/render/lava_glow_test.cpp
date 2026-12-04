#include "ro/render/lava_glow.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include "ro/formats/gnd.h"
#include "ro/formats/image.h"
#include "ro/formats/rsw.h"
#include "ro/render/terrain_mesh.h"
#include "ro/render/water_plane.h"

#include "support/map_builder.h"

namespace {

using ro::formats::GndMap;
using ro::formats::GndWaterZone;
using ro::formats::Image;
using ro::formats::RswScene;
using ro::render::BuildLavaGlowMap;
using ro::render::BuildWaterPlane;
using ro::render::kWorldUnitsPerCube;
using ro::render::LavaGlow;
using ro::render::LavaGlowBoxOf;
using ro::render::LavaGlowGlsl;
using ro::render::LavaGlowImage;
using ro::render::LavaGlowMap;
using ro::render::LavaGlowOf;
using ro::render::LavaGlowOfImage;
using ro::render::LavaHeatOf;
using ro::render::LavaLightColorAt;
using ro::render::LavaLightingAt;
using ro::render::LavaPulseAt;
using ro::render::LavaSelfLightAt;
using ro::render::WaterAnimation;
using ro::render::WaterCover;
using ro::render::WaterCoverOf;
using ro::render::WaterCube;
using ro::render::WaterPlane;
using ro::render::WaterVertex;
using ro::test_support::BuildGnd;
using ro::test_support::BuildRsw;
using ro::test_support::GndBuildOptions;
using ro::test_support::GndCubeSpec;
using ro::test_support::RswBuildOptions;
namespace lava_glow = ro::render::lava_glow;

using Rgb = std::array<std::uint8_t, 3>;

constexpr std::int32_t kLavaType = 4;
constexpr std::int32_t kCrustType = 6;
constexpr std::int32_t kWaterType = 3;
// Le niveau de la nappe, en unités du FICHIER : un sol plus bas porte un
// nombre plus grand.
constexpr float kLevel = 5.0F;
constexpr float kBed = 30.0F;
constexpr float kDry = -20.0F;
constexpr std::int32_t kN = lava_glow::kSubdivisions;
constexpr float kSpacing = lava_glow::kSpacingWorld;

// Une lave vive, dont chaque texel est chaud à plein, et une eau bleue.
constexpr Rgb kBrightLava = {255, 64, 0};
constexpr Rgb kBlueWater = {40, 110, 200};
constexpr Rgb kBlack = {0, 0, 0};
const glm::vec3 kWhiteLight(1.0F);

glm::vec3 ColorOf(const Rgb& rgb) { return glm::vec3(rgb[0], rgb[1], rgb[2]) / 255.0F; }

// Une image d'une rangée, un texel par couleur.
Image ImageOf(std::span<const Rgb> texels) {
  Image image;
  image.width = static_cast<std::int32_t>(texels.size());
  image.height = 1;
  for (const Rgb& texel : texels) {
    image.pixels.insert(image.pixels.end(), {texel[0], texel[1], texel[2], 255});
  }
  return image;
}

Image ImageOf(std::initializer_list<Rgb> texels) {
  return ImageOf(std::span<const Rgb>(texels.begin(), texels.size()));
}

// `hot` texels de lave vive parmi `total`, le reste de la couleur `rest`.
Image Mixed(std::size_t hot, std::size_t total, const Rgb& rest) {
  std::vector<Rgb> texels(total, rest);
  std::fill_n(texels.begin(), hot, kBrightLava);
  return ImageOf(texels);
}

WaterAnimation AnimationOf(std::int32_t type, Image image) {
  WaterAnimation animation;
  animation.type = type;
  animation.frames.push_back(std::move(image));
  return animation;
}

// Les animations des trois nappes des essais : la lave vive, la lave croûtée
// — un texel chaud sur quatre — et l'eau.
std::vector<WaterAnimation> Animations() {
  return {AnimationOf(kLavaType, ImageOf({kBrightLava})),
          AnimationOf(kCrustType, Mixed(1, 4, kBlack)),
          AnimationOf(kWaterType, ImageOf({kBlueWater}))};
}

// Un rectangle de cubes, bornes comprises, et les hauteurs de ses quatre coins.
struct Basin {
  std::int32_t low_x = 0;
  std::int32_t low_y = 0;
  std::int32_t high_x = 0;
  std::int32_t high_y = 0;
  std::array<float, 4> corners = {kBed, kBed, kBed, kBed};
};

// Une carte sèche, sauf ses bassins.
GndMap GroundOf(std::int32_t width, std::int32_t height, std::span<const Basin> basins) {
  GndBuildOptions options;
  options.major = 1;
  options.minor = 7;
  options.width = width;
  options.height = height;
  options.tile_count = 1;
  options.cubes.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height),
                       GndCubeSpec{{kDry, kDry, kDry, kDry}, 0, -1, -1});
  for (const Basin& basin : basins) {
    for (std::int32_t y = basin.low_y; y <= basin.high_y; ++y) {
      for (std::int32_t x = basin.low_x; x <= basin.high_x; ++x) {
        options.cubes[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                      static_cast<std::size_t>(x)] = GndCubeSpec{basin.corners, 0, -1, -1};
      }
    }
  }
  auto gnd = GndMap::Parse(BuildGnd(options));
  REQUIRE(gnd.has_value());
  return std::move(*gnd);
}

GndMap GroundOf(std::int32_t width, std::int32_t height, std::initializer_list<Basin> basins) {
  return GroundOf(width, height, std::span<const Basin>(basins.begin(), basins.size()));
}

// La scène dont l'unique nappe est du type `type`.
RswScene SceneOf(std::int32_t type) {
  RswBuildOptions options;
  options.water_level = kLevel;
  options.water_type = type;
  options.wave_height = 1.0F;
  auto rsw = RswScene::Parse(BuildRsw(options));
  REQUIRE(rsw.has_value());
  return std::move(*rsw);
}

LavaGlowMap MapOf(const GndMap& gnd, std::int32_t type) {
  const std::vector<WaterAnimation> animations = Animations();
  return BuildLavaGlowMap(gnd, WaterCoverOf(gnd, SceneOf(type)), animations);
}

// La portée, en points de grille — au point le plus proche — puis en cubes
// entiers, arrondie au cube au-dessus : les bassins des essais se mesurent en
// portées, et suivent donc un réglage de `kReachWorld`.
constexpr float kNearest = 0.5F;
constexpr std::int32_t kReachPoints =
    static_cast<std::int32_t>(lava_glow::kReachWorld / kSpacing + kNearest);
constexpr std::int32_t kReachCubes = (kReachPoints + kN - 1) / kN;

float ShareAt(const LavaGlowMap& map, std::int32_t i, std::int32_t j) {
  return map.share[map.IndexOf(i, j)];
}

double Sum(const std::vector<float>& field) {
  return std::accumulate(field.begin(), field.end(), 0.0);
}

// La valeur de `const float <name> = …;` dans un texte GLSL.
float GlslFloat(const std::string& glsl, std::string_view name) {
  const std::string declaration = "const float " + std::string(name) + " = ";
  const std::size_t at = glsl.find(declaration);
  REQUIRE(at != std::string::npos);
  return std::strtof(glsl.c_str() + at + declaration.size(), nullptr);
}

// UN GRAND BASSIN CARRÉ au milieu d'une carte : large de deux portées, à deux
// portées de chaque bord. Son centre ne voit que de la lave.
constexpr std::int32_t kWideLow = 2 * kReachCubes;
constexpr std::int32_t kWideHigh = kWideLow + 2 * kReachCubes - 1;
constexpr std::int32_t kWideSide = kWideHigh + 1 + kWideLow;
constexpr std::int32_t kWideCenterPoint = (kWideLow + kWideHigh + 1) * kN / 2;
constexpr std::int32_t kWidePointsAcross = (kWideHigh - kWideLow + 1) * kN + 1;

GndMap WideGround() {
  return GroundOf(kWideSide, kWideSide, {Basin{kWideLow, kWideLow, kWideHigh, kWideHigh}});
}

// UN CUBE SEUL au milieu d'une carte sèche, par les hauteurs de ses quatre
// coins : `kUnder` passe sous la nappe, `kOver` reste au-dessus.
constexpr std::int32_t kLoneSide = 41;
constexpr std::int32_t kLoneCube = 20;
constexpr std::int32_t kLonePoint = kLoneCube * kN;
constexpr float kUnder = 10.0F;
constexpr float kOver = -10.0F;

GndMap LoneCubeGround(const std::array<float, 4>& corners) {
  return GroundOf(kLoneSide, kLoneSide,
                  {Basin{kLoneCube, kLoneCube, kLoneCube, kLoneCube, corners}});
}

}  // namespace

TEST_CASE("Lave : un texel est chaud par son rouge vif qui domine son bleu",
          "[render][water][lava]") {
  CHECK(LavaHeatOf(ColorOf(kBrightLava)) == Catch::Approx(1.0F));
  // Les deux laves du jeu, à leur couleur moyenne.
  CHECK(LavaHeatOf(glm::vec3(0.92F, 0.20F, 0.13F)) == Catch::Approx(1.0F));
  CHECK(LavaHeatOf(ColorOf(kBlueWater)) == 0.0F);
  // Un rouge sombre n'est pas vif.
  CHECK(LavaHeatOf(glm::vec3(0.45F, 0.0F, 0.0F)) == 0.0F);
  // Un blanc, un rose et un violet vifs ne dominent pas leur bleu.
  CHECK(LavaHeatOf(glm::vec3(1.0F)) == 0.0F);
  CHECK(LavaHeatOf(glm::vec3(1.0F, 0.5F, 0.8F)) == 0.0F);
  CHECK(LavaHeatOf(glm::vec3(0.9F, 0.1F, 0.9F)) == 0.0F);
  // Entre plancher et plein, la chaleur monte avec le rouge, puis avec l'écart.
  const float half_red = LavaHeatOf(glm::vec3(0.65F, 0.0F, 0.0F));
  CHECK(half_red == Catch::Approx(0.5F));
  CHECK(LavaHeatOf(glm::vec3(0.72F, 0.0F, 0.0F)) > half_red);
  CHECK(LavaHeatOf(glm::vec3(0.65F, 0.0F, 0.3F)) < half_red);
}

TEST_CASE("Lave : le nuanceur reçoit les constantes du témoin", "[render][water][lava]") {
  const std::string glsl = LavaGlowGlsl();
  CHECK(glsl.find("float LavaHeat(vec3 color)") != std::string::npos);
  CHECK(GlslFloat(glsl, "kHotRedFloor") == lava_glow::kHotRedFloor);
  CHECK(GlslFloat(glsl, "kHotRedFull") == lava_glow::kHotRedFull);
  CHECK(GlslFloat(glsl, "kHotSpreadFloor") == lava_glow::kHotSpreadFloor);
  CHECK(GlslFloat(glsl, "kHotSpreadFull") == lava_glow::kHotSpreadFull);
  CHECK(GlslFloat(glsl, "kLavaEmission") == lava_glow::kEmission);
  CHECK(GlslFloat(glsl, "kLavaHaloShare") == lava_glow::kHaloShare);
}

TEST_CASE("Lave : une image luit de la couleur de ses texels chauds", "[render][water][lava]") {
  const LavaGlow bright = LavaGlowOfImage(ImageOf({kBrightLava}));
  CHECK(bright.lava());
  CHECK(bright.heat == Catch::Approx(1.0F));
  CHECK(bright.color.r == Catch::Approx(ColorOf(kBrightLava).r));
  CHECK(bright.color.g == Catch::Approx(ColorOf(kBrightLava).g));
  CHECK(bright.color.b == Catch::Approx(ColorOf(kBrightLava).b));

  // La croûte noire ne pèse rien dans la couleur : seules les fissures luisent.
  const LavaGlow crust = LavaGlowOfImage(Mixed(1, 4, kBlack));
  CHECK(crust.lava());
  CHECK(crust.heat == Catch::Approx(0.25F));
  CHECK(crust.color.r == Catch::Approx(ColorOf(kBrightLava).r));
  CHECK(crust.color.g == Catch::Approx(ColorOf(kBrightLava).g));
}

TEST_CASE("Lave : sous le plancher de chaleur, une nappe reste une eau", "[render][water][lava]") {
  CHECK_FALSE(LavaGlowOfImage(ImageOf({kBlueWater})).lava());
  CHECK_FALSE(LavaGlowOfImage(Image()).lava());
  // Un texel chaud sur cent : un reflet, pas une coulée.
  constexpr std::size_t kTexels = 100;
  const LavaGlow speck = LavaGlowOfImage(Mixed(1, kTexels, kBlueWater));
  CHECK_FALSE(speck.lava());
  CHECK(speck.heat == 0.0F);
  CHECK(LavaGlowOfImage(Mixed(3, kTexels, kBlueWater)).lava());
  // Une animation sans image n'est pas de la lave, et la lueur d'une animation
  // est celle de sa première image.
  CHECK_FALSE(LavaGlowOf(WaterAnimation()).lava());
  WaterAnimation animation = AnimationOf(kLavaType, ImageOf({kBrightLava}));
  animation.frames.push_back(ImageOf({kBlueWater}));
  CHECK(LavaGlowOf(animation).heat == Catch::Approx(1.0F));
}

TEST_CASE("Lave : une carte sans lave n'a pas de grille", "[render][water][lava]") {
  const GndMap gnd = WideGround();
  CHECK(MapOf(gnd, kWaterType).empty());
  // Un type sans animation ne luit pas non plus.
  constexpr std::int32_t kUnknownType = 11;
  CHECK(MapOf(gnd, kUnknownType).empty());
  CHECK_FALSE(MapOf(gnd, kLavaType).empty());
  CHECK(LavaLightingAt(LavaGlowMap(), kWhiteLight, glm::vec3(0.0F)) == glm::vec3(0.0F));
}

TEST_CASE("Lave : la grille déborde de la lave de toute la portée, et ses bords sont éteints",
          "[render][water][lava]") {
  const LavaGlowMap map = MapOf(WideGround(), kLavaType);
  const std::int32_t reach = kReachPoints;
  CHECK(map.first_column == kWideLow * kN - reach - 1);
  CHECK(map.first_row == kWideLow * kN - reach - 1);
  CHECK(map.columns == kWidePointsAcross + 2 * (reach + 1));
  CHECK(map.rows == kWidePointsAcross + 2 * (reach + 1));
  REQUIRE(map.share.size() ==
          static_cast<std::size_t>(map.columns) * static_cast<std::size_t>(map.rows));
  REQUIRE(map.level.size() == map.share.size());
  const std::int32_t last_column = map.first_column + map.columns - 1;
  const std::int32_t last_row = map.first_row + map.rows - 1;
  float border = 0.0F;
  for (std::int32_t i = map.first_column; i <= last_column; ++i) {
    border = std::max({border, ShareAt(map, i, map.first_row), ShareAt(map, i, last_row)});
  }
  for (std::int32_t j = map.first_row; j <= last_row; ++j) {
    border = std::max({border, ShareAt(map, map.first_column, j), ShareAt(map, last_column, j)});
  }
  CHECK(border == 0.0F);
  // À la portée exacte du bord de la lave, il reste une lueur ; un point plus
  // loin, plus rien.
  const std::int32_t edge = kWideLow * kN;
  CHECK(ShareAt(map, edge - reach, kWideCenterPoint) > 0.0F);
  CHECK(ShareAt(map, edge - reach - 1, kWideCenterPoint) == 0.0F);
}

TEST_CASE("Lave : au cœur d'une vaste coulée toute sa chaleur, la moitié à sa rive",
          "[render][water][lava]") {
  const LavaGlowMap map = MapOf(WideGround(), kLavaType);
  CHECK(ShareAt(map, kWideCenterPoint, kWideCenterPoint) == Catch::Approx(1.0F));
  // Au milieu d'une rive droite, la moitié de l'horizon est de la lave : un peu
  // plus de la moitié, le point lui-même étant sous elle.
  const float bank = ShareAt(map, kWideLow * kN, kWideCenterPoint);
  CHECK(bank > 0.5F);
  CHECK(bank < 0.6F);
  // La lueur décroît en s'éloignant de la rive, des deux côtés.
  const std::int32_t edge = kWideLow * kN;
  for (std::int32_t step = 1; step <= kReachPoints; ++step) {
    CHECK(ShareAt(map, edge - step, kWideCenterPoint) <
          ShareAt(map, edge - step + 1, kWideCenterPoint));
  }
  CHECK(map.color.r == Catch::Approx(ColorOf(kBrightLava).r));
  CHECK(map.color.g == Catch::Approx(ColorOf(kBrightLava).g));
}

TEST_CASE("Lave : la cloche répand la chaleur sans en créer ni en perdre",
          "[render][water][lava]") {
  // Chaque point sous la lave sème sa chaleur, et la grille en garde la somme :
  // un bassin plat sème tous ses points.
  const LavaGlowMap wide = MapOf(WideGround(), kLavaType);
  CHECK(Sum(wide.share) == Catch::Approx(static_cast<double>(kWidePointsAcross) *
                                         static_cast<double>(kWidePointsAcross)));
  // Collée au coin de la carte, la grille en sort et ne perd rien non plus.
  constexpr std::int32_t kCornerHigh = 2;
  const LavaGlowMap corner =
      MapOf(GroundOf(kWideSide, kWideSide, {Basin{0, 0, kCornerHigh, kCornerHigh}}), kLavaType);
  CHECK(corner.first_column == -(kReachPoints + 1));
  CHECK(corner.first_row == -(kReachPoints + 1));
  const double corner_points = (kCornerHigh + 1) * kN + 1;
  CHECK(Sum(corner.share) == Catch::Approx(corner_points * corner_points));
  // Une lave croûtée sème le quart de la chaleur d'une lave vive.
  const LavaGlowMap crust = MapOf(WideGround(), kCrustType);
  CHECK(Sum(crust.share) == Catch::Approx(Sum(wide.share) / 4.0));
  CHECK(ShareAt(crust, kWideCenterPoint, kWideCenterPoint) == Catch::Approx(0.25F));
}

TEST_CASE("Lave : seul un point dont le sol passe sous la nappe est sous la lave",
          "[render][water][lava]") {
  // UNE BERGE dans un seul cube : son bord gauche est sous la nappe, son milieu
  // affleure au-dessus, son bord droit est au sec. Trois points sur neuf sèment.
  const LavaGlowMap map = MapOf(LoneCubeGround({kUnder, kOver, kUnder, kOver}), kLavaType);
  REQUIRE_FALSE(map.empty());
  CHECK(Sum(map.share) == Catch::Approx(3.0));
  // La nappe recouvre ces trois points, et eux seuls.
  REQUIRE(map.covered.size() == map.share.size());
  CHECK(Sum(map.covered) == 3.0);
  CHECK(map.covered[map.IndexOf(kLonePoint, kLonePoint + 1)] == 1.0F);
  CHECK(map.covered[map.IndexOf(kLonePoint + 1, kLonePoint + 1)] == 0.0F);
  CHECK(ShareAt(map, kLonePoint, kLonePoint + 1) > ShareAt(map, kLonePoint + kN, kLonePoint + 1));

  // UNE LAVE QUE SEULE SA HOULE FAIT DÉBORDER : le cube est sous la crête de la
  // vague, au-dessus de la nappe au repos. Rien n'y luit.
  constexpr float kBetween = kLevel - 0.5F;
  const GndMap lapped = LoneCubeGround({kBetween, kBetween, kBetween, kBetween});
  REQUIRE(WaterCoverOf(lapped, SceneOf(kLavaType)).cubes.size() == 1);
  CHECK(MapOf(lapped, kLavaType).empty());
}

TEST_CASE("Lave : un seul point chaud dessine la cloche, à son écart type",
          "[render][water][lava]") {
  // UN SEUL COIN du cube plonge sous la nappe : un seul point sème, et la
  // grille est la cloche elle-même.
  const LavaGlowMap map = MapOf(LoneCubeGround({kUnder, kOver, kOver, kOver}), kLavaType);
  REQUIRE_FALSE(map.empty());
  CHECK(Sum(map.share) == Catch::Approx(1.0));
  const std::int32_t seed = kLonePoint;
  const float peak = ShareAt(map, seed, seed);
  CHECK(peak == *std::max_element(map.share.begin(), map.share.end()));
  // À `step` points du semis, sur les deux axes et dans les deux sens, ce que
  // la cloche garde de son sommet.
  const float deviation_points = lava_glow::kReachWorld * lava_glow::kSpreadShare / kSpacing;
  for (std::int32_t step = 1; step <= kReachPoints; ++step) {
    const float away = static_cast<float>(step) / deviation_points;
    const float kept = peak * std::exp(-0.5F * away * away);
    CHECK(ShareAt(map, seed + step, seed) == Catch::Approx(kept));
    CHECK(ShareAt(map, seed - step, seed) == Catch::Approx(kept));
    CHECK(ShareAt(map, seed, seed + step) == Catch::Approx(kept));
    CHECK(ShareAt(map, seed, seed - step) == Catch::Approx(kept));
  }
  // Au-delà de la portée, plus rien.
  CHECK(ShareAt(map, seed + kReachPoints + 1, seed) == 0.0F);
  CHECK(ShareAt(map, seed, seed - kReachPoints - 1) == 0.0F);
}

TEST_CASE("Lave : la grille tombe dans le monde là où la nappe se peint", "[render][water][lava]") {
  // UN BASSIN LOIN DU CENTRE, sur les deux axes, dans une carte large de quatre
  // portées : une grille posée à l'envers éclairerait le coin opposé, que la
  // lave n'atteint pas.
  constexpr std::int32_t kSide = 4 * kReachCubes;
  constexpr std::int32_t kFarLow = kSide - 10;
  constexpr std::int32_t kFarHigh = kSide - 5;
  const GndMap gnd = GroundOf(kSide, kSide, {Basin{kFarLow, 4, kFarHigh, 9}});
  const RswScene rsw = SceneOf(kLavaType);
  const LavaGlowMap map = MapOf(gnd, kLavaType);
  REQUIRE_FALSE(map.empty());

  // Le centre de la nappe, lu dans ses propres sommets.
  const WaterPlane plane = BuildWaterPlane(gnd, rsw);
  REQUIRE_FALSE(plane.empty());
  glm::vec3 center(0.0F);
  for (const WaterVertex& vertex : plane.vertices) {
    center += glm::vec3(vertex.position[0], vertex.position[1], vertex.position[2]);
  }
  center /= static_cast<float>(plane.vertices.size());
  // L'altitude de la grille est celle de la nappe.
  CHECK(map.level_low_world == Catch::Approx(center.y));
  CHECK(map.level_span_world == 0.0F);

  const float brightest = *std::max_element(map.share.begin(), map.share.end());
  CHECK(LavaLightingAt(map, kWhiteLight, center).r == Catch::Approx(brightest).margin(0.01));
  const float world_side = static_cast<float>(kSide) * kWorldUnitsPerCube;
  const glm::vec3 across(world_side - center.x, center.y, center.z);
  // Les rangées du monde vont de un à `kSide + 1` côtés de cube.
  const glm::vec3 along(center.x, center.y, world_side + 2.0F * kWorldUnitsPerCube - center.z);
  CHECK(LavaLightingAt(map, kWhiteLight, across) == glm::vec3(0.0F));
  CHECK(LavaLightingAt(map, kWhiteLight, along) == glm::vec3(0.0F));
  // Hors de la grille, rien : son bord éteint s'y prolonge.
  CHECK(LavaLightingAt(map, kWhiteLight, glm::vec3(-5000.0F, center.y, 9000.0F)) ==
        glm::vec3(0.0F));
}

TEST_CASE("Lave : le centre de chaque texel tombe sur son point", "[render][water][lava]") {
  LavaGlowMap map;
  map.first_column = -3;
  map.first_row = 4;
  map.columns = 7;
  map.rows = 5;
  map.row_zero_z = 210.0F;
  map.share.assign(35, 0.0F);
  map.level.assign(35, 0.0F);
  const glm::vec4 box = LavaGlowBoxOf(map);
  for (std::int32_t j = map.first_row; j < map.first_row + map.rows; ++j) {
    for (std::int32_t i = map.first_column; i < map.first_column + map.columns; ++i) {
      const glm::vec2 world(static_cast<float>(i) * kSpacing,
                            map.row_zero_z - static_cast<float>(j) * kSpacing);
      const glm::vec2 uv = (world - glm::vec2(box.x, box.y)) * glm::vec2(box.z, box.w);
      CHECK(uv.x == Catch::Approx((static_cast<float>(i - map.first_column) + 0.5F) /
                                  static_cast<float>(map.columns)));
      CHECK(uv.y == Catch::Approx((static_cast<float>(j - map.first_row) + 0.5F) /
                                  static_cast<float>(map.rows)));
    }
  }
  CHECK(LavaGlowBoxOf(LavaGlowMap()) == glm::vec4(0.0F));
}

TEST_CASE("Lave : sa lumière faiblit avec la hauteur, et se perd sous sa nappe",
          "[render][water][lava]") {
  const LavaGlowMap map = MapOf(WideGround(), kLavaType);
  const glm::vec3 light(1.2F, 0.4F, 0.2F);
  const float center = static_cast<float>(kWideCenterPoint) * kSpacing;
  const float center_z = map.row_zero_z - static_cast<float>(kWideCenterPoint) * kSpacing;
  const float level = -kLevel;
  const auto lit = [&](float above) {
    return LavaLightingAt(map, light, glm::vec3(center, level + above, center_z));
  };
  // À fleur de lave, au cœur de la coulée : toute sa lumière, à sa couleur.
  CHECK(lit(0.0F).r == Catch::Approx(light.r));
  CHECK(lit(0.0F).g == Catch::Approx(light.g));
  CHECK(lit(0.0F).b == Catch::Approx(light.b));
  // À mi-hauteur, le carré de la moitié ; à sa hauteur, plus rien.
  CHECK(lit(lava_glow::kRiseWorld / 2.0F).r == Catch::Approx(light.r / 4.0F));
  CHECK(lit(lava_glow::kRiseWorld) == glm::vec3(0.0F));
  CHECK(lit(lava_glow::kRiseWorld * 3.0F) == glm::vec3(0.0F));
  // SOUS SA NAPPE, la lave est opaque à sa propre lumière : la moitié à
  // mi-profondeur, plus rien sur son lit.
  CHECK(lit(-lava_glow::kSinkWorld / 2.0F).r == Catch::Approx(light.r / 2.0F));
  CHECK(lit(-lava_glow::kSinkWorld) == glm::vec3(0.0F));
  CHECK(lit(-lava_glow::kSinkWorld * 3.0F) == glm::vec3(0.0F));

  // UN CREUX À SEC, plus bas que la lave et à deux points de sa rive : aucune
  // nappe ne le recouvre, et il reçoit toute la lueur qui arrive jusqu'à lui.
  const std::int32_t dry = kWideLow * kN - 2;
  REQUIRE(map.covered[map.IndexOf(dry, kWideCenterPoint)] == 0.0F);
  const float reaching = ShareAt(map, dry, kWideCenterPoint);
  REQUIRE(reaching > 0.0F);
  const glm::vec3 pit(static_cast<float>(dry) * kSpacing, level - kBed, center_z);
  CHECK(LavaLightingAt(map, light, pit).r == Catch::Approx(light.r * reaching));
}

TEST_CASE("Lave : deux coulées gardent chacune leur altitude et leur chaleur",
          "[render][water][lava]") {
  // DEUX BASSINS larges de deux portées, à trois portées l'un de l'autre : une
  // lave vive en bas à l'ouest, une lave croûtée en haut à l'est, et une mare
  // d'eau à mi-chemin.
  constexpr std::int32_t kMargin = 4;
  constexpr std::int32_t kAcross = 2 * kReachCubes;
  constexpr std::int32_t kGap = 3 * kReachCubes;
  constexpr std::int32_t kPondHalf = 2;
  constexpr std::int32_t kEastLow = kMargin + kAcross + kGap;
  constexpr std::int32_t kPondX = kMargin + kAcross + kGap / 2;
  constexpr std::int32_t kPondY = kMargin + kAcross / 2;
  constexpr std::int32_t kWidth = kEastLow + kAcross + kMargin;
  constexpr std::int32_t kHeight = kMargin + kAcross + kMargin;
  constexpr float kHighLevel = -35.0F;
  constexpr Basin kWest{kMargin, kMargin, kMargin + kAcross - 1, kMargin + kAcross - 1};
  constexpr Basin kEast{kEastLow, kMargin, kEastLow + kAcross - 1, kMargin + kAcross - 1};
  constexpr Basin kPond{kPondX - kPondHalf, kPondY - kPondHalf, kPondX + kPondHalf - 1,
                        kPondY + kPondHalf - 1};
  const GndMap gnd = GroundOf(kWidth, kHeight, {kWest, kEast, kPond});
  WaterCover cover;
  cover.zones = {GndWaterZone{.level = kLevel, .type = kLavaType},
                 GndWaterZone{.level = kHighLevel, .type = kCrustType},
                 GndWaterZone{.level = kLevel, .type = kWaterType}};
  const std::array<Basin, 3> basins = {kWest, kEast, kPond};
  for (std::size_t zone = 0; zone < basins.size(); ++zone) {
    for (std::int32_t y = basins[zone].low_y; y <= basins[zone].high_y; ++y) {
      for (std::int32_t x = basins[zone].low_x; x <= basins[zone].high_x; ++x) {
        cover.cubes.push_back(WaterCube{x, y, zone});
      }
    }
  }
  const std::vector<WaterAnimation> animations = Animations();
  const LavaGlowMap map = BuildLavaGlowMap(gnd, cover, animations);
  REQUIRE_FALSE(map.empty());
  CHECK(map.level_low_world == Catch::Approx(-kLevel));
  CHECK(map.level_span_world == Catch::Approx(kLevel - kHighLevel));

  const auto center_of = [&map](const Basin& basin) {
    const auto i = static_cast<float>((basin.low_x + basin.high_x + 1) * kN) / 2.0F;
    const auto j = static_cast<float>((basin.low_y + basin.high_y + 1) * kN) / 2.0F;
    return glm::vec2(i * kSpacing, map.row_zero_z - j * kSpacing);
  };
  const auto lit = [&](const Basin& basin, float world_y) {
    const glm::vec2 center = center_of(basin);
    return LavaLightingAt(map, kWhiteLight, glm::vec3(center.x, world_y, center.y)).r;
  };
  // Chacune éclaire à plein à sa propre surface, de sa propre chaleur : la
  // croûte, du quart de la lave vive.
  const float west = lit(kWest, -kLevel);
  CHECK(west == Catch::Approx(1.0F));
  CHECK(lit(kEast, -kHighLevel) == Catch::Approx(0.25F));
  // À l'altitude de la coulée haute, celle du bas n'envoie plus que le carré
  // de ce qui reste de sa hauteur.
  const float kept = 1.0F - (kLevel - kHighLevel) / lava_glow::kRiseWorld;
  CHECK(lit(kWest, -kHighLevel) == Catch::Approx(west * kept * kept));
  // L'eau ne sème rien et ne compte pas pour une lave qui recouvre : à plus
  // d'une portée des deux laves, son bassin est noir.
  CHECK(map.covered[map.IndexOf(kPondX * kN, kPondY * kN)] == 0.0F);
  CHECK(map.covered[map.IndexOf((kMargin + kAcross / 2) * kN, kPondY * kN)] == 1.0F);
  CHECK(lit(kPond, -kLevel) == 0.0F);
  // La couleur est celle des laves, non de l'eau.
  CHECK(map.color.r == Catch::Approx(ColorOf(kBrightLava).r));
  CHECK(map.color.b == Catch::Approx(ColorOf(kBrightLava).b).margin(0.001));
}

TEST_CASE("Lave : l'image porte la part en rouge, l'altitude en vert et la nappe en bleu",
          "[render][water][lava]") {
  LavaGlowMap map;
  map.columns = 3;
  map.rows = 1;
  map.share = {0.0F, 0.5F, 2.0F};
  map.level = {0.0F, 1.0F, 0.25F};
  map.covered = {0.0F, 1.0F, 0.0F};
  const Image image = LavaGlowImage(map);
  REQUIRE(image.width == 3);
  REQUIRE(image.height == 1);
  REQUIRE(image.pixels.size() == 12);
  const auto channel = [&image](std::size_t texel, std::size_t rank) {
    return image.pixels[texel * 4 + rank];
  };
  CHECK(channel(0, 0) == 0);
  CHECK(channel(1, 0) == 128);
  CHECK(channel(2, 0) == 255);
  CHECK(channel(0, 1) == 0);
  CHECK(channel(1, 1) == 255);
  CHECK(channel(2, 1) == 64);
  CHECK(channel(0, 2) == 0);
  CHECK(channel(1, 2) == 255);
  CHECK(channel(2, 2) == 0);
  for (std::size_t texel = 0; texel < 3; ++texel) {
    CHECK(channel(texel, 3) == 255);
  }
}

TEST_CASE("Lave : elle respire entre sa pleine lumière et un creux, sans jamais s'éteindre",
          "[render][water][lava]") {
  CHECK(LavaPulseAt(0) == Catch::Approx(1.0F));
  CHECK(LavaPulseAt(lava_glow::kPulsePeriodMs / 2) == Catch::Approx(1.0F - lava_glow::kPulseDepth));
  CHECK(LavaPulseAt(lava_glow::kPulsePeriodMs) == Catch::Approx(1.0F));
  constexpr std::uint32_t kStepMs = 37;
  for (std::uint32_t elapsed_ms = 0; elapsed_ms < 3 * lava_glow::kPulsePeriodMs;
       elapsed_ms += kStepMs) {
    const float pulse = LavaPulseAt(elapsed_ms);
    CHECK(pulse <= 1.0F);
    CHECK(pulse >= 1.0F - lava_glow::kPulseDepth - 1e-6F);
    CHECK(pulse == Catch::Approx(LavaPulseAt(elapsed_ms + lava_glow::kPulsePeriodMs)));
  }
  const glm::vec3 color(0.9F, 0.2F, 0.1F);
  CHECK(LavaLightColorAt(color, 0).r == Catch::Approx(color.r * lava_glow::kLightGain));
  CHECK(LavaLightColorAt(color, lava_glow::kPulsePeriodMs / 2).g ==
        Catch::Approx(color.g * lava_glow::kLightGain * (1.0F - lava_glow::kPulseDepth)));
}

TEST_CASE("Lave : elle jette sur ses texels froids la lumière de sa chaleur",
          "[render][water][lava]") {
  // Une lave vive : toute sa lumière de cœur. Une lave croûtée : le quart, de
  // la couleur de ses fissures.
  const LavaGlow bright = LavaGlowOfImage(ImageOf({kBrightLava}));
  const LavaGlow crust = LavaGlowOfImage(Mixed(1, 4, kBlack));
  const glm::vec3 core = LavaLightColorAt(ColorOf(kBrightLava), 0);
  CHECK(LavaSelfLightAt(bright, 0).r == Catch::Approx(core.r));
  CHECK(LavaSelfLightAt(bright, 0).g == Catch::Approx(core.g));
  CHECK(LavaSelfLightAt(crust, 0).r == Catch::Approx(core.r / 4.0F));
  CHECK(LavaSelfLightAt(crust, 0).g == Catch::Approx(core.g / 4.0F));
  // Elle respire avec la lave.
  CHECK(LavaSelfLightAt(bright, lava_glow::kPulsePeriodMs / 2).r ==
        Catch::Approx(core.r * (1.0F - lava_glow::kPulseDepth)));
  // Une eau ne jette rien.
  CHECK(LavaSelfLightAt(LavaGlow(), 0) == glm::vec3(0.0F));
}
