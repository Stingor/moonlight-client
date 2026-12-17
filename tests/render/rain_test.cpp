// LE TEMPS QU'IL FAIT : ce que l'averse met à monter, ce que le sol met à
// sécher, et la vue de dessus qui dit ce que le ciel voit.

#include <algorithm>
#include <cstdint>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include "ro/render/rain_clock.h"
#include "ro/render/sky_cover_map.h"
#include "ro/render/snow_clock.h"
#include "ro/render/weather_fade.h"
#include "ro/render/weather_replay.h"

using Catch::Approx;

TEST_CASE("l'averse monte, mouille le sol, puis le sol sèche bien après elle", "[rain]") {
  ro::render::RainClock clock;
  clock.Advance(true, 1000);
  CHECK_FALSE(clock.active());
  clock.Advance(true, 1000 + static_cast<std::uint32_t>(ro::render::kRainRiseMs / 2.0F));
  CHECK(clock.strength() == Approx(0.5F));
  CHECK(clock.wetness() > 0.0F);
  CHECK(clock.wetness() < clock.strength());

  clock.Advance(true, 100000);
  CHECK(clock.puddles() == 1.0F);
  clock.Advance(false, 100000 + static_cast<std::uint32_t>(ro::render::kRainFallMs));
  CHECK(clock.strength() == 0.0F);
  CHECK(clock.wetness() > 0.8F);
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
  clock.Advance(true, 1000);
  clock.Advance(true, 101000);
  clock.Advance(false, 2000);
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

TEST_CASE("la neige tient, puis fond, et la pluie la chasse", "[rain]") {
  const auto ms = [](float value) { return static_cast<std::uint32_t>(value); };
  ro::render::SnowClock clock;
  clock.Advance(true, 0.0F, 1000);
  clock.Advance(true, 0.0F, 1000 + ms(ro::render::kSnowRiseMs));
  CHECK(clock.strength() == 1.0F);
  // Les flocons sont là bien avant le voile.
  CHECK(clock.cover() < 0.25F);
  clock.SettleInSnow(100000);
  CHECK(clock.cover() == 1.0F);

  ro::render::SnowClock dry = clock;
  ro::render::SnowClock rained = clock;
  dry.Advance(false, 0.0F, 100000 + ms(ro::render::kSnowFallMs));
  rained.Advance(false, 0.0F, 100000 + ms(ro::render::kSnowFallMs));
  const std::uint32_t later = 100000 + ms(ro::render::kSnowFallMs + ro::render::kSnowMeltMs / 4.0F);
  dry.Advance(false, 0.0F, later);
  rained.Advance(false, 1.0F, later);
  CHECK(dry.cover() > 0.4F);
  CHECK(rained.cover() == 0.0F);
  dry.Advance(false, 0.0F, later + ms(ro::render::kSnowMeltMs));
  CHECK_FALSE(dry.active());
}

TEST_CASE("le voile monte sans à-coup, et le sol est nu moins d'une minute après la neige",
          "[snow]") {
  constexpr std::uint32_t kFrameMs = 100;
  ro::render::SnowClock clock;
  std::uint32_t now_ms = 1000;
  float highest_step = 0.0F;
  for (; now_ms < 200000; now_ms += kFrameMs) {
    const float before = clock.cover();
    clock.Advance(true, 0.0F, now_ms);
    highest_step = std::max(highest_step, clock.cover() - before);
  }
  CHECK(clock.cover() == 1.0F);
  CHECK(highest_step < 0.002F);
  const std::uint32_t stopped_ms = now_ms;
  while (clock.active() && now_ms < stopped_ms + 60000) {
    clock.Advance(false, 0.0F, now_ms);
    now_ms += kFrameMs;
  }
  CHECK_FALSE(clock.active());
}

TEST_CASE("qui arrive sous une vieille neige voit le sol de ceux qui l'ont vue tomber",
          "[snow][rain]") {
  constexpr std::uint32_t kFrameMs = 100;
  constexpr std::uint32_t kSnowedMs = 60000;
  ro::render::RainClock rain;
  ro::render::SnowClock witness;
  for (std::uint32_t now_ms = 0; now_ms <= kSnowedMs; now_ms += kFrameMs) {
    witness.Advance(true, 0.0F, now_ms);
  }
  ro::render::SnowClock newcomer;
  ro::render::ReplayWeather(0, kSnowedMs, 900000, rain, newcomer);
  CHECK(newcomer.cover() == Approx(witness.cover()).margin(0.01));
  CHECK_FALSE(rain.active());
  // DEUX ANNONCES DU MÊME TEMPS ne s'additionnent pas.
  ro::render::ReplayWeather(0, kSnowedMs, 900000, rain, newcomer);
  CHECK(newcomer.cover() == Approx(witness.cover()).margin(0.01));
  // Et l'horloge continue de là, sans bond.
  const float before = newcomer.cover();
  newcomer.Advance(true, 0.0F, 900000 + kFrameMs);
  CHECK(newcomer.cover() - before < 0.002F);

  ro::render::ReplayWeather(3600000, 3600000, 900000, rain, newcomer);
  CHECK(rain.puddles() == 1.0F);
  // Sous une pluie aussi vieille qu'elle, la neige ne tient pas.
  CHECK(newcomer.cover() == 0.0F);
  // La pluie a cessé, il neige encore : les flaques restent, elles sécheront.
  ro::render::ReplayWeather(0, kSnowedMs, 900000, rain, newcomer);
  CHECK(rain.puddles() == 1.0F);
}

TEST_CASE("un temps appris après coup se fond, et ne se montre pas d'un bloc", "[snow][rain]") {
  const ro::render::WeatherShown bare;
  const ro::render::WeatherShown white{.snowfall = 1.0F, .snow_cover = 0.8F};
  ro::render::WeatherFade fade;
  CHECK(fade.At(white, 1000).snow_cover == 0.8F);
  fade.StartFrom(bare, 1000);
  CHECK(fade.At(white, 1000).snow_cover == 0.0F);
  const float half = fade.At(white, 1000 + ro::render::kWeatherFadeMs / 2).snow_cover;
  CHECK(half == Approx(0.4F).margin(0.01));
  CHECK(fade.At(white, 1000 + ro::render::kWeatherFadeMs).snow_cover == 0.8F);
  // Redire le même temps ne fait rien bouger.
  fade.StartFrom(white, 5000);
  CHECK(fade.At(white, 5300).snow_cover == Approx(0.8F));
}
