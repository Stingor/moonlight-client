#include <cstdint>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/world.h"

using ro::sim::Actor;
using ro::sim::ActorKind;
using ro::sim::CellMovement;
using ro::sim::CellPosition;
using ro::sim::Strike;
using ro::sim::World;

namespace {

constexpr std::uint32_t kWalkerId = 160'002;
constexpr std::uint32_t kStrikerId = 160'001;
constexpr std::uint16_t kMsPerCell = 200;
constexpr std::uint32_t kWalkStartMs = 1000;
// Une blessure qui dure : sans elle, le coup ne fait pas broncher.
constexpr std::uint32_t kHurtMotionMs = 288;

// Vers l'est, cinq cases, une case toutes les deux cents millisecondes.
const CellMovement kEast{CellPosition{10, 10, 0}, CellPosition{15, 10, 0}, 8, 8};

// Un monde où l'instant d'impact est la durée d'attaque du coup : de quoi le
// choisir dans chaque essai.
World WalkingWorld() {
  World world;
  world.SetStrikeLanding(
      [](const World& /*world*/, const Strike& strike) { return strike.attack_motion_ms; });
  Actor walker;
  walker.id = kWalkerId;
  walker.kind = ActorKind::kPlayer;
  walker.position = CellPosition{10, 10, 0};
  walker.speed_ms_per_cell = kMsPerCell;
  world.Spawn(walker);
  Actor striker;
  striker.id = kStrikerId;
  striker.kind = ActorKind::kMonster;
  striker.position = CellPosition{20, 10, 0};
  world.Spawn(striker);
  REQUIRE(world.StartMoving(kWalkerId, kEast, kWalkStartMs));
  return world;
}

Strike BlowAt(std::uint32_t arrived_ms, std::uint32_t lands_after_ms) {
  Strike strike;
  strike.attacker = kStrikerId;
  strike.target = kWalkerId;
  strike.started_ms = arrived_ms;
  strike.attack_motion_ms = lands_after_ms;
  strike.hurt_motion_ms = kHurtMotionMs;
  strike.flinches = true;
  return strike;
}

}  // namespace

TEST_CASE("Broncher : la marche se coupe quand le coup TOUCHE, pas quand il arrive",
          "[sim][world][flinch]") {
  // Le serveur applique les dégâts une durée d'attaque après les avoir annoncés,
  // et arrête la marche à cet instant. Couper dès l'arrivée laissait la cible
  // plusieurs cases en arrière du serveur.
  World world = WalkingWorld();
  REQUIRE(world.RecordStrike(BlowAt(1100, 300)));
  CHECK(world.Find(kWalkerId)->movement.has_value());
  world.LandFlinchHalts(1300);
  CHECK(world.Find(kWalkerId)->movement.has_value());

  // Le battement arrive après l'impact : l'arrêt se juge à l'impact, deux cases
  // faites, et non au battement, qui en verrait trois.
  world.LandFlinchHalts(1600);
  const Actor* stopped = world.Find(kWalkerId);
  CHECK_FALSE(stopped->movement.has_value());
  CHECK(stopped->position.x == 12);
  CHECK(stopped->position.y == 10);
}

TEST_CASE("Broncher : la marche en cours à l'impact s'arrête, même partie après le coup",
          "[sim][world][flinch]") {
  World world = WalkingWorld();
  REQUIRE(world.RecordStrike(BlowAt(1100, 300)));
  // Une nouvelle marche, partie de la case 10 entre l'arrivée et l'impact.
  REQUIRE(world.StartMoving(kWalkerId, kEast, 1200));
  world.LandFlinchHalts(1400);
  const Actor* stopped = world.Find(kWalkerId);
  CHECK_FALSE(stopped->movement.has_value());
  CHECK(stopped->position.x == 11);
}

TEST_CASE("Broncher : une marche partie après l'impact continue", "[sim][world][flinch]") {
  World world = WalkingWorld();
  REQUIRE(world.RecordStrike(BlowAt(1100, 300)));
  REQUIRE(world.StartMoving(kWalkerId, kEast, 1500));
  world.LandFlinchHalts(1600);
  CHECK(world.Find(kWalkerId)->movement.has_value());
}

TEST_CASE("Broncher : de deux coups en attente, le premier à toucher arrête",
          "[sim][world][flinch]") {
  World world = WalkingWorld();
  REQUIRE(world.RecordStrike(BlowAt(1100, 500)));
  REQUIRE(world.RecordStrike(BlowAt(1200, 200)));
  world.LandFlinchHalts(1400);
  const Actor* stopped = world.Find(kWalkerId);
  CHECK_FALSE(stopped->movement.has_value());
  CHECK(stopped->position.x == 12);
  // Le second coup tombe ensuite sur une marche déjà coupée.
  world.LandFlinchHalts(1700);
  CHECK(world.Find(kWalkerId)->position.x == 12);
}

TEST_CASE("Broncher : un coup encaissé ne met rien en attente", "[sim][world][flinch]") {
  World world = WalkingWorld();
  Strike endured = BlowAt(1100, 300);
  endured.flinches = false;
  REQUIRE(world.RecordStrike(endured));
  world.LandFlinchHalts(1600);
  CHECK(world.Find(kWalkerId)->movement.has_value());
}

TEST_CASE("Broncher : sans instant d'impact, le coup arrête à son arrivée",
          "[sim][world][flinch]") {
  World world = WalkingWorld();
  // Un instant nul est celui que rend `app` quand l'auteur n'a pas de tenue.
  REQUIRE(world.RecordStrike(BlowAt(1400, 0)));
  const Actor* stopped = world.Find(kWalkerId);
  CHECK_FALSE(stopped->movement.has_value());
  CHECK(stopped->position.x == 12);
}

TEST_CASE("Broncher : un changement de carte oublie les arrêts en attente",
          "[sim][world][flinch]") {
  World world = WalkingWorld();
  REQUIRE(world.RecordStrike(BlowAt(1100, 300)));
  world.Clear();
  Actor walker;
  walker.id = kWalkerId;
  walker.position = CellPosition{10, 10, 0};
  walker.speed_ms_per_cell = kMsPerCell;
  world.Spawn(walker);
  REQUIRE(world.StartMoving(kWalkerId, kEast, kWalkStartMs));
  world.LandFlinchHalts(1600);
  CHECK(world.Find(kWalkerId)->movement.has_value());
}
