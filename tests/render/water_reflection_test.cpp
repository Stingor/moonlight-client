#include "ro/render/water_reflection.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace {

using ro::render::ReflectionScene;
using ro::render::WaterReflectionReference;
namespace water_reflection = ro::render::water_reflection;

constexpr int kWidth = 160;
constexpr int kHeight = 120;
constexpr float kFieldDegrees = 45.0F;
constexpr float kNear = 1.0F;
constexpr float kFar = 2000.0F;
const glm::vec3 kEye(0.0F, 100.0F, 100.0F);

// UN MUR ROUGE, face à l'œil, derrière la nappe ; le fond sous l'eau, bleu ;
// au-delà, le ciel, à la profondeur la plus lointaine.
constexpr float kWallZ = -40.0F;
constexpr float kWallHalfWidth = 30.0F;
constexpr float kWallHeight = 36.0F;
constexpr float kFloorY = -5.0F;
const glm::vec3 kWallColor(1.0F, 0.0F, 0.0F);
const glm::vec3 kFloorColor(0.0F, 0.0F, 1.0F);

// UNE BARRE FINE, face à l'œil, aussi large que le mur : un cordage, une
// rambarde. Elle se peint devant tout ce qu'elle cache.
struct Bar {
  float z = 0.0F;
  float low_y = 0.0F;
  float high_y = 0.0F;
};
const glm::vec3 kBarColor(0.0F, 1.0F, 0.0F);

// Le point de la nappe dont le rayon réfléchi monte vers le mur.
const glm::vec3 kWaterPoint(0.0F, 0.0F, -20.0F);

// La scène vue de l'œil, rastérisée par le processeur.
ReflectionScene Scene(std::span<const Bar> bars = {}) {
  ReflectionScene scene;
  scene.width = kWidth;
  scene.height = kHeight;
  const glm::mat4 projection =
      glm::perspective(glm::radians(kFieldDegrees),
                       static_cast<float>(kWidth) / static_cast<float>(kHeight), kNear, kFar);
  const glm::mat4 view = glm::lookAt(kEye, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
  scene.view_projection = projection * view;
  scene.depth_terms = glm::vec2(projection[2][2], projection[3][2]);
  scene.eye = kEye;
  const glm::mat4 inverse = glm::inverse(scene.view_projection);
  for (int row = 0; row < kHeight; ++row) {
    for (int column = 0; column < kWidth; ++column) {
      const glm::vec2 ndc =
          (glm::vec2(static_cast<float>(column), static_cast<float>(row)) + 0.5F) /
              glm::vec2(kWidth, kHeight) * 2.0F -
          1.0F;
      const glm::vec4 far_point = inverse * glm::vec4(ndc, 1.0F, 1.0F);
      const glm::vec3 way = glm::normalize(glm::vec3(far_point) / far_point.w - kEye);
      float nearest = std::numeric_limits<float>::max();
      glm::vec3 color(0.0F);
      if (way.z < 0.0F) {
        const float to_wall = (kWallZ - kEye.z) / way.z;
        const glm::vec3 on_wall = kEye + way * to_wall;
        if (std::abs(on_wall.x) <= kWallHalfWidth && on_wall.y >= kFloorY &&
            on_wall.y <= kWallHeight) {
          nearest = to_wall;
          color = kWallColor;
        }
      }
      for (const Bar& bar : bars) {
        if (way.z >= 0.0F) {
          continue;
        }
        const float to_bar = (bar.z - kEye.z) / way.z;
        const glm::vec3 on_bar = kEye + way * to_bar;
        if (to_bar < nearest && std::abs(on_bar.x) <= kWallHalfWidth && on_bar.y >= bar.low_y &&
            on_bar.y <= bar.high_y) {
          nearest = to_bar;
          color = kBarColor;
        }
      }
      if (way.y < 0.0F) {
        const float to_floor = (kFloorY - kEye.y) / way.y;
        if (to_floor < nearest) {
          nearest = to_floor;
          color = kFloorColor;
        }
      }
      float depth = 1.0F;
      if (nearest < std::numeric_limits<float>::max()) {
        const glm::vec4 clip = scene.view_projection * glm::vec4(kEye + way * nearest, 1.0F);
        depth = clip.z / clip.w * 0.5F + 0.5F;
      }
      scene.color.push_back(color);
      scene.depth.push_back(depth);
    }
  }
  return scene;
}

}  // namespace

TEST_CASE("Devant le mur, l'eau le reflète", "[water_reflection]") {
  const ReflectionScene scene = Scene();
  const glm::vec4 mirrored = WaterReflectionReference(scene, glm::vec3(0.0F, 0.0F, -20.0F), 1.0F);
  CHECK(mirrored.a > 0.0F);
  CHECK(mirrored.a <= water_reflection::kReflectionShare);
  CHECK(glm::vec3(mirrored) == kWallColor);
}

TEST_CASE("Sans intensité, aucun reflet", "[water_reflection]") {
  const ReflectionScene scene = Scene();
  CHECK(WaterReflectionReference(scene, glm::vec3(0.0F, 0.0F, -20.0F), 0.0F) == glm::vec4(0.0F));
}

TEST_CASE("Un rayon qui ne croise que le ciel ne reflète rien", "[water_reflection]") {
  const ReflectionScene scene = Scene();
  // À côté du mur : son reflet passe au large, vers le ciel.
  constexpr float kBesideTheWall = 60.0F;
  CHECK(WaterReflectionReference(scene, glm::vec3(kBesideTheWall, 0.0F, -20.0F), 1.0F).a == 0.0F);
}

TEST_CASE("Sous l'œil, le rayon monte au ciel sans toucher le fond", "[water_reflection]") {
  const ReflectionScene scene = Scene();
  // Presque à l'aplomb de l'œil, le rayon repart vers le haut, et passe
  // au-dessus du mur : le fond qu'il quitte ne se reflète pas lui-même.
  constexpr float kUnderTheEye = 90.0F;
  CHECK(WaterReflectionReference(scene, glm::vec3(0.0F, 0.0F, kUnderTheEye), 1.0F).a == 0.0F);
}

TEST_CASE("Un rayon passé loin derrière une surface ne la reflète pas", "[water_reflection]") {
  // UN VOILE tout contre l'œil couvre l'image : le moindre pas du rayon passe
  // derrière lui de bien plus que l'épaisseur qu'on prête à une surface.
  constexpr float kVeilDistance = 30.0F;
  ReflectionScene scene = Scene();
  const float veil_ndc = scene.depth_terms.y / kVeilDistance - scene.depth_terms.x;
  std::ranges::fill(scene.depth, veil_ndc * 0.5F + 0.5F);
  CHECK(WaterReflectionReference(scene, glm::vec3(0.0F, 0.0F, -20.0F), 1.0F).a == 0.0F);
}

TEST_CASE("Un objet que le rayon contourne par-derrière ne se reflète pas", "[water_reflection]") {
  // Le rayon touche le mur là où, vu de l'œil, la barre le cache, et passe
  // derrière elle de moins d'une vingtaine d'unités : il ne la traverse pas.
  // La reflétée, elle se répéterait sous chaque point d'eau dont le rayon
  // passe derrière elle.
  const std::array bars{Bar{.z = -30.0F, .low_y = 20.0F, .high_y = 30.0F}};
  const ReflectionScene scene = Scene(bars);
  const glm::vec4 mirrored = WaterReflectionReference(scene, kWaterPoint, 1.0F);
  CHECK(glm::vec3(mirrored) != kBarColor);
}

TEST_CASE("Un objet proche de l'œil n'arrête pas le rayon qui passe derrière lui",
          "[water_reflection]") {
  // La barre cache le début du rayon, loin devant lui ; passé elle, le rayon
  // touche le mur à découvert, et le reflète : le haut d'un corps n'est pas
  // coupé par ce qui se tient devant son pied.
  const std::array bars{Bar{.z = 0.0F, .low_y = 20.0F, .high_y = 26.0F}};
  const ReflectionScene scene = Scene(bars);
  const glm::vec4 mirrored = WaterReflectionReference(scene, kWaterPoint, 1.0F);
  CHECK(mirrored.a > 0.0F);
  CHECK(glm::vec3(mirrored) == kWallColor);
}

namespace {

// Le point de la nappe dont le rayon réfléchi franchit, à cette hauteur, le
// plan face à l'œil qui passe par `plane_z`.
glm::vec3 WaterPointUnder(float plane_y, float plane_z = kWallZ) {
  // Le rayon part de (0, 0, z) vers (0, Y, z - D), pour l'œil à (0, Y, D) : il
  // atteint le plan à la hauteur Y · (z - plan) / (D - z).
  const float water_z = (plane_y * kEye.z + kEye.y * plane_z) / (kEye.y + plane_y);
  return {0.0F, 0.0F, water_z};
}

}  // namespace

TEST_CASE("Le haut d'un mur se reflète jusqu'à son bord", "[water_reflection]") {
  // Le rayon touche le mur tout près de son faîte : le pas suivant, plus
  // haut, tombe sur le ciel qui le borde. Le mur se reflète pourtant jusque-là
  // — c'est le haut d'une tête qui manquait au reflet d'un personnage.
  const ReflectionScene scene = Scene();
  for (const float wall_y : {30.0F, 34.0F, 35.0F}) {
    CAPTURE(wall_y);
    const glm::vec4 mirrored = WaterReflectionReference(scene, WaterPointUnder(wall_y), 1.0F);
    CHECK(mirrored.a > 0.0F);
    CHECK(glm::vec3(mirrored) == kWallColor);
  }
}

TEST_CASE("Un rayon passé sous un objet ne reflète pas son bord bas", "[water_reflection]") {
  // Le rayon franchit le plan de la barre juste sous elle, puis monte derrière
  // elle et retombe sur son bord bas à moins d'une unité : ce bord se
  // répétait alors sous chaque point d'eau voisin, en traînée — à côté du
  // visage reflété d'un personnage, sous ses cheveux plus larges que lui.
  constexpr Bar kBar{.z = -30.0F, .low_y = 20.0F, .high_y = 30.0F};
  const std::array bars{kBar};
  const ReflectionScene scene = Scene(bars);
  for (const float below : {0.5F, 1.0F, 1.5F}) {
    CAPTURE(below);
    const glm::vec4 mirrored =
        WaterReflectionReference(scene, WaterPointUnder(kBar.low_y - below, kBar.z), 1.0F);
    CHECK(glm::vec3(mirrored) != kBarColor);
  }
  // Juste au-dessus de son bord, le rayon la traverse : elle se reflète.
  const glm::vec4 mirrored =
      WaterReflectionReference(scene, WaterPointUnder(kBar.low_y + 1.0F, kBar.z), 1.0F);
  CHECK(glm::vec3(mirrored) == kBarColor);
}

TEST_CASE("Le nuanceur reçoit les constantes du témoin", "[water_reflection]") {
  const std::string glsl = ro::render::WaterReflectionGlsl();
  CHECK(glsl.find("const int kMarchSteps = 32;") != std::string::npos);
  CHECK(glsl.find("vec4 WaterReflectionAt(vec3 world)") != std::string::npos);
}
