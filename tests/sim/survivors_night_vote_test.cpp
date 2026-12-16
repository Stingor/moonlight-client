// LE VOTE DE NUIT D'UNE ÉQUIPE : il s'ouvre sur la victoire, chacun n'y vote
// que pour lui, et tous les clients le dépouillent au même tic.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/survivors_match.h"
#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"
#include "ro/sim/survivors_team_play.h"

#include "support/survivors_fixture.h"
#include "support/survivors_proof_fixture.h"
#include "support/survivors_terrain_fixture.h"

namespace ro::sim {
namespace {

constexpr std::uint16_t kFinalId = 60001;
constexpr std::uint32_t kMinuteMs = 60000;
constexpr std::uint32_t kMostTicks = 20000;
constexpr std::uint32_t kInputDelayTicks = 4;

// Les règles courtes, un boss final d'un PV qui paraît à la première seconde.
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
    return foes;
  }();
  static constexpr std::array<BossRule, 1> kBosses{
      {{.at_ms = 1000, .foe_id = kFinalId, .final = true}}};
  static const SurvivorsRules kRules = [] {
    SurvivorsRules rules = ro::test_support::ShortRankedRules();
    rules.foes = kFoes;
    rules.bosses = kBosses;
    rules.run_ms = 5 * kMinuteMs;
    rules.tuning.final_overtime_ms = kMinuteMs;
    rules.night = {.most_ms = 4 * kMinuteMs, .shelter_ms = 3000};
    return rules;
  }();
  return kRules;
}

[[nodiscard]] SurvivorsStart TeamOf(std::size_t allies) {
  SurvivorsStart start = RankedStartOf(Rules(), 20261216, Rules().classes.front().class_id,
                                       ro::test_support::kTerrainArenaId);
  for (std::size_t ally = 0; ally < allies; ++ally) {
    start.allies.push_back(SurvivorsAllyStart{.class_id = start.class_id});
  }
  return start;
}

using Inputs = std::array<SurvivorsTeamInput, kMostHeroes>;
constexpr Inputs kSilent{};

// Une équipe au tic où son vote de Nuit vient de s'ouvrir. Les montées de
// niveau d'avant se tranchent d'elles-mêmes.
[[nodiscard]] SurvivorsTeamPlay WonTeam(std::size_t allies) {
  auto run = SurvivorsRun::Start(Rules(), TeamOf(allies));
  REQUIRE(run);
  SurvivorsTeamPlay play(std::move(*run));
  for (std::uint32_t tick = 0;
       tick < kMostTicks && play.run().field().phase != SurvivorsPhase::kNightVote; ++tick) {
    REQUIRE(play.run().field().phase != SurvivorsPhase::kOver);
    play.Tick(kSilent);
  }
  REQUIRE(play.run().field().phase == SurvivorsPhase::kNightVote);
  REQUIRE(play.run().tally().outcome == SurvivorsOutcome::kVictory);
  return play;
}

[[nodiscard]] Inputs Ballots(std::span<const std::optional<bool>> goes) {
  Inputs inputs{};
  for (std::size_t voter = 0; voter < goes.size(); ++voter) {
    if (goes[voter].has_value()) {
      inputs[voter].ballot = *goes[voter] ? kNightGoBallot : kNightEndBallot;
    }
  }
  return inputs;
}

TEST_CASE("le vote de Nuit : la majorité l'emporte, l'égalité continue", "[survivors]") {
  struct Case {
    std::array<std::optional<bool>, 4> goes;
    bool opens;
  };
  const std::array<Case, 4> cases{{
      {.goes = {true, true, true, false}, .opens = true},
      {.goes = {true, true, false, false}, .opens = true},
      {.goes = {true, false, false, false}, .opens = false},
      {.goes = {false, false, false, std::nullopt}, .opens = false},
  }};
  for (const Case& each : cases) {
    SurvivorsTeamPlay play = WonTeam(3);
    const SurvivorsTally won = play.run().tally();
    play.Tick(Ballots(each.goes));
    const SurvivorsField& field = play.run().field();
    CHECK(field.phase == (each.opens ? SurvivorsPhase::kRunning : SurvivorsPhase::kOver));
    CHECK(field.night.open == each.opens);
    CHECK(field.tally.outcome == SurvivorsOutcome::kVictory);
    if (each.opens) CHECK(field.night.victory == won);
    if (!each.opens) CHECK(field.tally == won);
  }
}

TEST_CASE("le vote de Nuit attend vingt secondes, puis compte les bulletins exprimés",
          "[survivors]") {
  SurvivorsTeamPlay play = WonTeam(3);
  SECTION("aucun bulletin : la partie s'arrête sur sa victoire") {
    for (std::uint32_t tick = 0; tick + 1 < kNightVoteTicks; ++tick) {
      play.Tick(kSilent);
      REQUIRE(play.run().field().phase == SurvivorsPhase::kNightVote);
    }
    play.Tick(kSilent);
    CHECK(play.run().field().phase == SurvivorsPhase::kOver);
  }
  SECTION("une seule voix, pour continuer") {
    const std::array<std::optional<bool>, 1> one{true};
    play.Tick(Ballots(one));
    REQUIRE(play.run().field().phase == SurvivorsPhase::kNightVote);
    for (std::uint32_t tick = 1; tick < kNightVoteTicks; ++tick) play.Tick(kSilent);
    CHECK(play.run().field().phase == SurvivorsPhase::kRunning);
    CHECK(play.run().field().night.open);
  }
}

TEST_CASE("le vote de Nuit relève les héros à terre, et un joueur parti n'y vote pas",
          "[survivors]") {
  SurvivorsTeamPlay play = WonTeam(1);
  play.mutable_run().field_for_tests().allies.front().hero.down = true;
  play.mutable_run().field_for_tests().allies.front().hero.hp = 0;
  play.MarkLeft(1);
  // Le bulletin de l'absent ne compte pas ; celui du présent suffit.
  const std::array<std::optional<bool>, 2> both{std::nullopt, false};
  play.Tick(Ballots(both));
  REQUIRE(play.run().field().phase == SurvivorsPhase::kNightVote);
  const std::array<std::optional<bool>, 1> present{true};
  play.Tick(Ballots(present));
  REQUIRE(play.run().field().night.open);
  const SurvivorsHero& raised = HeroAt(play.run().field(), 1);
  CHECK_FALSE(raised.down);
  CHECK(raised.hp > 0);
}

TEST_CASE("une équipe sans joueur présent s'arrête sur sa victoire", "[survivors]") {
  SurvivorsTeamPlay play = WonTeam(1);
  play.MarkLeft(0);
  play.MarkLeft(1);
  play.Tick(kSilent);
  CHECK(play.run().field().phase == SurvivorsPhase::kOver);
  CHECK(play.run().tally().outcome == SurvivorsOutcome::kVictory);
}

TEST_CASE("quitter le vote de Nuit garde la victoire", "[survivors]") {
  SurvivorsRun run = WonTeam(1).run();
  run.Abandon();
  CHECK(run.field().phase == SurvivorsPhase::kOver);
  CHECK(run.tally().outcome == SurvivorsOutcome::kVictory);
}

TEST_CASE("le journal coop rejoue le vote et la Nuit", "[survivors]") {
  SurvivorsTeamPlay play = WonTeam(1);
  const std::array<std::optional<bool>, 2> both{true, true};
  play.Tick(Ballots(both));
  REQUIRE(play.run().field().night.open);
  Inputs walking{};
  walking[0].heading = 8;
  for (std::uint32_t tick = 0; tick < 500; ++tick) play.Tick(walking);
  const auto decoded = DecodeSurvivorsTeamJournal(EncodeSurvivorsTeamJournal(play.journal()));
  REQUIRE(decoded);
  const auto digest = ReplaySurvivorsTeam(Rules(), *decoded);
  REQUIRE(digest);
  CHECK(*digest == SurvivorsDigest(play.run().field()));
}

// Deux clients, trame à trame : le vote reste confirmé tic par tic, un bulletin
// d'un vote passé n'y compte pas, et l'empreinte ne diverge jamais.
TEST_CASE("deux clients votent la Nuit au même tic", "[survivors]") {
  const auto client = [](std::size_t local) {
    auto run = SurvivorsRun::Start(Rules(), TeamOf(1));
    REQUIRE(run);
    return SurvivorsMatch(std::move(*run), local, kInputDelayTicks);
  };
  SurvivorsMatch first = client(0);
  SurvivorsMatch second = client(1);
  std::array<SurvivorsTeamInput, 2> inputs{};
  const auto exchange = [&] {
    (void)first.PushLocal(inputs[0]);
    (void)second.PushLocal(inputs[1]);
    if (const auto frame = first.TakeFrame()) CHECK(second.Receive(0, *frame));
    if (const auto frame = second.TakeFrame()) CHECK(first.Receive(1, *frame));
    first.Advance();
    second.Advance();
  };
  for (std::uint32_t tick = 0;
       tick < kMostTicks && first.confirmed().field().phase != SurvivorsPhase::kNightVote; ++tick) {
    exchange();
  }
  REQUIRE(first.confirmed().field().phase == SurvivorsPhase::kNightVote);
  const std::uint8_t serial = first.confirmed().field().vote_serial;

  // Deux bulletins pour un vote déjà clos, au même index que « continuer ».
  for (SurvivorsTeamInput& input : inputs) {
    input.ballot = kNightGoBallot;
    input.ballot_vote = static_cast<std::uint8_t>(serial - 1U);
  }
  exchange();
  inputs = {};
  for (std::uint32_t tick = 0; tick < 50; ++tick) exchange();
  REQUIRE(first.confirmed().field().phase == SurvivorsPhase::kNightVote);

  SECTION("les deux continuent") {
    for (SurvivorsTeamInput& input : inputs) {
      input.ballot = kNightGoBallot;
      input.ballot_vote = serial;
    }
    exchange();
    inputs = {};
    for (std::uint32_t tick = 0; tick < 200; ++tick) exchange();
    CHECK(first.confirmed().field().night.open);
    CHECK(second.confirmed().field().night.open);
    CHECK(first.confirmed().tally().night_from_step == second.confirmed().tally().night_from_step);
  }
  SECTION("l'un part pendant le vote, l'autre continue") {
    first.Leave(1);
    inputs[0].ballot = kNightGoBallot;
    inputs[0].ballot_vote = serial;
    (void)first.PushLocal(inputs[0]);
    for (std::uint32_t tick = 0; tick < 100; ++tick) {
      (void)first.PushLocal({});
      first.Advance();
    }
    CHECK(first.confirmed().field().night.open);
  }
  CHECK_FALSE(first.diverged());
  CHECK_FALSE(second.diverged());
}

}  // namespace
}  // namespace ro::sim
