#include "ro/render/bloom.h"

#include <cmath>
#include <cstddef>
#include <string>

#include <catch2/catch_test_macros.hpp>

namespace {

using ro::render::BloomReference;
using ro::render::GlowImage;

constexpr int kSide = 128;
// Un éclat d'un seul texel, au milieu de l'image.
constexpr int kSpark = kSide / 2;

GlowImage Dark() {
  GlowImage image{.width = kSide, .height = kSide, .texels = {}};
  image.texels.resize(static_cast<std::size_t>(kSide * kSide));
  return image;
}

GlowImage Spark() {
  GlowImage image = Dark();
  image.texels[static_cast<std::size_t>(kSpark * kSide + kSpark)] = glm::vec3(1.0F);
  return image;
}

float RedAt(const GlowImage& image, int column, int row) {
  return image.texels[static_cast<std::size_t>(row * kSide + column)].r;
}

float RedSum(const GlowImage& image) {
  float sum = 0.0F;
  for (const glm::vec3& texel : image.texels) {
    sum += texel.r;
  }
  return sum;
}

// Le halo ne perd ni ne gagne de lumière, aux arrondis près.
constexpr float kEnergyTolerance = 0.02F;
// Assez loin de l'éclat pour que le plus large des niveaux n'y porte plus.
constexpr int kBeyondTheHalo = 60;

}  // namespace

TEST_CASE("Halo des effets : sans lueur, aucun halo", "[render][bloom]") {
  const GlowImage halo = BloomReference(Dark(), 1.0F);
  CHECK(RedSum(halo) == 0.0F);
}

TEST_CASE("Halo des effets : un éclat déborde autour de lui, et s'éteint au loin",
          "[render][bloom]") {
  const GlowImage halo = BloomReference(Spark(), 1.0F);
  constexpr int kNear = 2;
  constexpr int kFar = 8;
  const float at_spark = RedAt(halo, kSpark, kSpark);
  CHECK(at_spark > 0.0F);
  CHECK(RedAt(halo, kSpark + kNear, kSpark) > 0.0F);
  CHECK(RedAt(halo, kSpark + kNear, kSpark) < at_spark);
  CHECK(RedAt(halo, kSpark + kFar, kSpark) < RedAt(halo, kSpark + kNear, kSpark));
  CHECK(RedAt(halo, kSpark - kNear, kSpark) > 0.0F);
  CHECK(RedAt(halo, kSpark, kSpark + kNear) > 0.0F);
  CHECK(RedAt(halo, kSpark - kBeyondTheHalo, kSpark - kBeyondTheHalo) == 0.0F);
}

TEST_CASE("Halo des effets : la lumière du halo est celle de l'éclat, à l'intensité près",
          "[render][bloom]") {
  using ro::render::bloom::kFullStrengthGain;
  const float full = RedSum(BloomReference(Spark(), 1.0F));
  CHECK(std::abs(full - kFullStrengthGain) < kEnergyTolerance * kFullStrengthGain);
  constexpr float kHalf = 0.5F;
  CHECK(std::abs(RedSum(BloomReference(Spark(), kHalf)) - full * kHalf) < 1.0e-4F);
  CHECK(RedSum(BloomReference(Spark(), 0.0F)) == 0.0F);
}

TEST_CASE("Halo des effets : les poids se somment à un", "[render][bloom]") {
  float levels = 0.0F;
  for (const float weight : ro::render::bloom::kLevelWeights) {
    levels += weight;
  }
  CHECK(std::abs(levels - 1.0F) < 1.0e-6F);
  const auto& blur = ro::render::bloom::kBlurWeights;
  float taps = blur[0];
  for (std::size_t reach = 1; reach < blur.size(); ++reach) {
    taps += 2.0F * blur[reach];
  }
  CHECK(std::abs(taps - 1.0F) < 1.0e-6F);
}

TEST_CASE("Halo des effets : le nuanceur reçoit chaque constante", "[render][bloom]") {
  const std::string glsl = ro::render::BloomGlsl();
  CHECK(glsl.find("vec3 BloomHaloAt(vec2 uv)") != std::string::npos);
  CHECK(glsl.find("vec3 BloomReducedAt(sampler2D source, ivec2 pixel)") != std::string::npos);
  CHECK(glsl.find("const float kLevelWeights[3] = float[3](") != std::string::npos);
  CHECK(glsl.find("const float kBlurWeights[4] = float[4](") != std::string::npos);
  CHECK(glsl.find("const float kFullStrengthGain = ") != std::string::npos);
}
