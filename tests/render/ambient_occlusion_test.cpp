#include "ro/render/ambient_occlusion.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace {

using ro::render::DepthImage;
using ro::render::OcclusionReference;

constexpr int kSide = 256;
// La caméra du jeu : un champ étroit, plongeante de cinquante degrés, à la
// distance du zoom par défaut.
constexpr float kFovDegrees = 15.0F;
constexpr float kElevationDegrees = 50.0F;
constexpr float kDistanceUnits = 300.0F;
constexpr float kNearUnits = 1.0F;
constexpr float kFarUnits = 99999.0F;
// Un mur face à la caméra, debout sur le sol, derrière le point visé.
constexpr float kWallZ = -2.0F;
constexpr float kWallHeightUnits = 30.0F;
// Le sol s'arrête là, en x comme en z : le haut de l'image passe au-delà et
// voit le fond, le bas de l'image le voit encore.
constexpr float kFloorReachUnits = 50.0F;
// Le point du sol devant le pied du mur, à une unité de lui.
constexpr float kInFrontOfTheWall = 1.0F;

const glm::mat4 kProjection =
    glm::perspective(glm::radians(kFovDegrees), 1.0F, kNearUnits, kFarUnits);

glm::mat4 View() {
  const float elevation = glm::radians(kElevationDegrees);
  const glm::vec3 eye(0.0F, kDistanceUnits * std::sin(elevation),
                      kDistanceUnits * std::cos(elevation));
  return glm::lookAt(eye, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
}

// La profondeur que le tampon garderait d'un sol plat, et d'un mur s'il le faut.
DepthImage Render(bool with_wall) {
  const glm::mat4 view_projection = kProjection * View();
  const glm::mat4 inverse = glm::inverse(view_projection);
  DepthImage image{.width = kSide, .height = kSide, .depths = {}};
  for (int row = 0; row < kSide; ++row) {
    for (int column = 0; column < kSide; ++column) {
      const glm::vec2 ndc =
          (glm::vec2(static_cast<float>(column), static_cast<float>(row)) + 0.5F) /
              static_cast<float>(kSide) * 2.0F -
          1.0F;
      const glm::vec4 near_point = inverse * glm::vec4(ndc, -1.0F, 1.0F);
      const glm::vec4 far_point = inverse * glm::vec4(ndc, 1.0F, 1.0F);
      const glm::vec3 from = glm::vec3(near_point) / near_point.w;
      const glm::vec3 toward = glm::vec3(far_point) / far_point.w - from;
      float nearest = std::numeric_limits<float>::max();
      if (toward.y < 0.0F) {
        const float floor = -from.y / toward.y;
        const glm::vec3 hit = from + toward * floor;
        if (std::abs(hit.x) <= kFloorReachUnits && std::abs(hit.z) <= kFloorReachUnits) {
          nearest = floor;
        }
      }
      if (with_wall && toward.z < 0.0F) {
        const float wall = (kWallZ - from.z) / toward.z;
        const float height = from.y + toward.y * wall;
        if (wall > 0.0F && height >= 0.0F && height <= kWallHeightUnits) {
          nearest = std::min(nearest, wall);
        }
      }
      float depth = ro::render::ambient_occlusion::kSkyDepth;
      if (nearest < std::numeric_limits<float>::max()) {
        const glm::vec4 clip = view_projection * glm::vec4(from + toward * nearest, 1.0F);
        depth = clip.z / clip.w * 0.5F + 0.5F;
      }
      image.depths.push_back(depth);
    }
  }
  return image;
}

// Le pixel qui montre ce point du monde.
glm::ivec2 PixelOf(const glm::vec3& world) {
  const glm::vec4 clip = kProjection * View() * glm::vec4(world, 1.0F);
  const glm::vec2 uv = glm::vec2(clip) / clip.w * 0.5F + 0.5F;
  return glm::ivec2(glm::floor(uv * static_cast<float>(kSide)));
}

const glm::vec3 kFootOfTheWall(0.0F, 0.0F, kWallZ + kInFrontOfTheWall);
// Deux cases devant le mur : hors de portée de son ombre.
constexpr float kFarFromTheWallUnits = 20.0F;
const glm::vec3 kFarFromTheWall(0.0F, 0.0F, kWallZ + kFarFromTheWallUnits);

// L'occlusion moyenne du carré du motif qui contient ce pixel.
float BlockAverage(const DepthImage& depth, glm::ivec2 pixel, float strength) {
  constexpr int kNoiseSide = ro::render::ambient_occlusion::kNoiseSide;
  const glm::ivec2 corner = pixel - pixel % kNoiseSide;
  float sum = 0.0F;
  for (int dy = 0; dy < kNoiseSide; ++dy) {
    for (int dx = 0; dx < kNoiseSide; ++dx) {
      sum += OcclusionReference(depth, corner + glm::ivec2(dx, dy), kProjection, strength);
    }
  }
  return sum / static_cast<float>(kNoiseSide * kNoiseSide);
}

// Bien plus que l'imprécision de la profondeur, bien moins qu'un coin.
constexpr float kNoticeableShade = 0.1F;

}  // namespace

TEST_CASE("Occlusion ambiante : un sol dégagé garde toute sa lumière", "[render][occlusion]") {
  const DepthImage floor = Render(false);
  for (const glm::vec3& point :
       {kFootOfTheWall, glm::vec3(10.0F, 0.0F, 5.0F), glm::vec3(-8.0F, 0.0F, -6.0F)}) {
    const glm::ivec2 pixel = PixelOf(point);
    CAPTURE(pixel.x, pixel.y);
    CHECK(OcclusionReference(floor, pixel, kProjection, 1.0F) == 1.0F);
  }
}

TEST_CASE("Occlusion ambiante : le pied d'un mur s'assombrit", "[render][occlusion]") {
  const DepthImage walled = Render(true);
  const glm::ivec2 pixel = PixelOf(kFootOfTheWall);
  // Sur le carré du motif, comme le flou le moyenne.
  const float kept = BlockAverage(walled, pixel, 1.0F);
  CAPTURE(kept);
  CHECK(kept < 1.0F - kNoticeableShade);
  // Loin du mur, le sol reste clair.
  CHECK(BlockAverage(walled, PixelOf(kFarFromTheWall), 1.0F) == 1.0F);
  // L'intensité règle l'assombrissement en proportion.
  constexpr float kHalf = 0.5F;
  CHECK(std::abs(BlockAverage(walled, pixel, kHalf) - (1.0F + kept) * kHalf) < 1.0e-5F);
  CHECK(BlockAverage(walled, pixel, 0.0F) == 1.0F);
}

TEST_CASE("Occlusion ambiante : le fond et le bord de l'image n'ont rien", "[render][occlusion]") {
  const DepthImage walled = Render(true);
  // Le haut de l'image regarde au-dessus du mur, vers le fond.
  const glm::ivec2 sky(kSide / 2, kSide - 1);
  CHECK(walled.depths[static_cast<std::size_t>(sky.y * kSide + sky.x)] ==
        ro::render::ambient_occlusion::kSkyDepth);
  CHECK(OcclusionReference(walled, sky, kProjection, 1.0F) == 1.0F);
  const DepthImage floor = Render(false);
  CHECK(OcclusionReference(floor, glm::ivec2(0, 0), kProjection, 1.0F) == 1.0F);
}

TEST_CASE("Occlusion ambiante : le nuanceur reçoit chaque constante", "[render][occlusion]") {
  const std::string glsl = ro::render::AmbientOcclusionGlsl();
  CHECK(glsl.find("float OcclusionAt(ivec2 pixel)") != std::string::npos);
  CHECK(glsl.find("float OcclusionBlurAt(sampler2D occlusion, ivec2 pixel)") != std::string::npos);
  CHECK(glsl.find("const vec3 kOcclusionKernel[12] = vec3[12](") != std::string::npos);
  CHECK(glsl.find("const int kNoiseOrder[16] = int[16](0, 8, 2,") != std::string::npos);
  CHECK(glsl.find("const float kRadiusUnits = ") != std::string::npos);
}

TEST_CASE("Occlusion ambiante : les directions restent dans la demi-sphère",
          "[render][occlusion]") {
  for (const glm::vec3& offset : ro::render::OcclusionKernel()) {
    CHECK(offset.z > 0.0F);
    CHECK(glm::length(offset) <= 1.0F + 1.0e-5F);
    CHECK(glm::length(offset) >= ro::render::ambient_occlusion::kNearestSampleShare - 1.0e-5F);
  }
}
