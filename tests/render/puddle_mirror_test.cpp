// LE REFLET D'UN CORPS DANS UNE FLAQUE : il part du bas de ce que le corps montre, et
// se retourne sur l'eau devant lui.

#include "ro/render/puddle_mirror.h"

#include <cstddef>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ro/render/sprite_billboard.h"

using Catch::Approx;
using ro::render::PuddleFeet;

namespace {

constexpr std::int32_t kSide = 40;
constexpr float kMiddle = static_cast<float>(kSide) * ro::render::kPuddleSpacing * 0.5F;
constexpr float kWetGround = -6.0F;

// Un sol plat, mouillé partout, ou sec partout.
ro::render::PuddleMap Puddles(float depth) {
  ro::render::PuddleMap map;
  map.ground.columns = kSide;
  map.ground.rows = kSide;
  map.ground.row_zero_z = static_cast<float>(kSide) * ro::render::kPuddleSpacing;
  const auto count = static_cast<std::size_t>(kSide) * static_cast<std::size_t>(kSide);
  map.ground.height.assign(count, kWetGround);
  map.depth.assign(count, depth);
  return map;
}

ro::render::Camera LookingDown() {
  ro::render::Camera camera;
  camera.look_at = {kMiddle, kWetGround, kMiddle};
  return camera;
}

// Un corps dont les pieds descendent de `below` pixels sous son origine, et une cape
// qui pend plus bas.
ro::render::ComposedActor Body(float below) {
  const auto quad = [](float top, float bottom) {
    ro::render::SpriteQuad made;
    made.corners = {glm::vec2{-10.0F, top}, glm::vec2{10.0F, top}, glm::vec2{10.0F, bottom},
                    glm::vec2{-10.0F, bottom}};
    return made;
  };
  ro::render::ComposedActor body;
  body.quads = {quad(-60.0F, below), quad(-40.0F, below + 30.0F)};
  body.parts = {ro::render::ActorPart::kBody, ro::render::ActorPart::kGarment};
  return body;
}

// Le bas du premier calque, le corps.
float BottomOf(const ro::render::ComposedActor& body) { return body.quads[0].corners[2].y; }

}  // namespace

TEST_CASE("le reflet part du bas du corps, pas de son origine", "[puddle_mirror]") {
  const ro::render::Camera camera = LookingDown();
  const ro::render::ComposedActor sunk = Body(8.0F);
  const ro::render::ComposedActor level = Body(0.0F);
  ro::render::DrawnActor drawn;
  // Loin du centre de l'écran, où la visée n'est plus l'axe de la caméra.
  drawn.ground_position = {kMiddle - 30.0F, kWetGround, kMiddle + 40.0F};
  drawn.actor = &level;
  CHECK(glm::distance(ro::render::PaintedFoot(drawn, camera, 0.0F), drawn.ground_position) <
        0.001F);
  drawn.actor = &sunk;
  const glm::vec3 foot = ro::render::PaintedFoot(drawn, camera, 8.0F);
  CHECK(foot.y == Approx(kWetGround).margin(0.001));
  // LE POINT DU SOL QUE L'ŒIL VOIT au bas du sprite : sur la même ligne de visée.
  const ro::render::BillboardBasis basis = ro::render::MakeBillboardBasis(camera);
  const glm::vec3 seen = ro::render::BillboardPoint({0.0F, 8.0F}, drawn.ground_position, basis);
  const glm::vec3 to_seen = glm::normalize(seen - camera.Position());
  const glm::vec3 to_foot = glm::normalize(foot - camera.Position());
  CHECK(glm::distance(to_seen, to_foot) < 0.0001F);
}

TEST_CASE("un corps se mire dans la flaque devant lui, et un halo prend ses pieds",
          "[puddle_mirror]") {
  const ro::render::Camera camera = LookingDown();
  const ro::render::ComposedActor sunk = Body(8.0F);
  const ro::render::ComposedActor disc = Body(50.0F);
  ro::render::DrawnActor body;
  body.actor = &sunk;
  // Sur une marche, au-dessus de la flaque.
  body.ground_position = {kMiddle, kWetGround + 4.0F, kMiddle};
  ro::render::DrawnActor halo = body;
  halo.actor = &disc;

  const ro::render::PuddleMap wet = Puddles(0.2F);
  PuddleFeet feet(wet, camera, BottomOf);
  feet.Learn({&body, 1});
  const auto mirrored = feet.Of(body);
  REQUIRE(mirrored.has_value());
  CHECK(mirrored->water_level == kWetGround);
  const auto halo_mirrored = feet.Of(halo);
  REQUIRE(halo_mirrored.has_value());
  CHECK(halo_mirrored->foot == mirrored->foot);

  // LES PIEDS DANS L'EAU, le reflet les touche, même si le sol dessiné est un peu plus bas.
  ro::render::DrawnActor wading = body;
  wading.ground_position.y = kWetGround + 0.8F;
  const auto touching = PuddleFeet(wet, camera, BottomOf).Of(wading);
  REQUIRE(touching.has_value());
  CHECK(touching->water_level == touching->foot.y);

  const ro::render::PuddleMap dry = Puddles(0.0F);
  CHECK_FALSE(PuddleFeet(dry, camera, BottomOf).Of(body).has_value());
}
