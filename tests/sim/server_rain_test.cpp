// LA PLUIE DU SERVEUR, lue sur le joueur.

#include <cstdint>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/map_weather.h"
#include "ro/sim/world.h"

TEST_CASE("il pleut du jour où le serveur l'annonce au joueur jusqu'à ce qu'il le retire",
          "[server_rain]") {
  constexpr std::uint32_t kPlayer = 2000001;
  constexpr std::uint32_t kOther = 2000002;
  constexpr std::uint32_t kStartedMs = 4200;
  ro::sim::World world;
  CHECK_FALSE(ro::sim::RainSince(world).has_value());

  world.set_player_id(kPlayer);
  for (const std::uint32_t id : {kPlayer, kOther}) {
    ro::sim::Actor actor;
    actor.id = id;
    world.Spawn(actor);
  }
  CHECK_FALSE(ro::sim::RainSince(world).has_value());
  // L'effet d'un autre n'est pas le temps qu'il fait.
  REQUIRE(world.RecordLastingEffect(kOther, ro::sim::kRainWeatherEffect, kStartedMs));
  CHECK_FALSE(ro::sim::RainSince(world).has_value());

  REQUIRE(world.RecordLastingEffect(kPlayer, ro::sim::kRainWeatherEffect, kStartedMs));
  CHECK(ro::sim::RainSince(world) == kStartedMs);
  REQUIRE(world.RemoveEffect(kPlayer, ro::sim::kRainWeatherEffect));
  CHECK_FALSE(ro::sim::RainSince(world).has_value());
}
