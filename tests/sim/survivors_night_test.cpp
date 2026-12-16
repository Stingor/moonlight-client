// LA NUIT SANS FIN : une partie gagnée reprend, monte, finit toujours en
// victoire, et son journal la rejoue.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/survivors_journal.h"
#include "ro/sim/survivors_play.h"
#include "ro/sim/survivors_proof.h"
#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"

#include "support/survivors_fixture.h"
#include "support/survivors_proof_fixture.h"
#include "support/survivors_terrain_fixture.h"

using ro::sim::BossRule;
using ro::sim::FoeRank;
using ro::sim::FoeRule;
using ro::sim::kStepsPerSecond;
using ro::sim::NightStepsOf;
using ro::sim::StepsOf;
using ro::sim::SurvivorsField;
using ro::sim::SurvivorsFoe;
using ro::sim::SurvivorsInput;
using ro::sim::SurvivorsOutcome;
using ro::sim::SurvivorsPhase;
using ro::sim::SurvivorsPlay;
using ro::sim::SurvivorsProofFlaw;
using ro::sim::SurvivorsProofVerdict;
using ro::sim::SurvivorsRules;
using ro::sim::SurvivorsRun;
using ro::sim::SurvivorsStart;
using ro::sim::SurvivorsTally;

namespace {

constexpr std::uint64_t kSeed = 20261216;
constexpr std::uint16_t kFinalId = 60001;
constexpr std::uint16_t kMiniId = 60002;
constexpr std::int32_t kMiniHp = 1000;
constexpr std::uint32_t kMinuteMs = 60000;
constexpr std::uint32_t kStepsPerMinute = 60 * kStepsPerSecond;

// Les règles courtes, un boss final d'un PV qui paraît à la première seconde :
// le joueur scripté le tue, et la partie se gagne.
[[nodiscard]] const SurvivorsRules& Rules() {
  static const std::vector<FoeRule> kFoes = [] {
    const SurvivorsRules& base = ro::test_support::ShortRankedRules();
    std::vector<FoeRule> foes(base.foes.begin(), base.foes.end());
    FoeRule boss = foes.front();
    boss.foe_id = kFinalId;
    boss.rank = FoeRank::kBoss;
    boss.hp = 1;
    boss.armor_pct = 0;
    boss.behaviour = {};
    foes.push_back(boss);
    boss.foe_id = kMiniId;
    boss.rank = FoeRank::kMiniBoss;
    boss.hp = kMiniHp;
    foes.push_back(boss);
    return foes;
  }();
  static constexpr std::array<BossRule, 2> kBosses{
      {{.at_ms = 0, .foe_id = kMiniId}, {.at_ms = 1000, .foe_id = kFinalId, .final = true}}};
  static const SurvivorsRules kRules = [] {
    SurvivorsRules rules = ro::test_support::ShortRankedRules();
    rules.foes = kFoes;
    rules.bosses = kBosses;
    rules.run_ms = kMinuteMs;
    rules.tuning.final_overtime_ms = kMinuteMs;
    rules.night = {.most_ms = 4 * kMinuteMs,
                   .hp_pct_per_minute = 25,
                   .hp_pct_per_minute_squared = 5,
                   .hurt_pct_per_minute = 10,
                   .hurt_pct_per_minute_squared = 3,
                   .floor_per_minute = 2,
                   .elite_every_ms = 45000,
                   .mini_boss_every_ms = 20000,
                   .boss_every_ms = 50000,
                   .shelter_ms = 3000};
    return rules;
  }();
  return kRules;
}

[[nodiscard]] SurvivorsStart Start() {
  return ro::sim::RankedStartOf(Rules(), kSeed, Rules().classes.front().class_id,
                                ro::test_support::kTerrainArenaId);
}

// Une partie dont le boss final vient de tomber.
[[nodiscard]] SurvivorsPlay WonPlay() {
  auto run = SurvivorsRun::Start(Rules(), Start());
  REQUIRE(run);
  SurvivorsPlay play(std::move(*run));
  ro::test_support::PlayScripted(play, StepsOf(2 * kMinuteMs));
  REQUIRE(play.run().field().phase == SurvivorsPhase::kOver);
  REQUIRE(play.run().tally().outcome == SurvivorsOutcome::kVictory);
  return play;
}

// Avance de `steps` pas un héros qui ne meurt pas, sur l'état d'essai.
void Hold(SurvivorsRun& run, std::uint32_t steps) {
  for (std::uint32_t done = 0; done < steps;) {
    SurvivorsField& field = run.field_for_tests();
    if (field.phase == SurvivorsPhase::kOver) return;
    if (field.phase == SurvivorsPhase::kChoosing) {
      REQUIRE(run.Answer({}));
      continue;
    }
    field.hero.hp = field.hero.max_hp;
    run.Step(SurvivorsInput{});
    ++done;
  }
}

}  // namespace

TEST_CASE("Nuit survivors : elle reprend une partie gagnée, une seule fois", "[sim][survivors]") {
  SurvivorsPlay play = WonPlay();
  const SurvivorsTally won = play.run().tally();
  CHECK(won.night_from_step == 0);
  CHECK(NightStepsOf(won) == 0);

  REQUIRE(play.BeginNight());
  const SurvivorsField& field = play.run().field();
  CHECK(field.phase == SurvivorsPhase::kRunning);
  CHECK(field.step == won.survived_steps);
  CHECK(field.night.victory == won);
  CHECK(field.tally.night_from_step == won.survived_steps);
  CHECK(field.tally.outcome == SurvivorsOutcome::kVictory);
  CHECK(field.hero.invulnerable_until_step == field.step + StepsOf(3000));
  CHECK_FALSE(play.BeginNight());

  play.Abandon();
  CHECK_FALSE(play.BeginNight());
}

TEST_CASE("Nuit survivors : une partie en cours, tombée ou sans Nuit la refuse",
          "[sim][survivors]") {
  auto running = SurvivorsRun::Start(Rules(), Start());
  REQUIRE(running);
  CHECK_FALSE(running->BeginNight());
  running->field_for_tests().hero.hp = 0;
  running->Abandon();
  CHECK_FALSE(running->BeginNight());

  SurvivorsRules without = Rules();
  without.night = {};
  auto run = SurvivorsRun::Start(without, Start());
  REQUIRE(run);
  SurvivorsPlay play(std::move(*run));
  ro::test_support::PlayScripted(play, StepsOf(2 * kMinuteMs));
  REQUIRE(play.run().tally().outcome == SurvivorsOutcome::kVictory);
  CHECK_FALSE(play.BeginNight());
  CHECK(play.run().field().phase == SurvivorsPhase::kOver);
}

TEST_CASE("Nuit survivors : la chute, le départ et la garde laissent la victoire",
          "[sim][survivors]") {
  SurvivorsRun run = WonPlay().run();
  REQUIRE(run.BeginNight());

  SECTION("le départ") {
    Hold(run, 10);
    run.Abandon();
    CHECK(NightStepsOf(run.tally()) == 10);
  }
  SECTION("la garde, bien au-delà de la fin d'une partie ordinaire") {
    Hold(run, StepsOf(5 * kMinuteMs));
    CHECK(NightStepsOf(run.tally()) == StepsOf(4 * kMinuteMs));
  }
  SECTION("la chute") {
    Hold(run, StepsOf(5000));
    SurvivorsField& field = run.field_for_tests();
    for (std::uint32_t step = 0; step < StepsOf(2 * kMinuteMs); ++step) {
      if (field.phase == SurvivorsPhase::kOver) break;
      if (field.phase == SurvivorsPhase::kChoosing) {
        REQUIRE(run.Answer({}));
        continue;
      }
      field.hero.hp = 1;
      run.Step(SurvivorsInput{});
    }
    CHECK(field.hero.hp == 0);
  }
  CHECK(run.field().phase == SurvivorsPhase::kOver);
  CHECK(run.tally().outcome == SurvivorsOutcome::kVictory);
}

TEST_CASE("Nuit survivors : les PV et les coups montent avec ses minutes", "[sim][survivors]") {
  SurvivorsRun run = WonPlay().run();
  REQUIRE(run.BeginNight());
  SurvivorsField& field = run.field_for_tests();
  const std::uint32_t from = field.step;

  // Les mini-boss paraissent toutes les 20 s, les boss revenus toutes les 50 s.
  std::vector<std::uint32_t> mini_steps;
  std::vector<std::uint32_t> boss_steps;
  std::int32_t first_minute_hp = 0;
  std::int32_t third_minute_hp = 0;
  std::uint32_t seen = field.next_serial;
  std::uint32_t elites = 0;
  for (std::uint32_t step = 0; step < 3 * kStepsPerMinute; ++step) {
    Hold(run, 1);
    for (const SurvivorsFoe& foe : field.foes) {
      if (foe.serial < seen) continue;
      if (foe.elite) ++elites;
      if (foe.foe_id == kFinalId) boss_steps.push_back(foe.born_step - from);
      if (foe.foe_id != kMiniId) continue;
      mini_steps.push_back(foe.born_step - from);
      if (mini_steps.back() < kStepsPerMinute) first_minute_hp = foe.max_hp;
      if (mini_steps.back() >= 2 * kStepsPerMinute) third_minute_hp = foe.max_hp;
    }
    seen = field.next_serial;
  }
  REQUIRE(mini_steps.size() >= 8);
  CHECK(mini_steps.front() == StepsOf(20000));
  CHECK(mini_steps[1] == StepsOf(40000));
  REQUIRE(boss_steps.size() == 3);
  CHECK(boss_steps.front() == StepsOf(50000));
  // Aucune rafale à l'ouverture : une élite toutes les 45 s.
  CHECK(elites <= 4);
  CHECK(first_minute_hp == kMiniHp);
  // Deux minutes pleines : 2 × 25 + 4 × 5 = 70 % de plus.
  CHECK(third_minute_hp == kMiniHp * 170 / 100);
  // La chute d'un boss revenu ne finit rien.
  CHECK(field.phase != SurvivorsPhase::kOver);
}

TEST_CASE("Nuit survivors : le contact de la horde frappe plus fort, celui d'un boss non",
          "[sim][survivors]") {
  SurvivorsRun run = WonPlay().run();
  REQUIRE(run.BeginNight());
  SurvivorsField& field = run.field_for_tests();
  // Les PV que coûte le premier contact de l'espèce, seule au monde, `minutes`
  // après la victoire.
  const auto cost_of = [&run, &field](std::uint16_t foe_id, std::uint32_t minutes) {
    const FoeRule* rule = ro::sim::FindFoe(Rules(), foe_id);
    REQUIRE(rule != nullptr);
    REQUIRE(rule->touch_damage > 0);
    field.step = field.tally.night_from_step + minutes * kStepsPerMinute;
    field.foes.clear();
    field.hazards.clear();
    field.foe_shots.clear();
    field.hero.invulnerable_until_step = 0;
    field.hero.max_hp = 1'000'000;
    field.hero.hp = field.hero.max_hp;
    SurvivorsFoe foe;
    foe.serial = field.next_serial++;
    foe.foe_id = foe_id;
    foe.rule_rank = static_cast<std::uint16_t>(rule - Rules().foes.data());
    foe.position = field.hero.position;
    foe.previous_position = foe.position;
    foe.hp = 1'000'000;
    foe.max_hp = foe.hp;
    foe.born_step = field.step;
    field.foes.push_back(foe);
    run.Step(SurvivorsInput{});
    return run.TakeNews().hero_hurt;
  };
  const std::int32_t touch = ro::sim::FindFoe(Rules(), kMiniId)->touch_damage;
  static_cast<void>(run.TakeNews());
  const std::int32_t at_dusk = cost_of(kMiniId, 0);
  CHECK(at_dusk >= touch);
  // Trois minutes pleines : 3 × 10 + 9 × 3 = 57 % de plus.
  CHECK(cost_of(kMiniId, 3) - at_dusk == touch * 157 / 100 - touch);
  CHECK(cost_of(kFinalId, 3) == cost_of(kFinalId, 0));
}

TEST_CASE("Nuit survivors : la horde accélère, et le héros épuisé reprend des forces",
          "[sim][survivors]") {
  SurvivorsRules rules = Rules();
  rules.night.walk_pct_per_minute_squared = 25;
  rules.night.fastest_units_per_step = 45;
  auto started = SurvivorsRun::Start(rules, Start());
  REQUIRE(started);
  SurvivorsPlay play(std::move(*started));
  ro::test_support::PlayScripted(play, StepsOf(2 * kMinuteMs));
  SurvivorsRun run = play.run();
  REQUIRE(run.tally().outcome == SurvivorsOutcome::kVictory);
  SurvivorsField& field = run.field_for_tests();
  field.hero.hp = 1;
  REQUIRE(run.BeginNight());
  CHECK(field.hero.hp == field.hero.max_hp * rules.revive.hp_pct / 100);

  // Le chemin d'un pas, loin du héros, `minutes` après la victoire.
  const auto stride_of = [&run, &field](std::uint32_t minutes) {
    field.step = field.tally.night_from_step + minutes * kStepsPerMinute;
    field.foes.clear();
    const FoeRule& rule = Rules().foes.front();
    SurvivorsFoe foe;
    foe.serial = field.next_serial++;
    foe.foe_id = rule.foe_id;
    foe.position = field.hero.position + ro::sim::FieldPoint{ro::sim::Cells(6), 0};
    foe.previous_position = foe.position;
    foe.hp = 1'000'000;
    foe.max_hp = foe.hp;
    foe.units_per_step = 20;
    field.foes.push_back(foe);
    run.Step(SurvivorsInput{});
    const SurvivorsFoe& moved = field.foes.front();
    return moved.previous_position.x - moved.position.x;
  };
  const std::int32_t at_dusk = stride_of(0);
  CHECK(at_dusk > 0);
  // 4 × 25 % : le double, à l'arrondi du cap près.
  const std::int32_t at_night = stride_of(2);
  CHECK(at_night >= 2 * at_dusk - 1);
  CHECK(at_night <= 2 * at_dusk + 1);
  // Trois minutes le tripleraient : le plafond tient.
  CHECK(stride_of(3) <= 45);
}

TEST_CASE("Nuit survivors : elle joue la vague la plus dense, pas l'accalmie de la fin",
          "[sim][survivors]") {
  const ro::sim::WaveRule first = Rules().waves.front();
  std::array<ro::sim::WaveRule, 4> waves{first, first, first, first};
  constexpr std::array<std::uint16_t, 4> kFloors{3, 9, 9, 0};
  for (std::size_t index = 0; index < waves.size(); ++index) {
    waves[index].from_ms = static_cast<std::uint32_t>(index) * ro::sim::kSurvivorsStepMs;
    waves[index].floor = kFloors[index];
  }
  SurvivorsRules rules = Rules();
  rules.waves = waves;
  auto run = SurvivorsRun::Start(rules, Start());
  REQUIRE(run);
  SurvivorsPlay play(std::move(*run));
  ro::test_support::PlayScripted(play, StepsOf(2 * kMinuteMs));
  REQUIRE(play.run().tally().outcome == SurvivorsOutcome::kVictory);
  REQUIRE(play.run().field().wave_index == 3);
  REQUIRE(play.BeginNight());
  CHECK(play.run().field().wave_index == 2);
  play.Advance(ro::sim::kSurvivorsStepMs, SurvivorsInput{});
  CHECK(play.run().field().wave_index == 2);
}

TEST_CASE("Nuit survivors : un mini-boss né avant elle garde sa règle", "[sim][survivors]") {
  SurvivorsRun run = WonPlay().run();
  SurvivorsField& field = run.field_for_tests();
  const std::size_t bosses = field.content.bosses.size();
  REQUIRE(run.BeginNight());
  CHECK(field.content.bosses.size() == bosses);
  REQUIRE(field.content.night_bosses.size() == 1);
  CHECK(field.content.night_bosses.front().foe_id == kFinalId);
  CHECK_FALSE(field.content.night_bosses.front().final);
  const ro::sim::SurvivorsBossTrack branch{.rule_index = static_cast<std::uint16_t>(bosses)};
  const ro::sim::SurvivorsBossTrack night{
      .rule_index = static_cast<std::uint16_t>(bosses + field.content.branch_bosses.size())};
  REQUIRE(ro::sim::BossRuleOfTrack(field, branch) != nullptr);
  CHECK(ro::sim::BossRuleOfTrack(field, branch)->foe_id == kMiniId);
  REQUIRE(ro::sim::BossRuleOfTrack(field, night) != nullptr);
  CHECK(ro::sim::BossRuleOfTrack(field, night)->foe_id == kFinalId);
}

TEST_CASE("Nuit survivors : son journal la rejoue, et la preuve la distingue", "[sim][survivors]") {
  SurvivorsPlay play = WonPlay();
  const SurvivorsTally won = play.run().tally();
  const std::vector<std::uint8_t> won_bytes = ro::sim::EncodeSurvivorsJournal(play.journal());
  REQUIRE(play.BeginNight());
  ro::test_support::PlayScripted(play, StepsOf(30000));
  play.Abandon();
  const SurvivorsTally night = play.run().tally();
  REQUIRE(NightStepsOf(night) > 0);

  const std::vector<std::uint8_t> bytes = ro::sim::EncodeSurvivorsJournal(play.journal());
  const auto decoded = ro::sim::DecodeSurvivorsJournal(bytes);
  REQUIRE(decoded);
  CHECK(*decoded == play.journal());
  const auto replayed = ro::sim::ReplaySurvivors(Rules(), *decoded);
  REQUIRE(replayed);
  CHECK(*replayed == night);

  const auto claim_of = [](const SurvivorsTally& tally, const std::vector<std::uint8_t>& journal) {
    auto claim = ro::test_support::RankedClaimOf(Start(), tally, journal);
    REQUIRE(claim.has_value());
    claim->ruleset = Rules().ruleset_version;
    return *claim;
  };
  // La partie seule se prouve, au tableau classé.
  CHECK(ro::sim::ProveSurvivorsRun(Rules(), claim_of(won, won_bytes), won_bytes).verdict ==
        SurvivorsProofVerdict::kProven);
  // La Nuit se prouve à son temps.
  auto claim = claim_of(night, bytes);
  claim.night_steps = NightStepsOf(night);
  CHECK(ro::sim::ProveSurvivorsRun(Rules(), claim, bytes).verdict ==
        SurvivorsProofVerdict::kProven);
  // Un temps gonflé se réfute.
  ++claim.night_steps;
  CHECK(ro::sim::ProveSurvivorsRun(Rules(), claim, bytes).flaw == SurvivorsProofFlaw::kOtherNight);
  // UNE NUIT NE SE GLISSE PAS DANS UNE PARTIE CLASSÉE : son score s'est arrêté
  // à la victoire.
  claim.night_steps = 0;
  CHECK(ro::sim::ProveSurvivorsRun(Rules(), claim, bytes).flaw == SurvivorsProofFlaw::kOtherNight);
  // Et une partie sans Nuit ne s'en invente pas.
  auto invented = claim_of(won, won_bytes);
  invented.night_steps = 1;
  CHECK(ro::sim::ProveSurvivorsRun(Rules(), invented, won_bytes).flaw ==
        SurvivorsProofFlaw::kOtherNight);
}

TEST_CASE("Nuit survivors : une Nuit au journal d'une partie non gagnée se refuse",
          "[sim][survivors]") {
  auto run = SurvivorsRun::Start(Rules(), Start());
  REQUIRE(run);
  SurvivorsPlay play(std::move(*run));
  play.Advance(ro::sim::kSurvivorsStepMs, SurvivorsInput{});
  ro::sim::SurvivorsJournal forged = play.journal();
  forged.entries.push_back({.step = forged.final_step, .kind = ro::sim::JournalKind::kNight});
  CHECK_FALSE(ro::sim::ReplaySurvivors(Rules(), forged));
}

TEST_CASE("Nuit survivors : des montées hors bornes se refusent", "[sim][survivors]") {
  SurvivorsRules rules = Rules();
  REQUIRE(ro::sim::CheckSurvivorsRules(rules));
  rules.night.hurt_pct_per_minute_squared = ro::sim::kMostNightRisePct + 1;
  CHECK_FALSE(ro::sim::CheckSurvivorsRules(rules));
  rules.night.hurt_pct_per_minute_squared = -1;
  CHECK_FALSE(ro::sim::CheckSurvivorsRules(rules));
  rules = Rules();
  rules.night.most_ms = ro::sim::kMostNightMs + 1;
  CHECK_FALSE(ro::sim::CheckSurvivorsRules(rules));
}
