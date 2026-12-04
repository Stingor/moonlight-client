#include "ro/render/foliage_wind.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace {

using ro::render::FoliageSwayShare;
using ro::render::FoliageWindOffset;
using ro::render::FoliageWindSeconds;
using ro::render::ModelHeightShare;
using ro::render::ModelSwaysInWind;
using ro::render::StandsUpsideDown;
namespace foliage_wind = ro::render::foliage_wind;

// Les noms du RSW, en CP949. ⚠ Un échappement hexadécimal avale tous les
// chiffres qui le suivent : un chiffre après un mot coréen ouvre un nouveau
// littéral.
constexpr std::string_view kTreesFolder = "\xB3\xAA\xB9\xAB\xC0\xE2\xC3\xCA\xB2\xC9";  // 나무잡초꽃
constexpr std::string_view kTree =
    "\xB3\xAA\xB9\xAB"
    "01.rsm";  // 나무01
constexpr std::string_view kWoodenPillar =
    "\xB3\xAA\xB9\xAB\xB1\xE2\xB5\xD5"
    "01.rsm";  // 나무기둥01
constexpr std::string_view kRock =
    "\xB9\xD9\xC0\xA7"
    "01.rsm";  // 바위01
constexpr std::string_view kYunoBush =
    "\xC0\xAF\xB3\xEB_\xB4\xFD\xBA\xED"
    "1.rsm";                                                                      // 유노_덤블1
constexpr std::string_view kProntera = "\xC7\xC1\xB7\xD0\xC5\xD7\xB6\xF3";        // 프론테라
constexpr std::string_view kFloorBlock = "\xB9\xD9\xB4\xDA\xBA\xED\xB7\xB0.rsm";  // 바닥블럭

// 나무 dit aussi « bois » : la planche des pontons de Comodo, un tonneau, et
// une herbe dont le nom porte un champignon.
constexpr std::string_view kBeachVillage = "\xC7\xD8\xBA\xAF\xB8\xB6\xC0\xBB";  // 해변마을
constexpr std::string_view kBeachPlank =
    "\xC7\xD8\xBA\xAF\xB0\xA1\x5F\xB3\xAA\xB9\xAB\xC6\xC7"
    "1.rsm";  // 해변가_나무판1
constexpr std::string_view kBarrel =
    "\xC8\xD6\xB0\xD6\x5F\xB3\xAA\xB9\xAB\xC5\xEB"
    "01.rsm";  // 휘겔_나무통01
constexpr std::string_view kMushroomGrass =
    "\xB2\xC9\xBB\xF9\xB9\xF6\xBC\xB8\xC7\xAE"
    "01.rsm";  // 꽃샘버섯풀01

std::string In(std::string_view folder, std::string_view name) {
  return std::string(folder) + "\\" + std::string(name);
}

// Un écart que l'arrondi d'un flottant n'explique pas, en unités du monde.
constexpr float kExact = 1e-4F;

}  // namespace

TEST_CASE("Un arbre, un buisson ondulent ; un pilier de bois et un rocher non", "[foliage_wind]") {
  CHECK(ModelSwaysInWind(In(kTreesFolder, kTree)));
  CHECK(ModelSwaysInWind(In(kProntera, kYunoBush)));
  CHECK_FALSE(ModelSwaysInWind(In(kTreesFolder, kWoodenPillar)));
  CHECK_FALSE(ModelSwaysInWind(In(kProntera, kFloorBlock)));
}

TEST_CASE("Un objet de bois n'ondule pas, une herbe au champignon si", "[foliage_wind]") {
  CHECK_FALSE(ModelSwaysInWind(In(kBeachVillage, kBeachPlank)));
  CHECK_FALSE(ModelSwaysInWind(In(kBeachVillage, kBarrel)));
  CHECK(ModelSwaysInWind(In(kTreesFolder, kMushroomGrass)));
}

TEST_CASE("Le dossier ne compte pas : un rocher rangé avec les arbres reste immobile",
          "[foliage_wind]") {
  CHECK_FALSE(ModelSwaysInWind(In(kTreesFolder, kRock)));
}

TEST_CASE("Les noms latins se lisent sans casse", "[foliage_wind]") {
  CHECK(ModelSwaysInWind("herosria\\tree_d_01.rsm"));
  CHECK(ModelSwaysInWind("herosria\\Big_Tree.rsm"));
  CHECK_FALSE(ModelSwaysInWind("herosria\\tree_box.rsm"));
  CHECK_FALSE(ModelSwaysInWind("herosria\\pile_d_02.rsm"));
}

TEST_CASE("Une texture ondule si elle a au moins un texel vide", "[foliage_wind]") {
  ro::formats::Image bark{.width = 2, .height = 1, .pixels = {10, 20, 30, 255, 40, 50, 60, 255}};
  CHECK_FALSE(ro::render::TextureHasHoles(bark));
  ro::formats::Image leaf = bark;
  leaf.pixels[7] = 0;
  CHECK(ro::render::TextureHasHoles(leaf));
}

TEST_CASE("Sans vent, rien ne bouge ; avec, le sommet reste à plat et borné", "[foliage_wind]") {
  const glm::vec3 at(123.0F, 45.0F, -67.0F);
  CHECK(FoliageWindOffset(at, 1.5F, 0.0F) == glm::vec3(0.0F));
  const float widest = foliage_wind::kGustUnits + foliage_wind::kFlutterUnits;
  constexpr int kSteps = 200;
  constexpr float kStepSeconds = 0.05F;
  bool moved = false;
  for (int step = 0; step < kSteps; ++step) {
    const glm::vec3 offset = FoliageWindOffset(at, static_cast<float>(step) * kStepSeconds, 1.0F);
    CHECK(offset.y == 0.0F);
    CHECK(glm::length(offset) <= widest + kExact);
    moved = moved || glm::length(offset) > kExact;
  }
  CHECK(moved);
  // À mi-intensité, la moitié du déplacement.
  CHECK(glm::length(FoliageWindOffset(at, 0.7F, 0.5F)) ==
        Catch::Approx(glm::length(FoliageWindOffset(at, 0.7F, 1.0F)) / 2.0F));
}

TEST_CASE("Deux arbres éloignés ne battent pas ensemble", "[foliage_wind]") {
  const glm::vec3 here(0.0F, 0.0F, 0.0F);
  const glm::vec3 there(50.0F, 0.0F, 30.0F);
  CHECK(glm::length(FoliageWindOffset(here, 1.0F, 1.0F) - FoliageWindOffset(there, 1.0F, 1.0F)) >
        kExact);
}

TEST_CASE("L'horloge reboucle sans faire sauter une feuille", "[foliage_wind]") {
  constexpr std::uint64_t kMillisecondsPerSecond = 1000;
  const auto wrap_ms =
      static_cast<std::uint64_t>(foliage_wind::kClockWrapSeconds) * kMillisecondsPerSecond;
  CHECK(FoliageWindSeconds(wrap_ms) == 0.0F);
  const glm::vec3 at(12.0F, 0.0F, 34.0F);
  const glm::vec3 before = FoliageWindOffset(at, foliage_wind::kClockWrapSeconds, 1.0F);
  const glm::vec3 after = FoliageWindOffset(at, FoliageWindSeconds(wrap_ms), 1.0F);
  constexpr float kWrapTolerance = 1e-3F;
  CHECK(glm::length(before - after) < kWrapTolerance);
}

TEST_CASE("Le nuanceur reçoit les constantes du témoin", "[foliage_wind]") {
  const std::string glsl = ro::render::FoliageWindGlsl();
  CHECK(glsl.find("const float kGustUnits") != std::string::npos);
  CHECK(glsl.find("vec3 FoliageWindOffset(vec3 world)") != std::string::npos);
  CHECK(glsl.find("const float kRootedShare") != std::string::npos);
}

TEST_CASE("Le pied reste planté, la cime ondule", "[foliage_wind]") {
  CHECK(FoliageSwayShare(0.0F) == 0.0F);
  CHECK(FoliageSwayShare(foliage_wind::kRootedShare) == 0.0F);
  CHECK(FoliageSwayShare(1.0F) == 1.0F);
  constexpr float kHalfway = 0.65F;
  CHECK(FoliageSwayShare(kHalfway) > 0.0F);
  CHECK(FoliageSwayShare(kHalfway) < 1.0F);
}

TEST_CASE("La hauteur d'un sommet se lit dans l'emprise du maillage", "[foliage_wind]") {
  constexpr float kLow = -4.0F;
  constexpr float kHigh = 16.0F;
  CHECK(ModelHeightShare(kLow, kLow, kHigh, false) == 0.0F);
  CHECK(ModelHeightShare(kHigh, kLow, kHigh, false) == 1.0F);
  CHECK(ModelHeightShare(kLow, kLow, kHigh, true) == 1.0F);
  // Un maillage plat est tout entier pied.
  CHECK(ModelHeightShare(kLow, kLow, kLow, false) == 0.0F);
}

TEST_CASE("Une pose retournée se reconnaît", "[foliage_wind]") {
  CHECK_FALSE(StandsUpsideDown(glm::mat4(1.0F)));
  CHECK(StandsUpsideDown(glm::scale(glm::mat4(1.0F), glm::vec3(1.0F, -1.0F, 1.0F))));
}
