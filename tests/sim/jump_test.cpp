// LE SAUT COSMÉTIQUE : une parabole fermée, qui ne déplace personne.

#include "ro/sim/jump.h"

#include <cmath>
#include <cstdint>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ro/sim/actor.h"
#include "ro/sim/world.h"

using Catch::Approx;
using ro::sim::JumpLiftAt;
using ro::sim::JumpStretch;
using ro::sim::JumpStretchAt;
using ro::sim::kJumpCrestMs;
using ro::sim::kJumpCrestUnits;
using ro::sim::kJumpCrouchMs;
using ro::sim::kJumpDurationMs;
using ro::sim::kJumpTouchdownMs;

namespace {

constexpr std::uint32_t kAcolyteId = 2'000'101;
constexpr std::uint32_t kJumpMs = 5'000;

[[nodiscard]] ro::sim::World WorldWithAcolyte() {
  ro::sim::World world;
  ro::sim::Actor acolyte;
  acolyte.id = kAcolyteId;
  acolyte.kind = ro::sim::ActorKind::kPlayer;
  acolyte.position = ro::sim::CellPosition{40, 50, 0};
  world.Spawn(acolyte);
  return world;
}

}  // namespace

TEST_CASE("Saut : l'arc part du sol, culmine au milieu et retombe au sol", "[sim][jump]") {
  ro::sim::World world = WorldWithAcolyte();
  REQUIRE(world.RecordJump(kAcolyteId, kJumpMs));
  const ro::sim::Actor& acolyte = *world.Find(kAcolyteId);

  CHECK(JumpLiftAt(acolyte, kJumpMs) == 0.0F);
  // Tassé, il ne quitte pas encore le sol.
  CHECK(JumpLiftAt(acolyte, kJumpMs + kJumpCrouchMs) == 0.0F);
  CHECK(JumpLiftAt(acolyte, kJumpMs + kJumpCrestMs) == Approx(kJumpCrestUnits));
  // Symétrique autour du sommet : la montée et la descente prennent le même temps.
  constexpr std::uint32_t kQuarterArcMs = (kJumpTouchdownMs - kJumpCrouchMs) / 4;
  CHECK(JumpLiftAt(acolyte, kJumpMs + kJumpCrestMs - kQuarterArcMs) ==
        Approx(JumpLiftAt(acolyte, kJumpMs + kJumpCrestMs + kQuarterArcMs)));
  // Il touche le sol avant la fin du saut, et y amortit sa réception.
  CHECK(JumpLiftAt(acolyte, kJumpMs + kJumpTouchdownMs) == 0.0F);
  CHECK(JumpLiftAt(acolyte, kJumpMs + kJumpDurationMs) == 0.0F);
  // 🔴 LA CASE NE BOUGE PAS : le saut est purement cosmétique.
  CHECK(acolyte.position == ro::sim::CellPosition{40, 50, 0});
}

TEST_CASE("Saut : le corps se tasse, s'étire en l'air et s'écrase à la réception", "[sim][jump]") {
  ro::sim::World world = WorldWithAcolyte();
  const ro::sim::Actor& acolyte = *world.Find(kAcolyteId);
  // Hors d'un saut, aucune déformation.
  CHECK(JumpStretchAt(acolyte, kJumpMs).height_scale == 1.0F);
  REQUIRE(world.RecordJump(kAcolyteId, kJumpMs));

  const JumpStretch start = JumpStretchAt(acolyte, kJumpMs);
  CHECK(start.height_scale == Approx(1.0F));
  CHECK(start.width_scale == Approx(1.0F));

  const ro::sim::JumpShape game;

  // Au décollage, tassé ET élargi.
  const JumpStretch crouched = JumpStretchAt(acolyte, kJumpMs + kJumpCrouchMs);
  CHECK(crouched.height_scale == Approx(game.crouch_height));
  CHECK(crouched.width_scale > 1.0F);

  // En poussant, étiré ET affiné.
  const JumpStretch pushed = JumpStretchAt(acolyte, kJumpMs + kJumpCrouchMs + game.push_ms);
  CHECK(pushed.height_scale == Approx(game.push_height));
  CHECK(pushed.width_scale < 1.0F);

  // Au sommet, sa forme.
  CHECK(JumpStretchAt(acolyte, kJumpMs + kJumpCrestMs).height_scale == Approx(1.0F));

  // En retombant, étiré ; à l'impact, écrasé.
  CHECK(JumpStretchAt(acolyte, kJumpMs + kJumpTouchdownMs - 1).height_scale > 1.0F);
  CHECK(JumpStretchAt(acolyte, kJumpMs + kJumpTouchdownMs + game.impact_ms).height_scale ==
        Approx(game.landing_height));

  // Il se redresse à la fin : la forme est continue avec celle d'après le saut.
  CHECK(JumpStretchAt(acolyte, kJumpMs + kJumpDurationMs - 1).height_scale ==
        Approx(1.0F).margin(0.01F));
  CHECK(JumpStretchAt(acolyte, kJumpMs + kJumpDurationMs).height_scale == 1.0F);
}

TEST_CASE("Saut : l'ombre rétrécit avec la hauteur, et seulement en l'air", "[sim][jump]") {
  ro::sim::World world = WorldWithAcolyte();
  REQUIRE(world.RecordJump(kAcolyteId, kJumpMs));
  const ro::sim::Actor& acolyte = *world.Find(kAcolyteId);

  CHECK(JumpStretchAt(acolyte, kJumpMs + kJumpCrouchMs / 2).shadow_scale == 1.0F);
  CHECK(JumpStretchAt(acolyte, kJumpMs + kJumpCrestMs).shadow_scale ==
        Approx(1.0F - ro::sim::JumpShape().shadow_shrink_at_crest));
  CHECK(JumpStretchAt(acolyte, kJumpMs + kJumpTouchdownMs).shadow_scale == 1.0F);
}

TEST_CASE("Saut : en l'air, un second saut ne relance pas l'arc", "[sim][jump]") {
  ro::sim::World world = WorldWithAcolyte();
  REQUIRE(world.RecordJump(kAcolyteId, kJumpMs));
  CHECK_FALSE(world.RecordJump(kAcolyteId, kJumpMs + kJumpDurationMs / 2));
  CHECK(*world.Find(kAcolyteId)->jump_since_ms == kJumpMs);
  // Retombé, il peut repartir.
  CHECK(world.RecordJump(kAcolyteId, kJumpMs + kJumpDurationMs));
}

TEST_CASE("Saut : un inconnu ne saute pas", "[sim][jump]") {
  ro::sim::World world;
  CHECK_FALSE(world.RecordJump(kAcolyteId, kJumpMs));
}

TEST_CASE("Saut : la réannonce d'un pas garde le saut en cours", "[sim][jump]") {
  // 🔴 LE SERVEUR RÉANNONCE L'ACTEUR À CHAQUE PAS : sans la garde de `Spawn`,
  // sauter en marchant retomberait au sol au premier pas.
  ro::sim::World world = WorldWithAcolyte();
  REQUIRE(world.RecordJump(kAcolyteId, kJumpMs));
  ro::sim::Actor announced;
  announced.id = kAcolyteId;
  announced.kind = ro::sim::ActorKind::kPlayer;
  announced.position = ro::sim::CellPosition{41, 50, 0};
  world.Spawn(announced);
  CHECK(JumpLiftAt(*world.Find(kAcolyteId), kJumpMs + kJumpCrestMs) == Approx(kJumpCrestUnits));
}

TEST_CASE("Saut : une forme réglée change l'arc et la déformation", "[sim][jump]") {
  ro::sim::World world = WorldWithAcolyte();
  REQUIRE(world.RecordJump(kAcolyteId, kJumpMs));
  const ro::sim::Actor& acolyte = *world.Find(kAcolyteId);

  constexpr std::uint32_t kLandingMs = 100;
  ro::sim::JumpShape shape;
  shape.crest_units = kJumpCrestUnits * 2.0F;
  shape.crouch_ms = 0;
  shape.landing_ms = kLandingMs;
  // Sans tassement, l'arc part de zéro et culmine au milieu du temps en l'air.
  constexpr std::uint32_t kCrestMs = (kJumpDurationMs - kLandingMs) / 2;
  CHECK(JumpLiftAt(acolyte, kJumpMs + kCrestMs, shape) == Approx(shape.crest_units));
  // Et il pousse dès le départ.
  CHECK(JumpStretchAt(acolyte, kJumpMs + 1, shape).height_scale > 1.0F);
  // L'ombre perd la même part au sommet, quelle que soit la hauteur de l'arc.
  CHECK(JumpStretchAt(acolyte, kJumpMs + kCrestMs, shape).shadow_scale ==
        Approx(1.0F - shape.shadow_shrink_at_crest));
}

TEST_CASE("Saut : une forme déréglée garde des phases dans l'ordre", "[sim][jump]") {
  ro::sim::World world = WorldWithAcolyte();
  REQUIRE(world.RecordJump(kAcolyteId, kJumpMs));
  const ro::sim::Actor& acolyte = *world.Find(kAcolyteId);

  // Des temps qui ne tiennent pas dans le saut, et des phases nulles.
  ro::sim::JumpShape shape;
  shape.crouch_ms = kJumpDurationMs;
  shape.landing_ms = 0;
  shape.push_ms = kJumpDurationMs;
  shape.impact_ms = 0;
  for (std::uint32_t elapsed_ms = 0; elapsed_ms <= kJumpDurationMs; ++elapsed_ms) {
    const JumpStretch stretch = JumpStretchAt(acolyte, kJumpMs + elapsed_ms, shape);
    const float lift = JumpLiftAt(acolyte, kJumpMs + elapsed_ms, shape);
    REQUIRE(std::isfinite(stretch.height_scale));
    REQUIRE(std::isfinite(stretch.width_scale));
    REQUIRE(std::isfinite(lift));
    REQUIRE(lift >= 0.0F);
  }
  // Il reste un arc en l'air.
  CHECK(JumpLiftAt(acolyte, kJumpMs + kJumpDurationMs / 2, shape) > 0.0F);
}
