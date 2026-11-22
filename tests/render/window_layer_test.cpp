// UN .act PEINT DANS UNE FENÊTRE : chaque calque par son coin, depuis le centre
// de la toile, à sa taille d'image et sans teinte.

#include "ro/render/window_layer.h"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "support/sprite_builder.h"

namespace {

constexpr std::int32_t kImageWidth = 5;
constexpr std::int32_t kImageHeight = 3;
constexpr std::int32_t kCanvasWidth = 10;
constexpr std::int32_t kCanvasHeight = 8;
constexpr std::uint8_t kPaintIndex = 1;
constexpr std::uint8_t kPaintRed = 200;

ro::formats::SprSprite BlockSprite() {
  ro::test_support::SprBuildOptions options;
  options.indexed.push_back(ro::test_support::SprIndexedFrameSpec{
      kImageWidth, kImageHeight,
      std::vector<std::uint8_t>(static_cast<std::size_t>(kImageWidth * kImageHeight),
                                kPaintIndex)});
  options.palette = {{0, 0, 0, 0}, {kPaintRed, 10, 10, 0}};
  auto sprite = ro::formats::SprSprite::Parse(ro::test_support::BuildSpr(options));
  REQUIRE(sprite.has_value());
  return std::move(*sprite);
}

ro::formats::ActAnimation OneLayer(const ro::test_support::ActLayerSpec& layer) {
  ro::test_support::ActFrameSpec frame;
  frame.layers = {layer};
  ro::test_support::ActBuildOptions options;
  options.actions.push_back(ro::test_support::ActActionSpec{{frame, frame}});
  auto animation = ro::formats::ActAnimation::Parse(ro::test_support::BuildAct(options));
  REQUIRE(animation.has_value());
  return std::move(*animation);
}

bool CoveredAt(const ro::formats::Image& image, std::int32_t x, std::int32_t y) {
  return image.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                       static_cast<std::size_t>(x)) *
                          4 +
                      3] != 0;
}

std::uint8_t RedAt(const ro::formats::Image& image, std::int32_t x, std::int32_t y) {
  return image.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                       static_cast<std::size_t>(x)) *
                      4];
}

}  // namespace

TEST_CASE("WindowLayer : un calque centré tombe par son coin, la moitié arrondie vers le haut",
          "[render][window_layer]") {
  ro::test_support::ActLayerSpec layer;
  layer.declared_width = kImageWidth;
  layer.declared_height = kImageHeight;
  const std::vector<ro::formats::Image> frames = ro::render::ComposeWindowAction(
      BlockSprite(), OneLayer(layer), 0, kCanvasWidth, kCanvasHeight);
  REQUIRE(frames.size() == 2);
  const ro::formats::Image& image = frames.front();
  REQUIRE(image.width == kCanvasWidth);
  REQUIRE(image.height == kCanvasHeight);
  // Coin en (5 − 3, 4 − 2) : de 2 à 6 en largeur, de 2 à 4 en hauteur.
  CHECK(CoveredAt(image, 2, 2));
  CHECK(CoveredAt(image, 6, 4));
  CHECK(RedAt(image, 4, 3) == kPaintRed);
  CHECK_FALSE(CoveredAt(image, 1, 2));
  CHECK_FALSE(CoveredAt(image, 7, 4));
  CHECK_FALSE(CoveredAt(image, 2, 1));
  CHECK_FALSE(CoveredAt(image, 2, 5));
}

TEST_CASE("WindowLayer : l'échelle déplace le coin, sans grandir l'image ni la teindre",
          "[render][window_layer]") {
  ro::test_support::ActLayerSpec layer;
  layer.declared_width = kImageWidth;
  layer.declared_height = kImageHeight;
  layer.scale_x = 2.0F;
  layer.offset_x = 4.0F;
  layer.tint = {0, 0, 0, 128};
  const std::vector<ro::formats::Image> frames = ro::render::ComposeWindowAction(
      BlockSprite(), OneLayer(layer), 0, kCanvasWidth, kCanvasHeight);
  REQUIRE_FALSE(frames.empty());
  const ro::formats::Image& image = frames.front();
  // (4 − 3 × 2) / 2 = −1 : le coin en 5 − 1 = 4, et cinq colonnes, de 4 à 8.
  CHECK_FALSE(CoveredAt(image, 3, 3));
  CHECK(CoveredAt(image, 4, 3));
  CHECK(CoveredAt(image, 8, 3));
  CHECK_FALSE(CoveredAt(image, 9, 3));
  CHECK(RedAt(image, 6, 3) == kPaintRed);
}

TEST_CASE("WindowLayer : ce qui dépasse de la toile est coupé, et une action absente est vide",
          "[render][window_layer]") {
  ro::test_support::ActLayerSpec layer;
  layer.declared_width = kImageWidth;
  layer.declared_height = kImageHeight;
  layer.offset_x = 6.0F;
  const ro::formats::SprSprite sprite = BlockSprite();
  const ro::formats::ActAnimation animation = OneLayer(layer);
  const std::vector<ro::formats::Image> frames =
      ro::render::ComposeWindowAction(sprite, animation, 0, kCanvasWidth, kCanvasHeight);
  REQUIRE_FALSE(frames.empty());
  // Le coin en 5 + 3 = 8 : deux colonnes restent, 8 et 9.
  CHECK(CoveredAt(frames.front(), 8, 3));
  CHECK(CoveredAt(frames.front(), 9, 3));
  CHECK_FALSE(CoveredAt(frames.front(), 7, 3));
  CHECK(ro::render::ComposeWindowAction(sprite, animation, 1, kCanvasWidth, kCanvasHeight).empty());
}
