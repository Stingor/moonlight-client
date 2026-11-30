// LE CROISÉ : il renvoie les coups reçus au contact, son bouclier étourdit, sa
// croix aveugle, et Grand Cross lui coûte une part de ses PV, sans le faire
// passer sous la moitié de ses PV max. En équipe, sa dévotion prend sur lui une
// part des coups de ses coéquipiers proches.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/survivors_bot.h"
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

// LA DÉVOTION, en coop à deux : le Croisé en tête, un Magicien allié.
constexpr std::uint16_t kMageClassId = 1;
constexpr std::uint16_t kFireBoltId = 19;
constexpr std::uint16_t kDevotionId = 255;
constexpr std::uint16_t kSacrificeId = 368;
constexpr std::uint8_t kDevotionTopLevel = 8;
constexpr std::int32_t kDevotionTopPct = 26;
constexpr std::int32_t kDevotionTopReachCells = 8;
constexpr std::int32_t kNearCells = 3;
constexpr std::size_t kCrusaderIndex = 0;
constexpr std::size_t kMageIndex = 1;
constexpr std::uint8_t kPlentyOfRerolls = 60;
// À portée de bras : sous la portée de Sacrifice.
constexpr std::int32_t kArmTenths = 15;

[[nodiscard]] ro::sim::SurvivorsStart TeamStart() {
  ro::sim::SurvivorsStart start{.seed = kSeed,
                                .class_id = kCrusaderClassId,
                                .arena_id = kPlainsArenaId,
                                .first_skill_id = kHolyCrossId};
  start.allies.push_back(
      ro::sim::SurvivorsAllyStart{.class_id = kMageClassId, .first_skill_id = kFireBoltId});
  return start;
}

// Le Croisé, qui tient sa dévotion au plus haut niveau, et le Magicien à
// `mage_cells` cases de lui, sous un monstre robuste qui le touche. Aucun n'a
// d'autre skill ni d'armure. Le Croisé reste en scène.
[[nodiscard]] SurvivorsRun GuardedMage(std::int32_t mage_cells) {
  auto run = SurvivorsRun::Start(Rules(), TeamStart());
  REQUIRE(run.has_value());
  SurvivorsField& field = run->field_for_tests();
  field.foes.clear();
  field.hero.skills = {ro::sim::OwnedSkill{
      .skill_id = kDevotionId, .level = kDevotionTopLevel, .ready_step = field.step}};
  SetStat(field.hero, SurvivorsStat::kArmor, 0);
  const ro::sim::FieldPoint crusader_at = field.hero.position;
  run->PutHeroOnStage(kMageIndex);
  field.hero.skills.clear();
  field.hero.position = crusader_at + ro::sim::FieldPoint{ro::sim::Cells(mage_cells), 0};
  field.hero.previous_position = field.hero.position;
  SetStat(field.hero, SurvivorsStat::kArmor, 0);
  (void)PlaceSteady(field, field.hero.position);
  run->PutHeroOnStage(kCrusaderIndex);
  return std::move(*run);
}

// Un pas de toute l'équipe, sans montée de niveau ni gemme : rend ses nouvelles.
[[nodiscard]] ro::sim::SurvivorsNews StepTeamOnce(SurvivorsRun& run) {
  SurvivorsField& field = run.field_for_tests();
  for (std::size_t index = 0; index < ro::sim::HeroCount(field); ++index) {
    run.PutHeroOnStage(index);
    field.hero.exp = 0;
  }
  run.PutHeroOnStage(kCrusaderIndex);
  field.gems.clear();
  (void)run.TakeNews();
  run.Step(ro::sim::SurvivorsInput{});
  return run.TakeNews();
}

// Vrai si une offre de Devotion sort d'une montée de niveau, en relançant le
// tirage tant qu'une relance reste.
[[nodiscard]] bool DevotionOffered(ro::sim::SurvivorsStart start) {
  start.loadout.rerolls = kPlentyOfRerolls;
  auto run = SurvivorsRun::Start(Rules(), start);
  REQUIRE(run.has_value());
  SurvivorsField& field = run->field_for_tests();
  field.foes.clear();
  field.gems.push_back(ro::sim::SurvivorsGem{.position = field.hero.position,
                                             .previous_position = field.hero.position,
                                             .exp = ro::sim::TeamExpToNext(field) * 2,
                                             .pull_units = 0});
  run->Step(ro::sim::SurvivorsInput{});
  REQUIRE(field.phase == ro::sim::SurvivorsPhase::kChoosing);
  for (;;) {
    for (const ro::sim::SurvivorsOffer& offer : field.offers) {
      if (offer.id == kDevotionId) return true;
    }
    if (!run->Answer(
            ro::sim::SurvivorsAnswer{.kind = ro::sim::AnswerKind::kReroll, .offer_index = 0})) {
      return false;
    }
  }
}

}  // namespace

TEST_CASE("Croisé survivors : le coup reçu au contact revient à qui l'a porté",
          "[sim][survivors]") {
  SurvivorsRun run = BareCrusader();
  SurvivorsField& field = run.field_for_tests();
  SetStat(field.hero, SurvivorsStat::kReflectPct, kHalfPct);
  // Sans armure, la blessure est le coup entier, que le renvoi relit.
  SetStat(field.hero, SurvivorsStat::kArmor, 0);
  const std::size_t rank = PlaceSteady(field, field.hero.position);
  const ro::sim::SurvivorsNews news = StepOnce(run);
  const std::int32_t blow = news.hurt_by_hero[0];
  REQUIRE(blow > 0);
  CHECK(field.foes[rank].hp ==
        kSteadyFoeHp - std::max(blow * kHalfPct / kWholeChancePct * ro::sim::kReflectStrengthPct /
                                    kWholeChancePct,
                                1));
}

TEST_CASE("Croisé survivors : l'armure n'affaiblit pas le renvoi", "[sim][survivors]") {
  const auto reflected_with_armor = [](std::int32_t armor) {
    SurvivorsRun run = BareCrusader();
    SurvivorsField& field = run.field_for_tests();
    SetStat(field.hero, SurvivorsStat::kReflectPct, kHalfPct);
    SetStat(field.hero, SurvivorsStat::kArmor, armor);
    const std::size_t rank = PlaceSteady(field, field.hero.position);
    const ro::sim::SurvivorsNews news = StepOnce(run);
    REQUIRE(news.hurt_by_hero[0] > 0);
    return kSteadyFoeHp - field.foes[rank].hp;
  };
  constexpr std::int32_t kThickArmor = 1000;
  CHECK(reflected_with_armor(kThickArmor) == reflected_with_armor(0));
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

TEST_CASE("Croisé survivors : le choc du bouclier étourdit les voisins, même quand il tue",
          "[sim][survivors]") {
  SurvivorsRun run = BareCrusader();
  SurvivorsField& field = run.field_for_tests();
  Give(field, kShieldChargeId);
  // Une cible qu'un coup tue, un voisin à une case d'elle, et un monstre loin.
  const ro::sim::FieldPoint target_at =
      field.hero.position + ro::sim::FieldPoint{ro::sim::Cells(1), 0};
  REQUIRE(ro::test_support::PlaceFoe(field, kSteadyFoeId, target_at) != 0U);
  field.foes.back().hp = 1;
  field.foes.back().units_per_step = 0;
  const std::uint32_t target_serial = field.foes.back().serial;
  const std::size_t neighbour =
      PlaceSteady(field, target_at + ro::sim::FieldPoint{0, ro::sim::Cells(1)});
  constexpr std::int32_t kFarCells = 6;
  const std::size_t far =
      PlaceSteady(field, target_at + ro::sim::FieldPoint{0, ro::sim::Cells(kFarCells)});
  const std::uint32_t neighbour_serial = field.foes[neighbour].serial;
  const std::uint32_t far_serial = field.foes[far].serial;
  bool target_killed = false;
  for (std::uint32_t step = 0; step < kStepsToLand && !target_killed; ++step) {
    const ro::sim::SurvivorsNews news = StepOnce(run);
    target_killed = std::ranges::any_of(news.falls, [&](const ro::sim::SurvivorsFall& fall) {
      return fall.foe_serial == target_serial;
    });
  }
  REQUIRE(target_killed);
  const auto foe_of = [&](std::uint32_t serial) -> const ro::sim::SurvivorsFoe& {
    const auto found = std::ranges::find(field.foes, serial, &ro::sim::SurvivorsFoe::serial);
    REQUIRE(found != field.foes.end());
    return *found;
  };
  const ro::sim::SurvivorsFoe& shocked = foe_of(neighbour_serial);
  CHECK(shocked.stun_until_step > field.step);
  CHECK(shocked.hp == kSteadyFoeHp);
  CHECK(foe_of(far_serial).stun_until_step == 0U);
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

TEST_CASE("Croisé survivors : la dévotion prend sa part des coups d'un allié proche",
          "[sim][survivors]") {
  SurvivorsRun run = GuardedMage(kNearCells);
  const ro::sim::SurvivorsNews news = StepTeamOnce(run);
  const std::int32_t mage_hurt = news.hurt_by_hero[kMageIndex];
  const std::int32_t crusader_hurt = news.hurt_by_hero[kCrusaderIndex];
  REQUIRE(mage_hurt > 0);
  // Sans armure, le coup entier se partage : la part du Croisé, puis le reste.
  const std::int32_t blow = mage_hurt + crusader_hurt;
  CHECK(crusader_hurt == blow * kDevotionTopPct / kWholeChancePct);
  CHECK(crusader_hurt > 0);
  CHECK(news.devoted_by_hero[kCrusaderIndex] == crusader_hurt);
  CHECK(news.devoted_by_hero[kMageIndex] == 0);
  CHECK(news.hero_hurt == blow);
}

TEST_CASE("Croisé survivors : hors de portée, la dévotion ne prend rien", "[sim][survivors]") {
  SurvivorsRun run = GuardedMage(kDevotionTopReachCells + kNearCells);
  const ro::sim::SurvivorsNews news = StepTeamOnce(run);
  CHECK(news.hurt_by_hero[kMageIndex] > 0);
  CHECK(news.hurt_by_hero[kCrusaderIndex] == 0);
  CHECK(news.devoted_by_hero[kCrusaderIndex] == 0);
}

TEST_CASE("Croisé survivors : la dévotion ne fait jamais tomber le Croisé", "[sim][survivors]") {
  SECTION("à deux PV, il n'en donne qu'un") {
    SurvivorsRun run = GuardedMage(kNearCells);
    run.field_for_tests().hero.hp = 2;
    const ro::sim::SurvivorsNews news = StepTeamOnce(run);
    CHECK(news.devoted_by_hero[kCrusaderIndex] == 1);
    CHECK(ro::sim::HeroAt(run.field(), kCrusaderIndex).hp == 1);
    CHECK_FALSE(ro::sim::HeroAt(run.field(), kCrusaderIndex).down);
  }
  SECTION("à un PV, il ne protège plus") {
    SurvivorsRun run = GuardedMage(kNearCells);
    run.field_for_tests().hero.hp = 1;
    const ro::sim::SurvivorsNews news = StepTeamOnce(run);
    CHECK(news.hurt_by_hero[kMageIndex] > 0);
    CHECK(news.devoted_by_hero[kCrusaderIndex] == 0);
  }
  SECTION("à terre, il ne protège plus personne") {
    SurvivorsRun run = GuardedMage(kNearCells);
    run.field_for_tests().hero.down = true;
    const ro::sim::SurvivorsNews news = StepTeamOnce(run);
    CHECK(news.hurt_by_hero[kMageIndex] > 0);
    CHECK(news.devoted_by_hero[kCrusaderIndex] == 0);
  }
}

TEST_CASE("Croisé survivors : la dévotion n'est offerte qu'à une équipe", "[sim][survivors]") {
  const ro::sim::SurvivorsSkillRule* devotion = ro::sim::FindSkill(Rules(), kDevotionId);
  REQUIRE(devotion != nullptr);
  CHECK(devotion->coop_only);
  CHECK(devotion->archetype == ro::sim::SkillArchetype::kDevotion);
  ro::sim::SurvivorsStart solo = TeamStart();
  solo.allies.clear();
  CHECK_FALSE(DevotionOffered(solo));
  CHECK(DevotionOffered(TeamStart()));
}

TEST_CASE("Croisé survivors : Gemini-S58 fait de Devotion Sacrifice, qui coûte des PV",
          "[sim][survivors]") {
  const ro::sim::EvolutionRule* evolution = ro::sim::FindEvolutionOf(Rules(), kDevotionId);
  REQUIRE(evolution != nullptr);
  CHECK(evolution->card_item_id == kGeminiCardId);
  CHECK(evolution->evolved_skill_id == kSacrificeId);
  const ro::sim::SurvivorsSkillRule* sacrifice = ro::sim::FindSkill(Rules(), kSacrificeId);
  REQUIRE(sacrifice != nullptr);
  CHECK_FALSE(sacrifice->coop_only);
  // Sacrifice frappe, et chaque salve coûte une part des PV actuels.
  SurvivorsRun run = BareCrusader();
  SurvivorsField& field = run.field_for_tests();
  Give(field, kSacrificeId);
  const ro::sim::FieldPoint ahead =
      field.hero.position + ro::sim::FieldPoint{ro::sim::CellTenths(kArmTenths), 0};
  const std::size_t rank = PlaceSteady(field, ahead);
  Disarm(field, rank);
  const std::int32_t hp_before = field.hero.hp;
  for (std::uint32_t step = 0; step < kStepsToLand; ++step) (void)StepOnce(run);
  CHECK(field.hero.hp < hp_before);
  CHECK(field.foes[rank].hp < kSteadyFoeHp);
}

TEST_CASE("Croisé survivors : en équipe, son robot revient près du coéquipier",
          "[sim][survivors]") {
  constexpr std::int32_t kFarCells = 10;
  constexpr std::uint8_t kTolerance = 4;
  const ro::sim::SurvivorsBotProfile& profile = ro::sim::CrusaderBotProfile();
  REQUIRE(profile.group_radius_units > 0);
  REQUIRE(profile.group_radius_units < ro::sim::Cells(kFarCells));
  // Le Magicien à `mage_cells` cases à l'est, rien d'autre autour.
  const auto steer_with_mage_at = [&](std::int32_t mage_cells) {
    SurvivorsRun run = GuardedMage(mage_cells);
    SurvivorsField& field = run.field_for_tests();
    field.foes.clear();
    field.gems.clear();
    field.plants.clear();
    field.pickups.clear();
    ro::sim::SurvivorsBot bot(profile);
    return bot.Steer(field).heading;
  };
  const std::uint8_t east = ro::sim::HeadingOf(ro::sim::FieldPoint{1, 0}, 0);
  const std::uint8_t far = steer_with_mage_at(kFarCells);
  REQUIRE(far != ro::sim::kNoHeading);
  const auto gap =
      static_cast<std::uint8_t>((far - east + ro::sim::kHeadingSteps) % ro::sim::kHeadingSteps);
  CHECK(std::min<std::uint8_t>(gap, static_cast<std::uint8_t>(ro::sim::kHeadingSteps - gap)) <=
        kTolerance);
  // Assez près, il ne bouge pas pour lui.
  CHECK(steer_with_mage_at(kNearCells) == ro::sim::kNoHeading);
  // Seul, aucun coéquipier ne l'attire.
  SurvivorsRun alone = BareCrusader();
  alone.field_for_tests().gems.clear();
  alone.field_for_tests().plants.clear();
  alone.field_for_tests().pickups.clear();
  ro::sim::SurvivorsBot bot(profile);
  CHECK(bot.Steer(alone.field()).heading == ro::sim::kNoHeading);
}

TEST_CASE("Croisé survivors : DevotionGuardOf nomme le protecteur d'un coéquipier proche",
          "[sim][survivors]") {
  const SurvivorsRun near = GuardedMage(kNearCells);
  CHECK(ro::sim::DevotionGuardOf(near.field(), kMageIndex) ==
        std::optional<std::size_t>{kCrusaderIndex});
  CHECK_FALSE(ro::sim::DevotionGuardOf(near.field(), kCrusaderIndex).has_value());
  const SurvivorsRun far = GuardedMage(kDevotionTopReachCells + kNearCells);
  CHECK_FALSE(ro::sim::DevotionGuardOf(far.field(), kMageIndex).has_value());
  CHECK_FALSE(ro::sim::DevotionGuardOf(BareCrusader().field(), 0).has_value());
}

TEST_CASE("Croisé survivors : le coup renvoyé se dit renvoyé", "[sim][survivors]") {
  SurvivorsRun run = BareCrusader();
  SurvivorsField& field = run.field_for_tests();
  SetStat(field.hero, SurvivorsStat::kReflectPct, kHalfPct);
  (void)PlaceSteady(field, field.hero.position);
  const ro::sim::SurvivorsNews news = StepOnce(run);
  REQUIRE(news.hurt_by_hero[0] > 0);
  CHECK(std::ranges::count_if(news.hits,
                              [](const ro::sim::SurvivorsHit& hit) { return hit.reflected; }) == 1);
}

TEST_CASE("Croisé survivors : Sacrifice frappe d'autant plus fort qu'il coûte",
          "[sim][survivors]") {
  // Les dégâts de Sacrifice sur un monstre robuste, pour un Croisé à `hp` PV,
  // et les PV qu'il lui reste ensuite.
  const auto strike_at = [](std::int32_t hp) {
    SurvivorsRun run = BareCrusader();
    SurvivorsField& field = run.field_for_tests();
    field.hero.hp = hp;
    Give(field, kSacrificeId);
    const ro::sim::FieldPoint ahead =
        field.hero.position + ro::sim::FieldPoint{ro::sim::CellTenths(kArmTenths), 0};
    const std::size_t rank = PlaceSteady(field, ahead);
    Disarm(field, rank);
    for (std::uint32_t step = 0; step < kStepsToLand; ++step) (void)StepOnce(run);
    return std::pair{kSteadyFoeHp - field.foes[rank].hp, field.hero.hp};
  };
  const std::int32_t max_hp = BareCrusader().field().hero.max_hp;
  const auto [full_damage, full_left] = strike_at(max_hp);
  const auto [half_damage, half_left] = strike_at(max_hp / 2);
  REQUIRE(half_damage > 0);
  // Plein, il paie, et frappe plus fort ; à la moitié, il ne paie rien.
  CHECK(full_left < max_hp);
  CHECK(full_damage > half_damage);
  CHECK(half_left == max_hp / 2);
}
