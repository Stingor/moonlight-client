#include "ro/render/water_ripples.h"

#include <cmath>
#include <cstdint>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ro/render/sprite_renderer.h"
#include "ro/render/water_depth_map.h"

using ro::render::ComposedActor;
using ro::render::DrawnActor;
using ro::render::kMaxWaterRipples;
using ro::render::kRippleAirborneLiftPixels;
using ro::render::kRippleIdleIntervalMs;
using ro::render::kRippleLifetimeMs;
using ro::render::kRippleTrailStep;
using ro::render::kWaterDepthSpacing;
using ro::render::PaintedLiftPixels;
using ro::render::SpriteQuad;
using ro::render::WaterDepthAt;
using ro::render::WaterDepthMap;
using ro::render::WaterRipples;

namespace {

constexpr std::int32_t kGridSide = 40;
constexpr float kDeep = 6.0F;
constexpr float kDryDepth = -3.0F;
// La moitié gauche de la grille est sous l'eau, la droite est sèche.
constexpr std::int32_t kShoreColumn = kGridSide / 2;
constexpr std::uint32_t kFrameMs = 16;

// La rangée zéro tombe en Z = 0 : la rangée j est en Z = −j × pas.
WaterDepthMap HalfFlooded() {
  WaterDepthMap map;
  map.columns = kGridSide;
  map.rows = kGridSide;
  map.row_zero_z = 0.0F;
  map.depth.resize(static_cast<std::size_t>(kGridSide) * kGridSide);
  for (std::int32_t j = 0; j < kGridSide; ++j) {
    for (std::int32_t i = 0; i < kGridSide; ++i) {
      map.depth[map.IndexOf(i, j)] = i < kShoreColumn ? kDeep : kDryDepth;
    }
  }
  return map;
}

// Un point du monde au milieu de la moitié noyée, ou de la sèche.
constexpr float kWetX = kWaterDepthSpacing * static_cast<float>(kShoreColumn / 2);
constexpr float kDryX = kWaterDepthSpacing * static_cast<float>(kShoreColumn + kShoreColumn / 2);
constexpr float kMiddleZ = -kWaterDepthSpacing * static_cast<float>(kGridSide / 2);

DrawnActor BodyAt(const ComposedActor& body, float x, float z) {
  DrawnActor drawn;
  drawn.actor = &body;
  drawn.ground_position = glm::vec3(x, 0.0F, z);
  return drawn;
}

// Un corps d'un seul calque, sans provenance — il compte donc comme peint —,
// dont le bas tombe à `lift` pixels au-dessus des pieds.
ComposedActor BodyLifted(float lift) {
  constexpr float kHeight = 40.0F;
  constexpr float kHalfWidth = 10.0F;
  SpriteQuad quad;
  quad.corners = {glm::vec2(-kHalfWidth, -lift - kHeight), glm::vec2(kHalfWidth, -lift - kHeight),
                  glm::vec2(kHalfWidth, -lift), glm::vec2(-kHalfWidth, -lift)};
  ComposedActor body;
  body.quads.push_back(quad);
  return body;
}

}  // namespace

TEST_CASE("le bas de ce qu'un corps peint se mesure depuis ses pieds", "[water_ripples]") {
  CHECK(PaintedLiftPixels(BodyLifted(12.0F)) == Catch::Approx(12.0F));
  CHECK(PaintedLiftPixels(BodyLifted(-3.0F)) == Catch::Approx(-3.0F));
  CHECK_FALSE(PaintedLiftPixels(ComposedActor()).has_value());
}

TEST_CASE("un corps qui vole ne ride pas l'eau, sauf rapetissé jusqu'à la toucher",
          "[water_ripples]") {
  const WaterDepthMap map = HalfFlooded();
  const ComposedActor flying = BodyLifted(kRippleAirborneLiftPixels + 2.0F);
  const ComposedActor wading = BodyLifted(kRippleAirborneLiftPixels - 2.0F);
  WaterRipples ripples;
  const std::vector<DrawnActor> in_the_air{BodyAt(flying, kWetX, kMiddleZ)};
  ripples.Update(in_the_air, map, kFrameMs);
  CHECK(ripples.rings().empty());

  DrawnActor shrunk = BodyAt(flying, kWetX, kMiddleZ);
  shrunk.scale = 0.5F;
  const std::vector<DrawnActor> low{shrunk, BodyAt(wading, kDryX, kMiddleZ)};
  ripples.Update(low, map, 2 * kFrameMs);
  CHECK(ripples.rings().size() == 1);
}

TEST_CASE("WaterDepthAt interpole entre les points de la grille", "[water_ripples]") {
  const WaterDepthMap map = HalfFlooded();
  CHECK(WaterDepthAt(map, kWetX, kMiddleZ) == Catch::Approx(kDeep));
  CHECK(WaterDepthAt(map, kDryX, kMiddleZ) == Catch::Approx(kDryDepth));
  // À mi-chemin entre la dernière colonne noyée et la première sèche.
  const float between_x = kWaterDepthSpacing * (static_cast<float>(kShoreColumn) - 0.5F);
  CHECK(WaterDepthAt(map, between_x, kMiddleZ) == Catch::Approx((kDeep + kDryDepth) / 2.0F));
  CHECK(std::isnan(WaterDepthAt(map, -kWaterDepthSpacing * 3.0F, kMiddleZ)));
  CHECK(std::isnan(WaterDepthAt(WaterDepthMap(), kWetX, kMiddleZ)));
}

TEST_CASE("un corps qui entre dans l'eau fait naître un anneau, un corps au sec aucun",
          "[water_ripples]") {
  const WaterDepthMap map = HalfFlooded();
  const ComposedActor body;
  WaterRipples ripples;
  const std::vector<DrawnActor> dry{BodyAt(body, kDryX, kMiddleZ)};
  ripples.Update(dry, map, kFrameMs);
  CHECK(ripples.rings().empty());

  const std::vector<DrawnActor> wet{BodyAt(body, kWetX, kMiddleZ)};
  ripples.Update(wet, map, 2 * kFrameMs);
  REQUIRE(ripples.rings().size() == 1);
  CHECK(ripples.rings()[0].x == Catch::Approx(kWetX));
  CHECK(ripples.rings()[0].born_ms == 2 * kFrameMs);
}

TEST_CASE("un corps sans silhouette ne ride rien", "[water_ripples]") {
  const WaterDepthMap map = HalfFlooded();
  DrawnActor shadow_only;
  shadow_only.ground_position = glm::vec3(kWetX, 0.0F, kMiddleZ);
  WaterRipples ripples;
  const std::vector<DrawnActor> hidden{shadow_only};
  ripples.Update(hidden, map, kFrameMs);
  CHECK(ripples.rings().empty());
}

TEST_CASE("immobile, un corps fait naître un anneau à chaque intervalle", "[water_ripples]") {
  const WaterDepthMap map = HalfFlooded();
  const ComposedActor body;
  const std::vector<DrawnActor> standing{BodyAt(body, kWetX, kMiddleZ)};
  WaterRipples ripples;
  std::size_t births = 0;
  std::uint32_t last_born_ms = 0;
  // Une image de marge par intervalle : un anneau naît à la première image qui
  // le passe.
  const std::uint32_t span_ms = (kRippleIdleIntervalMs + kFrameMs) * 3;
  for (std::uint32_t now_ms = 0; now_ms <= span_ms; now_ms += kFrameMs) {
    ripples.Update(standing, map, now_ms);
    for (const auto& ring : ripples.rings()) {
      if (ring.born_ms > last_born_ms || (births == 0 && ring.born_ms == 0)) {
        last_born_ms = ring.born_ms;
        ++births;
      }
    }
  }
  // Un à l'entrée, puis un par intervalle écoulé.
  CHECK(births == 4);
}

TEST_CASE("en marche, un corps laisse un anneau à chaque pas", "[water_ripples]") {
  const WaterDepthMap map = HalfFlooded();
  const ComposedActor body;
  WaterRipples ripples;
  // Assez pour franchir le pas en quatre images, pas en trois.
  const float step_per_frame = kRippleTrailStep / 3.5F;
  constexpr int kFrames = 20;
  for (int frame = 0; frame <= kFrames; ++frame) {
    const float z = kMiddleZ + step_per_frame * static_cast<float>(frame);
    const std::vector<DrawnActor> walking{BodyAt(body, kWetX, z)};
    ripples.Update(walking, map, static_cast<std::uint32_t>(frame) * kFrameMs);
  }
  // L'entrée, puis un tous les quatre pas : le sillage, sans attendre l'intervalle.
  CHECK(ripples.rings().size() == 1 + kFrames / 4);
}

TEST_CASE("les anneaux s'effacent en fin de vie et hors de l'eau", "[water_ripples]") {
  const WaterDepthMap map = HalfFlooded();
  const ComposedActor body;
  WaterRipples ripples;
  const std::vector<DrawnActor> wet{BodyAt(body, kWetX, kMiddleZ)};
  ripples.Update(wet, map, 0);
  REQUIRE(ripples.rings().size() == 1);
  const std::vector<DrawnActor> nobody;
  ripples.Update(nobody, map, kRippleLifetimeMs - 1);
  CHECK(ripples.rings().size() == 1);
  ripples.Update(nobody, map, kRippleLifetimeMs);
  CHECK(ripples.rings().empty());

  // Une autre carte, sans eau là où l'anneau était : il s'efface sur-le-champ.
  ripples.Update(wet, map, kRippleLifetimeMs + kFrameMs);
  REQUIRE(ripples.rings().size() == 1);
  ripples.Update(nobody, WaterDepthMap(), kRippleLifetimeMs + 2 * kFrameMs);
  CHECK(ripples.rings().empty());
}

TEST_CASE("au-delà du plafond, les plus vieux anneaux cèdent", "[water_ripples]") {
  const WaterDepthMap map = HalfFlooded();
  // Une foule qui entre dans l'eau à la même image : chacun y fait naître le sien.
  const auto crowd_size = static_cast<std::int32_t>(kMaxWaterRipples) + 4;
  std::vector<ComposedActor> bodies(static_cast<std::size_t>(crowd_size));
  std::vector<DrawnActor> crowd;
  for (std::int32_t index = 0; index < crowd_size; ++index) {
    // Un demi-pas de grille entre deux : toute la foule tient dans la grille.
    const float z = -kWaterDepthSpacing * static_cast<float>(index + 1) / 2.0F;
    crowd.push_back(BodyAt(bodies[static_cast<std::size_t>(index)], kWetX, z));
  }
  WaterRipples ripples;
  ripples.Update(crowd, map, kFrameMs);
  CHECK(ripples.rings().size() == kMaxWaterRipples);
}

TEST_CASE("l'âge rendu à la nappe va de zéro à un", "[water_ripples]") {
  const WaterDepthMap map = HalfFlooded();
  const ComposedActor body;
  WaterRipples ripples;
  const std::vector<DrawnActor> wet{BodyAt(body, kWetX, kMiddleZ)};
  ripples.Update(wet, map, 0);
  const std::vector<glm::vec3> young = ripples.Gathered(0);
  REQUIRE(young.size() == 1);
  CHECK(young[0].x == Catch::Approx(kWetX));
  CHECK(young[0].y == Catch::Approx(kMiddleZ));
  CHECK(young[0].z == Catch::Approx(0.0F));
  CHECK(ripples.Gathered(kRippleLifetimeMs / 2)[0].z == Catch::Approx(0.5F));
}

TEST_CASE("une horloge qui recule efface tout", "[water_ripples]") {
  const WaterDepthMap map = HalfFlooded();
  const ComposedActor body;
  WaterRipples ripples;
  const std::vector<DrawnActor> wet{BodyAt(body, kWetX, kMiddleZ)};
  ripples.Update(wet, map, kRippleIdleIntervalMs);
  const std::vector<DrawnActor> nobody;
  ripples.Update(nobody, map, 0);
  CHECK(ripples.rings().empty());
}
