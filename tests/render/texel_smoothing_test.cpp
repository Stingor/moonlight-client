#include "ro/render/texel_smoothing.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

namespace {

using ro::formats::Image;
using ro::render::SmoothedTexelReference;

constexpr int kSide = 6;
constexpr std::array<std::uint8_t, 4> kRed = {255, 0, 0, 255};
constexpr std::array<std::uint8_t, 4> kBlue = {0, 0, 255, 255};
// Un sprite agrandi quatre fois : un pixel d'écran couvre un quart de texel.
const glm::vec2 kMagnifiedFourTimes(0.25F);
// Un sprite à sa taille : un texel par pixel, rien à lisser.
const glm::vec2 kUnmagnified(1.0F);

// Rouge au-dessus de la diagonale `x + y = kSide`, bleu en dessous : un
// contour en escalier.
Image Staircase() {
  Image image;
  image.width = kSide;
  image.height = kSide;
  for (int row = 0; row < kSide; ++row) {
    for (int column = 0; column < kSide; ++column) {
      const auto& color = column + row < kSide ? kRed : kBlue;
      image.pixels.insert(image.pixels.end(), color.begin(), color.end());
    }
  }
  return image;
}

Image Flat() {
  Image image;
  image.width = kSide;
  image.height = kSide;
  for (int texel = 0; texel < kSide * kSide; ++texel) {
    image.pixels.insert(image.pixels.end(), kRed.begin(), kRed.end());
  }
  return image;
}

// Le point `inside` d'un texel, de zéro (son coin en haut à gauche) à un.
glm::vec2 UvAt(int column, int row, glm::vec2 inside) {
  return (glm::vec2(static_cast<float>(column), static_cast<float>(row)) + inside) /
         static_cast<float>(kSide);
}

// Le texel (2, 3) est rouge, sur l'escalier : ses voisins de droite et du
// dessous sont bleus, ceux des deux diagonales qui suivent l'arête rouges.
constexpr int kEdgeColumn = 2;
constexpr int kEdgeRow = 3;
const glm::vec2 kTowardTheEdge(0.95F);
const glm::vec2 kNearTheCenter(0.55F);
const glm::vec2 kAwayFromTheEdge(0.05F);

}  // namespace

TEST_CASE("Lissage des textures : une image unie ne bouge pas", "[render][smoothing]") {
  const Image flat = Flat();
  for (const glm::vec2 inside : {kTowardTheEdge, kNearTheCenter, kAwayFromTheEdge}) {
    const auto color = SmoothedTexelReference(flat, UvAt(kEdgeColumn, kEdgeRow, inside),
                                              kMagnifiedFourTimes, 1.0F);
    CHECK(color[0] == Catch::Approx(1.0F));
    CHECK(color[2] == Catch::Approx(0.0F));
  }
}

TEST_CASE("Lissage des textures : le coin sur l'arête prend la couleur d'en face",
          "[render][smoothing]") {
  const Image stairs = Staircase();
  const auto toward = SmoothedTexelReference(stairs, UvAt(kEdgeColumn, kEdgeRow, kTowardTheEdge),
                                             kMagnifiedFourTimes, 1.0F);
  CHECK(toward[0] == Catch::Approx(0.0F));
  CHECK(toward[2] == Catch::Approx(1.0F));

  // Le reste du texel garde sa couleur, sans le flou du filtrage linéaire.
  for (const glm::vec2 inside : {kNearTheCenter, kAwayFromTheEdge}) {
    const auto kept = SmoothedTexelReference(stairs, UvAt(kEdgeColumn, kEdgeRow, inside),
                                             kMagnifiedFourTimes, 1.0F);
    CHECK(kept[0] == Catch::Approx(1.0F));
    CHECK(kept[2] == Catch::Approx(0.0F));
  }
}

TEST_CASE("Lissage des textures : sans grossissement ni intensité, l'image filtrée",
          "[render][smoothing]") {
  const Image stairs = Staircase();
  const glm::vec2 uv = UvAt(kEdgeColumn, kEdgeRow, kTowardTheEdge);
  const auto filtered = SmoothedTexelReference(stairs, uv, kMagnifiedFourTimes, 0.0F);
  // Le filtrage linéaire mêle les deux couleurs au bord du texel.
  CHECK(filtered[0] > 0.0F);
  CHECK(filtered[2] > 0.0F);
  CHECK(SmoothedTexelReference(stairs, uv, kUnmagnified, 1.0F) == filtered);

  constexpr float kHalf = 0.5F;
  const auto smoothed = SmoothedTexelReference(stairs, uv, kMagnifiedFourTimes, 1.0F);
  const auto halfway = SmoothedTexelReference(stairs, uv, kMagnifiedFourTimes, kHalf);
  for (std::size_t channel = 0; channel < halfway.size(); ++channel) {
    CHECK(halfway[channel] == Catch::Approx((filtered[channel] + smoothed[channel]) * kHalf));
  }
}

TEST_CASE("Lissage des textures : le nuanceur reçoit chaque constante", "[render][smoothing]") {
  const std::string glsl = ro::render::TexelSmoothingGlsl();
  CHECK(glsl.find("uniform float u_smoothing;") != std::string::npos);
  CHECK(glsl.find("vec4 SmoothedTexel(sampler2D source, vec2 uv)") != std::string::npos);
  CHECK(glsl.find("const float kSlopedLineGain = ") != std::string::npos);
  CHECK(glsl.find("const float kFullMagnification = ") != std::string::npos);
  CHECK(glsl.find("uniform int u_smoothing_edges;") != std::string::npos);
  CHECK(glsl.find("const int kRepeatedEdges = 1;") != std::string::npos);
}

TEST_CASE("Lissage des textures : une texture répétée lit le bord opposé", "[render][smoothing]") {
  // Rouge partout, sauf la dernière colonne, bleue : elle ne touche la
  // première que si la texture se répète.
  Image striped = Flat();
  constexpr int kLastColumn = kSide - 1;
  for (int row = 0; row < kSide; ++row) {
    const auto first = static_cast<std::ptrdiff_t>(row * kSide + kLastColumn) *
                       static_cast<std::ptrdiff_t>(kBlue.size());
    std::copy(kBlue.begin(), kBlue.end(), striped.pixels.begin() + first);
  }
  using ro::render::TexelEdges;
  const glm::vec2 uv = UvAt(0, kEdgeRow, kAwayFromTheEdge);
  const auto clamped =
      SmoothedTexelReference(striped, uv, kMagnifiedFourTimes, 0.0F, TexelEdges::kClamped);
  const auto repeated =
      SmoothedTexelReference(striped, uv, kMagnifiedFourTimes, 0.0F, TexelEdges::kRepeated);
  CHECK(clamped[2] == Catch::Approx(0.0F));
  CHECK(repeated[2] > 0.0F);

  // Un tour de plus retombe au même point, lissage compris.
  const glm::vec2 one_turn_later = uv + glm::vec2(1.0F, 0.0F);
  for (const float strength : {0.0F, 1.0F}) {
    const auto here =
        SmoothedTexelReference(striped, uv, kMagnifiedFourTimes, strength, TexelEdges::kRepeated);
    const auto there = SmoothedTexelReference(striped, one_turn_later, kMagnifiedFourTimes,
                                              strength, TexelEdges::kRepeated);
    for (std::size_t channel = 0; channel < here.size(); ++channel) {
      CHECK(there[channel] == Catch::Approx(here[channel]));
    }
  }
}
