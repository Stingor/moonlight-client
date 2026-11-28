// LES TRAITS DE DÉVOTION DE L'ARÈNE : un trait relie chaque héros protégé à son
// protecteur, tant que la dévotion le protège, et s'éteint avec la paire.

#include "survivors/arena_devotion_links.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/vfs/vfs.h"

#include "effects/effect_node_view.h"
#include "support/grf_builder.h"
#include "support/temp_directory.h"

namespace {

constexpr std::uint32_t kSeed = 2026;
constexpr std::uint16_t kCrusaderClassId = 6;
constexpr std::uint16_t kMageClassId = 1;
constexpr std::uint16_t kPlainsArenaId = 2;
constexpr std::uint16_t kHolyCrossId = 253;
constexpr std::uint16_t kFireBoltId = 19;
constexpr std::uint16_t kDevotionId = 255;
constexpr std::uint8_t kDevotionTopLevel = 8;
constexpr std::int32_t kNearCells = 3;
// Au-delà de la portée de la dévotion au plus haut niveau (huit cases).
constexpr std::int32_t kFarCells = 12;
constexpr std::size_t kCrusaderIndex = 0;
constexpr std::size_t kMageIndex = 1;

// Le Croisé en tête, qui tient sa dévotion, et le Magicien à `mage_cells` cases
// de lui.
[[nodiscard]] ro::sim::SurvivorsRun TeamWithMageAt(std::int32_t mage_cells) {
  ro::sim::SurvivorsStart start{.seed = kSeed,
                                .class_id = kCrusaderClassId,
                                .arena_id = kPlainsArenaId,
                                .first_skill_id = kHolyCrossId};
  start.allies.push_back(
      ro::sim::SurvivorsAllyStart{.class_id = kMageClassId, .first_skill_id = kFireBoltId});
  auto run = ro::sim::SurvivorsRun::Start(ro::sim::ShippedSurvivorsRules(), start);
  REQUIRE(run.has_value());
  ro::sim::SurvivorsField& field = run->field_for_tests();
  field.foes.clear();
  field.hero.skills = {ro::sim::OwnedSkill{.skill_id = kDevotionId, .level = kDevotionTopLevel}};
  const ro::sim::FieldPoint crusader_at = field.hero.position;
  run->PutHeroOnStage(kMageIndex);
  field.hero.position = crusader_at + ro::sim::FieldPoint{ro::sim::Cells(mage_cells), 0};
  run->PutHeroOnStage(kCrusaderIndex);
  return std::move(*run);
}

[[nodiscard]] glm::vec3 Flat(ro::sim::FieldPoint at) {
  return {static_cast<float>(at.x), 0.0F, static_cast<float>(at.y)};
}

}  // namespace

TEST_CASE("Traits de dévotion : le Croisé relie le coéquipier qu'il protège", "[app][survivors]") {
  ro::test_support::TempDirectory client;
  client.WriteFile("empty.grf", ro::test_support::BuildGrf({}));
  auto mounted = ro::vfs::Vfs::Mount({.root = client.path(), .archives = {"empty.grf"}});
  REQUIRE(mounted.has_value());
  ro::vfs::Vfs& vfs = *mounted;
  moonclient::EffectNodesInPlay nodes(vfs);
  moonclient::ArenaDevotionLinks links;
  ro::sim::SurvivorsRun run = TeamWithMageAt(kNearCells);
  links.Keep(run.field(), Flat, nodes, true);
  CHECK(links.guards()[kMageIndex] == std::optional<std::size_t>{kCrusaderIndex});
  // Le protecteur n'est le protégé de personne.
  CHECK_FALSE(links.guards()[kCrusaderIndex].has_value());

  SECTION("hors de portée, le trait s'éteint") {
    ro::sim::SurvivorsField& field = run.field_for_tests();
    run.PutHeroOnStage(kMageIndex);
    field.hero.position = field.hero.position + ro::sim::FieldPoint{ro::sim::Cells(kFarCells), 0};
    run.PutHeroOnStage(kCrusaderIndex);
    links.Keep(run.field(), Flat, nodes, true);
    CHECK_FALSE(links.guards()[kMageIndex].has_value());
  }
  SECTION("le protégé à terre n'a plus de trait") {
    ro::sim::SurvivorsField& field = run.field_for_tests();
    run.PutHeroOnStage(kMageIndex);
    field.hero.down = true;
    run.PutHeroOnStage(kCrusaderIndex);
    links.Keep(run.field(), Flat, nodes, true);
    CHECK_FALSE(links.guards()[kMageIndex].has_value());
  }
  SECTION("effets coupés, aucun trait") {
    links.Keep(run.field(), Flat, nodes, false);
    CHECK_FALSE(links.guards()[kMageIndex].has_value());
  }
}

TEST_CASE("Traits de dévotion : seul, aucun trait", "[app][survivors]") {
  ro::test_support::TempDirectory client;
  client.WriteFile("empty.grf", ro::test_support::BuildGrf({}));
  auto mounted = ro::vfs::Vfs::Mount({.root = client.path(), .archives = {"empty.grf"}});
  REQUIRE(mounted.has_value());
  ro::vfs::Vfs& vfs = *mounted;
  moonclient::EffectNodesInPlay nodes(vfs);
  moonclient::ArenaDevotionLinks links;
  auto run = ro::sim::SurvivorsRun::Start(
      ro::sim::ShippedSurvivorsRules(),
      ro::sim::SurvivorsStart{
          .seed = kSeed, .class_id = kCrusaderClassId, .arena_id = kPlainsArenaId});
  REQUIRE(run.has_value());
  run->field_for_tests().hero.skills = {
      ro::sim::OwnedSkill{.skill_id = kDevotionId, .level = kDevotionTopLevel}};
  links.Keep(run->field(), Flat, nodes, true);
  for (const std::optional<std::size_t>& guard : links.guards()) CHECK_FALSE(guard.has_value());
}
