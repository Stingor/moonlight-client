#include "ro/render/tilt_shift.h"

#include <cmath>
#include <cstddef>
#include <string>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

namespace {

using ro::render::TiltShiftImage;
using ro::render::TiltShiftRadiusPixels;
using ro::render::TiltShiftReference;
namespace tilt_shift = ro::render::tilt_shift;

constexpr int kWidth = 32;
constexpr int kHeight = 540;
constexpr float kHeightPixels = static_cast<float>(kHeight);
// Un écart de couleur que l'arrondi d'un flottant n'explique pas.
constexpr float kExact = 1e-5F;

// Des colonnes d'un pixel, noires et blanches tour à tour : le flou
// horizontal les mêle, le vertical n'y change rien.
TiltShiftImage Stripes() {
  TiltShiftImage image{.width = kWidth, .height = kHeight, .texels = {}};
  image.texels.resize(static_cast<std::size_t>(kWidth * kHeight));
  for (int row = 0; row < kHeight; ++row) {
    for (int column = 0; column < kWidth; ++column) {
      image.texels[static_cast<std::size_t>(row * kWidth + column)] =
          glm::vec3(static_cast<float>(column % 2));
    }
  }
  return image;
}

float RedAt(const TiltShiftImage& image, int column, int row) {
  return image.texels[static_cast<std::size_t>(row * kWidth + column)].r;
}

// L'écart entre deux colonnes voisines, loin des bords.
float ContrastAt(const TiltShiftImage& image, int row) {
  constexpr int kMiddle = kWidth / 2;
  return std::abs(RedAt(image, kMiddle, row) - RedAt(image, kMiddle + 1, row));
}

// La rangée dont le milieu tombe à cette part de la hauteur.
int RowAt(float share) { return static_cast<int>(share * kHeightPixels); }

}  // namespace

TEST_CASE("La bande nette reste l'image même", "[tilt_shift]") {
  const TiltShiftImage stripes = Stripes();
  const TiltShiftImage blurred = TiltShiftReference(stripes, 1.0F);
  const int focus = RowAt(tilt_shift::kFocusRow);
  for (int column = 0; column < kWidth; ++column) {
    CHECK(std::abs(RedAt(blurred, column, focus) - RedAt(stripes, column, focus)) < kExact);
  }
}

TEST_CASE("Sans intensité, rien ne change", "[tilt_shift]") {
  const TiltShiftImage stripes = Stripes();
  const TiltShiftImage blurred = TiltShiftReference(stripes, 0.0F);
  for (std::size_t rank = 0; rank < stripes.texels.size(); ++rank) {
    CHECK(std::abs(blurred.texels[rank].r - stripes.texels[rank].r) < kExact);
  }
}

TEST_CASE("Le flou grandit en s'éloignant de la bande", "[tilt_shift]") {
  const TiltShiftImage blurred = TiltShiftReference(Stripes(), 1.0F);
  // Une rangée au bord de la bande, une dans la rampe, une au bout.
  const float near = ContrastAt(blurred, RowAt(tilt_shift::kFocusRow - tilt_shift::kSharpHalfBand));
  const float middle = ContrastAt(
      blurred,
      RowAt(tilt_shift::kFocusRow - tilt_shift::kSharpHalfBand - tilt_shift::kRampShare / 2.0F));
  const float edge = ContrastAt(blurred, 0);
  CHECK(near > middle);
  CHECK(middle > edge);
  // Au bout, les colonnes se fondent presque en un gris.
  constexpr float kBlended = 0.2F;
  CHECK(edge < kBlended);
}

TEST_CASE("Le flou garde la lumière d'une image unie", "[tilt_shift]") {
  TiltShiftImage plain{.width = kWidth, .height = kHeight, .texels = {}};
  constexpr float kGrey = 0.6F;
  plain.texels.assign(static_cast<std::size_t>(kWidth * kHeight), glm::vec3(kGrey));
  const TiltShiftImage blurred = TiltShiftReference(plain, 1.0F);
  for (const glm::vec3& texel : blurred.texels) {
    CHECK(std::abs(texel.r - kGrey) < kExact);
  }
}

TEST_CASE("Le rayon : nul au milieu, plein au bout, moitié à mi-intensité", "[tilt_shift]") {
  const float full = tilt_shift::kFullRadiusShare * kHeightPixels;
  CHECK(TiltShiftRadiusPixels(tilt_shift::kFocusRow, kHeightPixels, 1.0F) == 0.0F);
  CHECK(TiltShiftRadiusPixels(0.0F, kHeightPixels, 1.0F) == Catch::Approx(full));
  CHECK(TiltShiftRadiusPixels(1.0F, kHeightPixels, 1.0F) == Catch::Approx(full));
  CHECK(TiltShiftRadiusPixels(0.0F, kHeightPixels, 0.5F) == Catch::Approx(full / 2.0F));
}

TEST_CASE("Les poids d'un axe se somment à un", "[tilt_shift]") {
  float sum = tilt_shift::kTapWeights[0];
  for (std::size_t reach = 1; reach < tilt_shift::kTapWeights.size(); ++reach) {
    sum += 2.0F * tilt_shift::kTapWeights[reach];
  }
  CHECK(sum == Catch::Approx(1.0F));
}

TEST_CASE("Le nuanceur reçoit les constantes du témoin", "[tilt_shift]") {
  const std::string glsl = ro::render::TiltShiftGlsl();
  CHECK(glsl.find("const int kTapReach = 4;") != std::string::npos);
  CHECK(glsl.find("const float kTapWeights[5]") != std::string::npos);
  CHECK(glsl.find("TiltShiftBlurredAt") != std::string::npos);
}
