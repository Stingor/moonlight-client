// OÙ L'EAU DE PLUIE S'ACCUMULE : dans les creux, jamais en pente, et pas plus
// profond qu'une flaque.

#include "ro/render/puddle_map.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include <catch2/catch_test_macros.hpp>

namespace {

constexpr std::int32_t kSide = 120;

// Un sol carré dont `height_at` donne la hauteur, en points de la grille.
template <typename HeightAt>
ro::render::PuddleGround Ground(HeightAt height_at) {
  ro::render::PuddleGround ground;
  ground.columns = kSide;
  ground.rows = kSide;
  ground.row_zero_z = static_cast<float>(kSide) * ro::render::kPuddleSpacing;
  for (std::int32_t row = 0; row < kSide; ++row) {
    for (std::int32_t column = 0; column < kSide; ++column) {
      ground.height.push_back(height_at(column, row));
    }
  }
  return ground;
}

// La part du sol sous l'eau, et l'eau la plus profonde.
struct Wet {
  float share = 0.0F;
  float deepest = 0.0F;
};

Wet Measure(const ro::render::PuddleMap& map) {
  Wet wet;
  for (const float depth : map.depth) {
    wet.share += depth > 0.0F ? 1.0F : 0.0F;
    wet.deepest = std::max(wet.deepest, depth);
  }
  wet.share /= static_cast<float>(map.depth.size());
  return wet;
}

}  // namespace

TEST_CASE("une place plate a des flaques, une pente n'en a pas", "[puddle_map]") {
  const Wet flat = Measure(ro::render::FillPuddles(Ground([](auto, auto) { return 10.0F; })));
  // EN BONNE PART, et pas au seul creux le plus profond : toute la plaine n'est
  // qu'un bassin.
  CHECK(flat.share > 0.08F);
  CHECK(flat.share < 0.45F);
  CHECK(flat.deepest <= ro::render::kDeepestPuddle);

  // Une pente d'un pour deux : sa rugosité n'y creuse aucune cuvette.
  const Wet slope = Measure(ro::render::FillPuddles(Ground([](std::int32_t column, auto) {
    return static_cast<float>(column) * ro::render::kPuddleSpacing * 0.5F;
  })));
  CHECK(slope.share < 0.005F);
}

TEST_CASE("une fosse garde une flaque au fond, pas un lac", "[puddle_map]") {
  constexpr std::int32_t kMiddle = kSide / 2;
  const ro::render::PuddleMap map =
      ro::render::FillPuddles(Ground([](std::int32_t column, std::int32_t row) {
        const auto away =
            static_cast<float>(std::max(std::abs(column - kMiddle), std::abs(row - kMiddle)));
        return std::min(away * 2.0F, 40.0F);
      }));
  // La paroi reste au sec, bien sous le bord de la fosse.
  CHECK(map.depth[map.ground.IndexOf(kMiddle + 10, kMiddle)] == 0.0F);
  // Autour du fond, il y a de l'eau, et pas plus que d'une flaque.
  float deepest = 0.0F;
  for (std::int32_t row = kMiddle - 2; row <= kMiddle + 2; ++row) {
    for (std::int32_t column = kMiddle - 2; column <= kMiddle + 2; ++column) {
      deepest = std::max(deepest, map.depth[map.ground.IndexOf(column, row)]);
    }
  }
  CHECK(deepest > 0.0F);
  CHECK(deepest <= ro::render::kDeepestPuddle);
}

TEST_CASE("l'eau s'en va par un trou de la carte", "[puddle_map]") {
  // Un entonnoir large et peu profond, percé en son milieu : chaque point y a un
  // voisin plus bas que lui.
  constexpr std::int32_t kMiddle = kSide / 2;
  const auto funnel = [](bool pierced) {
    return Measure(ro::render::FillPuddles(Ground([pierced](std::int32_t column, std::int32_t row) {
      const auto away = static_cast<float>(std::abs(column - kMiddle) + std::abs(row - kMiddle));
      return pierced && away < 1.0F ? std::numeric_limits<float>::quiet_NaN() : away * 0.9F;
    })));
  };
  CHECK(funnel(false).share > 0.0F);
  CHECK(funnel(true).share == 0.0F);
}

TEST_CASE("le sol est rugueux de la même façon à chaque averse", "[puddle_map]") {
  CHECK(ro::render::GroundRoughness(123.0F, -45.0F) == ro::render::GroundRoughness(123.0F, -45.0F));
  CHECK(std::abs(ro::render::GroundRoughness(100.0F, 0.0F) -
                 ro::render::GroundRoughness(100.1F, 0.0F)) < 0.05F);
}
