// LE TEMPS QU'IL FAIT : ce que l'averse met à monter, ce que le sol met à
// sécher, et la vue de dessus qui dit ce que le ciel voit.

#include <cstdint>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include "ro/render/rain_clock.h"
#include "ro/render/sky_cover_map.h"

using Catch::Approx;

TEST_CASE("l'averse monte, mouille le sol, puis le sol sèche bien après elle", "[rain]") {
  ro::render::RainClock clock;
  clock.Advance(true, 1000);
  CHECK_FALSE(clock.active());
  clock.Advance(true, 1000 + static_cast<std::uint32_t>(ro::render::kRainRiseMs / 2.0F));
  CHECK(clock.strength() == Approx(0.5F));
  CHECK(clock.wetness() > 0.0F);
  CHECK(clock.wetness() < clock.strength());

  clock.SettleInRain(100000);
  clock.Advance(false, 100000 + static_cast<std::uint32_t>(ro::render::kRainFallMs));
  CHECK(clock.strength() == 0.0F);
  CHECK(clock.wetness() > 0.9F);
  CHECK(clock.active());
  clock.Advance(false, 110000 + static_cast<std::uint32_t>(ro::render::kDryingMs));
  CHECK(clock.wetness() == 0.0F);
  // LES FLAQUES SURVIVENT AU SOL MOUILLÉ.
  CHECK(clock.puddles() > 0.0F);
  CHECK(clock.active());
  clock.Advance(false, 120000 + static_cast<std::uint32_t>(ro::render::kPuddleDryMs));
  CHECK_FALSE(clock.active());
}

TEST_CASE("une horloge qui recule ne change pas le temps", "[rain]") {
  ro::render::RainClock clock;
  clock.SettleInRain(5000);
  clock.Advance(false, 1000);
  CHECK(clock.strength() == 1.0F);
  CHECK(clock.wetness() == 1.0F);
}

TEST_CASE("un temps sec laisse sa lumière à la carte", "[rain]") {
  CHECK(ro::render::RainSkyTint(0.0F) == glm::vec3(1.0F));
  const glm::vec3 storm = ro::render::RainSkyTint(1.0F);
  CHECK(storm.r < storm.b);
  CHECK(storm.b < 1.0F);
}

TEST_CASE("vue du ciel, la surface la plus haute est la plus proche", "[rain]") {
  const ro::render::SkyCoverFrame frame{
      .center = {100.0F, -40.0F}, .lowest = -20.0F, .height_span = 200.0F};
  const glm::mat4 from_above = ro::render::SkyCoverProjection(frame);
  const auto project = [&from_above](float x, float y, float z) {
    const glm::vec4 clip = from_above * glm::vec4(x, y, z, 1.0F);
    return glm::vec3(clip) / clip.w;
  };
  const glm::vec3 ground = project(100.0F, -20.0F, -40.0F);
  CHECK(ground.x == Approx(0.0F).margin(0.0001));
  CHECK(ground.y == Approx(0.0F).margin(0.0001));
  CHECK(ground.z == Approx(1.0F));
  CHECK(project(100.0F, 180.0F, -40.0F).z == Approx(-1.0F));
  // Les bords du carré, et le sens des deux axes.
  CHECK(project(100.0F + ro::render::kSkyCoverHalfSide, 0.0F, -40.0F).x == Approx(1.0F));
  CHECK(project(100.0F, 0.0F, -40.0F + ro::render::kSkyCoverHalfSide).y == Approx(1.0F));
}
