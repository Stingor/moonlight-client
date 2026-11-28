// LE CROISÉ, ÉTAPE 2 : il renvoie les coups reçus au contact, son bouclier
// étourdit, sa croix aveugle, et Grand Cross lui coûte une part de ses PV,
// sans le faire passer sous la moitié de ses PV max.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_news.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"

#include "support/survivors_fixture.h"

namespace {

using ro::sim::SurvivorsField;
using ro::sim::SurvivorsRun;
using ro::sim::SurvivorsStat;

constexpr std::uint32_t kSeed = 2026;
constexpr std::uint16_t kCrusaderClassId = 6;
constexpr std::uint16_t kPlainsArenaId = 2;
constexpr std::uint16_t kHolyCrossId = 253;
constexpr std::uint16_t kShieldChargeId = 250;
constexpr std::uint16_t kGrandCrossId = 254;
constexpr std::uint16_t kReflectShieldId = 252;
constexpr std::uint16_t kReflectDamageId = 2311;
constexpr std::uint16_t kGeminiCardId = 4354;
constexpr std::uint16_t kGeminiId = 1681;
constexpr std::uint16_t kIsisCardId = 4116;
// Un monstre de pierre : il touche sans mourir.
constexpr std::uint16_t kSteadyFoeId = 1040;
constexpr std::int32_t kSteadyFoeHp = 1000000;
// Un mini-boss de la prairie.
constexpr std::uint16_t kMasteringId = 1090;
constexpr std::int32_t kHalfPct = 50;
constexpr std::int32_t kWholeChancePct = ro::sim::kWholeChancePct;
constexpr std::int32_t kGrandCrossCostPct = 10;
constexpr std::uint32_t kStepsToLand = 10;

[[nodiscard]] const ro::sim::SurvivorsRules& Rules() { return ro::sim::ShippedSurvivorsRules(); }

// Un Croisé sans skill ni monstre, au départ de la prairie.
[[nodiscard]] SurvivorsRun BareCrusader() {
  auto run = SurvivorsRun::Start(
      Rules(), ro::sim::SurvivorsStart{
                   .seed = kSeed, .class_id = kCrusaderClassId, .arena_id = kPlainsArenaId});
  REQUIRE(run.has_value());
  SurvivorsField& field = run->field_for_tests();
  field.hero.skills.clear();
  field.foes.clear();
  return std::move(*run);
}

void SetStat(ro::sim::SurvivorsHero& hero, SurvivorsStat stat, std::int32_t value) {
  hero.stats.values[static_cast<std::size_t>(stat)] = value;
}

// Un monstre robuste et immobile en `at`, ou qui marche si `walks`. Rend son
// rang dans la liste.
[[nodiscard]] std::size_t PlaceSteady(SurvivorsField& field, ro::sim::FieldPoint at,
                                      bool walks = false) {
  REQUIRE(ro::test_support::PlaceFoe(field, kSteadyFoeId, at) != 0U);
  ro::sim::SurvivorsFoe& foe = field.foes.back();
  if (!walks) foe.units_per_step = 0;
  foe.hp = kSteadyFoeHp;
  foe.max_hp = kSteadyFoeHp;
  return field.foes.size() - 1U;
}

// Un pas, sans montée de niveau ni gemme : rend ses nouvelles.
[[nodiscard]] ro::sim::SurvivorsNews StepOnce(SurvivorsRun& run) {
  SurvivorsField& field = run.field_for_tests();
  field.hero.exp = 0;
  field.gems.clear();
  (void)run.TakeNews();
  run.Step(ro::sim::SurvivorsInput{});
  return run.TakeNews();
}

// Le monstre de rang `rank` ne touche plus le héros.
void Disarm(SurvivorsField& field, std::size_t rank) {
  field.foes[rank].touch_ready_step = std::numeric_limits<std::uint32_t>::max();
}

void Give(SurvivorsField& field, std::uint16_t skill_id) {
  field.hero.skills.push_back(
      ro::sim::OwnedSkill{.skill_id = skill_id, .level = 1, .ready_step = field.step});
}

}  // namespace

TEST_CASE("Croisé survivors : le coup reçu au contact revient à qui l'a porté",
          "[sim][survivors]") {
  SurvivorsRun run = BareCrusader();
  SurvivorsField& field = run.field_for_tests();
  SetStat(field.hero, SurvivorsStat::kReflectPct, kHalfPct);
  const std::size_t rank = PlaceSteady(field, field.hero.position);
  const ro::sim::SurvivorsNews news = StepOnce(run);
  const std::int32_t taken = news.hurt_by_hero[0];
  REQUIRE(taken > 0);
  CHECK(field.foes[rank].hp == kSteadyFoeHp - std::max(taken * kHalfPct / kWholeChancePct, 1));
}

TEST_CASE("Croisé survivors : un coup esquivé ne revient pas", "[sim][survivors]") {
  SurvivorsRun run = BareCrusader();
  SurvivorsField& field = run.field_for_tests();
  SetStat(field.hero, SurvivorsStat::kReflectPct, kHalfPct);
  SetStat(field.hero, SurvivorsStat::kDodgePct, kWholeChancePct);
  const std::size_t rank = PlaceSteady(field, field.hero.position);
  const ro::sim::SurvivorsNews news = StepOnce(run);
  CHECK(news.hurt_by_hero[0] == 0);
  CHECK(field.foes[rank].hp == kSteadyFoeHp);
}

TEST_CASE("Croisé survivors : sans renvoi, le monstre qui touche ne perd rien",
          "[sim][survivors]") {
  SurvivorsRun run = BareCrusader();
  SurvivorsField& field = run.field_for_tests();
  const std::size_t rank = PlaceSteady(field, field.hero.position);
  const ro::sim::SurvivorsNews news = StepOnce(run);
  CHECK(news.hurt_by_hero[0] > 0);
  CHECK(field.foes[rank].hp == kSteadyFoeHp);
}

TEST_CASE("Croisé survivors : Reflect Shield et Reflect Damage tiennent le renvoi",
          "[sim][survivors]") {
  SECTION("Reflect Shield, posture, majore le renvoi le temps qu'elle dure") {
    SurvivorsRun run = BareCrusader();
    SurvivorsField& field = run.field_for_tests();
    Give(field, kReflectShieldId);
    (void)StepOnce(run);
    CHECK(field.hero.stats.Of(SurvivorsStat::kReflectPct) > 0);
  }
  SECTION("Reflect Damage éclabousse la horde autour du monstre qui frappe") {
    SurvivorsRun run = BareCrusader();
    SurvivorsField& field = run.field_for_tests();
    Give(field, kReflectDamageId);
    (void)StepOnce(run);
    REQUIRE(field.hero.stats.Of(SurvivorsStat::kReflectPct) > 0);
    const std::size_t striker = PlaceSteady(field, field.hero.position);
    // Hors de portée de contact, dans l'éclaboussure.
    const std::size_t bystander =
        PlaceSteady(field, field.hero.position + ro::sim::FieldPoint{ro::sim::Cells(1), 0});
    field.foes[bystander].touch_ready_step = field.step + kStepsToLand * kStepsToLand;
    (void)StepOnce(run);
    CHECK(field.foes[striker].hp < kSteadyFoeHp);
    CHECK(field.foes[bystander].hp < kSteadyFoeHp);
  }
}

TEST_CASE("Croisé survivors : le bouclier étourdit un monstre commun, jamais un boss",
          "[sim][survivors]") {
  SECTION("le commun ne marche ni ne touche, sans compter pour gelé") {
    SurvivorsRun run = BareCrusader();
    SurvivorsField& field = run.field_for_tests();
    Give(field, kShieldChargeId);
    const std::size_t rank =
        PlaceSteady(field, field.hero.position + ro::sim::FieldPoint{ro::sim::Cells(1), 0}, true);
    for (std::uint32_t step = 0; step < kStepsToLand && field.foes[rank].stun_until_step == 0;
         ++step) {
      (void)StepOnce(run);
    }
    const ro::sim::SurvivorsFoe& foe = field.foes[rank];
    REQUIRE(foe.stun_until_step > field.step);
    CHECK(foe.freeze_until_step <= field.step);
    const ro::sim::FieldPoint held = foe.position;
    field.hero.skills.clear();
    const ro::sim::SurvivorsNews news = StepOnce(run);
    CHECK(field.foes[rank].position == held);
    CHECK(news.hurt_by_hero[0] == 0);
  }
  SECTION("un mini-boss n'est pas étourdi") {
    SurvivorsRun run = BareCrusader();
    SurvivorsField& field = run.field_for_tests();
    Give(field, kShieldChargeId);
    REQUIRE(ro::test_support::PlaceFoe(
                field, kMasteringId,
                field.hero.position + ro::sim::FieldPoint{ro::sim::Cells(1), 0}) != 0U);
    const std::uint32_t serial = field.foes.back().serial;
    std::uint32_t dealt = 0;
    for (std::uint32_t step = 0; step < kStepsToLand; ++step) {
      dealt += static_cast<std::uint32_t>(StepOnce(run).hits.size());
    }
    REQUIRE(dealt > 0U);
    const ro::sim::SurvivorsFoe* boss = nullptr;
    for (const ro::sim::SurvivorsFoe& foe : field.foes) {
      if (foe.serial == serial) boss = &foe;
    }
    REQUIRE(boss != nullptr);
    CHECK(boss->stun_until_step == 0U);
  }
}

TEST_CASE("Croisé survivors : Holy Cross aveugle le monstre qu'elle tranche", "[sim][survivors]") {
  SurvivorsRun run = BareCrusader();
  SurvivorsField& field = run.field_for_tests();
  Give(field, kHolyCrossId);
  const std::size_t rank =
      PlaceSteady(field, field.hero.position + ro::sim::FieldPoint{ro::sim::Cells(1), 0});
  for (std::uint32_t step = 0; step < kStepsToLand && field.foes[rank].blind_until_step == 0;
       ++step) {
    (void)StepOnce(run);
  }
  CHECK(field.foes[rank].blind_until_step > field.step);
}

TEST_CASE("Croisé survivors : Grand Cross coûte une part des PV actuels, jamais sous la moitié",
          "[sim][survivors]") {
  SECTION("dix pour cent des PV actuels, à chaque salve") {
    SurvivorsRun run = BareCrusader();
    SurvivorsField& field = run.field_for_tests();
    Give(field, kGrandCrossId);
    Disarm(field,
           PlaceSteady(field, field.hero.position + ro::sim::FieldPoint{ro::sim::Cells(1), 0}));
    const std::int32_t before = field.hero.hp;
    (void)StepOnce(run);
    CHECK(field.hero.hp == before - before * kGrandCrossCostPct / kWholeChancePct);
  }
  SECTION("le prix s'arrête à la moitié des PV max") {
    SurvivorsRun run = BareCrusader();
    SurvivorsField& field = run.field_for_tests();
    Give(field, kGrandCrossId);
    Disarm(field,
           PlaceSteady(field, field.hero.position + ro::sim::FieldPoint{ro::sim::Cells(1), 0}));
    const std::int32_t half = field.hero.max_hp / 2;
    field.hero.hp = half + kGrandCrossCostPct;
    (void)StepOnce(run);
    CHECK(field.hero.hp == half);
  }
  SECTION("sous la moitié, il frappe sans rien coûter") {
    SurvivorsRun run = BareCrusader();
    SurvivorsField& field = run.field_for_tests();
    Give(field, kGrandCrossId);
    Disarm(field,
           PlaceSteady(field, field.hero.position + ro::sim::FieldPoint{ro::sim::Cells(1), 0}));
    field.hero.hp = 1;
    (void)StepOnce(run);
    CHECK(field.hero.hp == 1);
  }
}

TEST_CASE("Croisé survivors : Gemini-S58 porte la carte du renvoi, Isis ouvre Reflect Damage",
          "[sim][survivors]") {
  const ro::sim::FoeRule* gemini = ro::sim::FindFoe(Rules(), kGeminiId);
  REQUIRE(gemini != nullptr);
  CHECK(gemini->card_item_id == kGeminiCardId);
  const ro::sim::CardRule* card = ro::sim::FindCard(Rules(), kGeminiCardId);
  REQUIRE(card != nullptr);
  CHECK(card->stat == SurvivorsStat::kReflectPct);
  const ro::sim::EvolutionRule* evolution = ro::sim::FindEvolutionOf(Rules(), kReflectShieldId);
  REQUIRE(evolution != nullptr);
  CHECK(evolution->card_item_id == kIsisCardId);
  CHECK(evolution->evolved_skill_id == kReflectDamageId);
  // Seul le Croisé tient la carte : aucune autre classe ne la voit tomber.
  const auto holders = ro::sim::ClassesHoldingCard(Rules(), kGeminiCardId);
  REQUIRE(holders.size() == 1U);
  CHECK(holders.front()->class_id == kCrusaderClassId);
}

TEST_CASE("Croisé survivors : Randel et Paladin Randel portent leurs cartes au Laboratoire",
          "[sim][survivors]") {
  constexpr std::uint16_t kLabArenaId = 5;
  constexpr std::uint16_t kRandelId = 2221;
  constexpr std::uint16_t kPaladinRandelId = 2235;
  constexpr std::uint16_t kRandelCardId = 4572;
  constexpr std::uint16_t kPaladinRandelCardId = 4565;
  constexpr std::uint32_t kNightMs = 13 * 60000;
  const ro::sim::FoeRule* randel = ro::sim::FindFoe(Rules(), kRandelId);
  const ro::sim::FoeRule* paladin = ro::sim::FindFoe(Rules(), kPaladinRandelId);
  REQUIRE(randel != nullptr);
  REQUIRE(paladin != nullptr);
  CHECK(randel->rank == ro::sim::FoeRank::kCommon);
  CHECK(randel->card_item_id == kRandelCardId);
  CHECK(randel->element == ro::sim::SurvivorsElement::kHoly);
  CHECK(paladin->rank == ro::sim::FoeRank::kMiniBoss);
  CHECK(paladin->card_item_id == kPaladinRandelCardId);
  const ro::sim::ArenaRule* lab = ro::sim::FindArena(Rules(), kLabArenaId);
  REQUIRE(lab != nullptr);
  // Randel naît dans les vagues de la nuit, dont une élite peut être tirée.
  bool randel_in_night = false;
  for (const ro::sim::WaveRule& wave : lab->waves) {
    if (wave.from_ms < kNightMs) continue;
    for (std::size_t index = 0; index < wave.foe_ids.size(); ++index) {
      randel_in_night =
          randel_in_night || (wave.foe_ids[index] == kRandelId && wave.weights[index] > 0);
    }
  }
  CHECK(randel_in_night);
  // Paladin Randel est l'un des candidats d'un créneau de mini-boss.
  bool paladin_slotted = false;
  for (const ro::sim::BossSlotRule& slot : lab->boss_slots) {
    for (const ro::sim::BossRule& boss : slot.candidates) {
      paladin_slotted = paladin_slotted || boss.foe_id == kPaladinRandelId;
    }
  }
  CHECK(paladin_slotted);
  // Leurs cartes ne tombent que pour une équipe qui compte un Croisé.
  for (const std::uint16_t card : {kRandelCardId, kPaladinRandelCardId}) {
    const auto holders = ro::sim::ClassesHoldingCard(Rules(), card);
    REQUIRE(holders.size() == 1U);
    CHECK(holders.front()->class_id == kCrusaderClassId);
  }
}
