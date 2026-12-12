// LES ÉTATS DE COSTUME ET LEURS EFFETS : quatorze couples, une hauteur et un
// décalage propres à chacun, et le décalage du chemin du fichier qui l'emporte.

#include "ro/render/stacked_effect.h"

#include <algorithm>

#include <catch2/catch_test_macros.hpp>

namespace {

constexpr std::uint16_t kMoonStarState = 718;
constexpr std::uint16_t kStrangeLightsState = 719;
constexpr std::uint16_t kFlowerSmokeState = 822;
constexpr std::uint16_t kMusicState = 779;
constexpr std::uint16_t kBlessingState = 10;
constexpr std::uint32_t kMoonStarEffect = 1034;
constexpr std::uint32_t kMusicHatEffect = 1079;
constexpr std::int32_t kStrangeLightsHeight = 5;
constexpr std::int32_t kFlowerSmokeHeight = -8;
constexpr float kNamedShift = 5.0F;
constexpr std::size_t kStackedStates = 14;

}  // namespace

TEST_CASE("Effets d'état de costume : chaque état nomme son effet", "[stacked_effect]") {
  REQUIRE(ro::render::StackedEffectTable().size() == kStackedStates);
  CHECK(std::ranges::is_sorted(ro::render::StackedEffectTable(), {},
                               &ro::render::StackedEffect::status_id));
  const auto moonstar = ro::render::StackedEffectFor(kMoonStarState);
  REQUIRE(moonstar.has_value());
  CHECK(moonstar->effect_id == kMoonStarEffect);
  CHECK(moonstar->height_units == 0);
  // Decoration of Music joue un effet qui ne porte pas son nom.
  const auto music = ro::render::StackedEffectFor(kMusicState);
  REQUIRE(music.has_value());
  CHECK(music->effect_id == kMusicHatEffect);
  // Un état ordinaire n'en fait porter aucun.
  CHECK_FALSE(ro::render::StackedEffectFor(kBlessingState).has_value());
}

TEST_CASE("Effets d'état de costume : la hauteur et le décalage de l'identifiant",
          "[stacked_effect]") {
  const auto flower = ro::render::StackedEffectFor(kFlowerSmokeState);
  REQUIRE(flower.has_value());
  const ro::render::HatAnchorRecipe low =
      ro::render::StackedStrAnchorRecipe(*flower, "efst_flowersmoke\\flowersmoke.str");
  CHECK(low.record_height == kFlowerSmokeHeight);
  CHECK(low.right_units == 0.0F);
  CHECK_FALSE(low.fixed_base);
  CHECK_FALSE(low.attached_head);

  const auto lights = ro::render::StackedEffectFor(kStrangeLightsState);
  REQUIRE(lights.has_value());
  CHECK(ro::render::StackedStrAnchorRecipe(*lights, "strangelights.str").record_height ==
        kStrangeLightsHeight);
  // Sans le nom dans le chemin, c'est le décalage de l'identifiant qui reste.
  CHECK(ro::render::StackedStrAnchorRecipe(*lights, "autre.str").right_units == kNamedShift);
  // Et le chemin donne le sien même à un identifiant qui n'en a pas.
  const auto moonstar = ro::render::StackedEffectFor(kMoonStarState);
  REQUIRE(moonstar.has_value());
  CHECK(ro::render::StackedStrAnchorRecipe(*moonstar, "superstar.str").right_units == kNamedShift);
  // Quand les deux diffèrent, c'est le chemin qui l'emporte.
  constexpr float kOwnShift = 8.0F;
  const ro::render::StackedEffect wider{.status_id = kMoonStarState, .right_units = kOwnShift};
  CHECK(ro::render::StackedStrAnchorRecipe(wider, "superstar.str").right_units == kNamedShift);
  CHECK(ro::render::StackedStrAnchorRecipe(wider, "autre.str").right_units == kOwnShift);
}
