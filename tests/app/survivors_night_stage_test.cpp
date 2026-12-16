// LA NUIT SANS FIN À L'ÉCRAN : la victoire la propose sans rien choisir à la
// place du joueur, elle est créditée avant, et la Nuit n'ajoute que la sienne.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/survivors_records.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"

#include "game/survivors_book_mode.h"
#include "game/survivors_meta_desk.h"
#include "support/survivors_night_fixture.h"
#include "support/temp_directory.h"
#include "survivors/survivors_book.h"
#include "survivors/survivors_file.h"
#include "survivors/survivors_save.h"
#include "survivors/survivors_stage.h"

using moonclient::kArrivalMs;
using moonclient::SurvivorsBookMode;
using moonclient::SurvivorsEnding;
using moonclient::SurvivorsIntent;
using moonclient::SurvivorsSave;
using moonclient::SurvivorsScreen;
using moonclient::SurvivorsStage;
using ro::sim::kSurvivorsStepMs;
using ro::sim::SurvivorsOutcome;
using ro::sim::SurvivorsTally;
using ro::test_support::NightRules;
using ro::test_support::NightStart;
using ro::test_support::TempDirectory;

namespace {

constexpr std::uint32_t kMostFrames = 20000;
constexpr std::uint32_t kGuardFrames = 50;

// Une image : la première offre d'un choix se prend, un coffre se passe.
[[nodiscard]] SurvivorsIntent Passing(const SurvivorsStage& stage) {
  SurvivorsIntent intent;
  intent.proceed = stage.accepts_input();
  if (stage.screen() == SurvivorsScreen::kChoosing && stage.accepts_input())
    intent.answer.emplace();
  return intent;
}

void PlayFrames(SurvivorsStage& stage, std::uint32_t frames) {
  for (std::uint32_t frame = 0; frame < frames; ++frame) {
    stage.Advance(kSurvivorsStepMs, Passing(stage));
  }
}

// Un étage qui propose la Nuit, sa garde levée.
void WinRun(SurvivorsStage& stage) {
  stage.Open();
  REQUIRE(stage.Begin(NightRules(), std::nullopt, NightStart()).has_value());
  stage.Loaded();
  stage.Advance(kArrivalMs, SurvivorsIntent{});
  for (std::uint32_t frame = 0;
       frame < kMostFrames && stage.screen() != SurvivorsScreen::kNightOffer; ++frame) {
    stage.Advance(kSurvivorsStepMs, Passing(stage));
  }
  REQUIRE(stage.screen() == SurvivorsScreen::kNightOffer);
}

void LiftGuard(SurvivorsStage& stage) {
  for (std::uint32_t frame = 0; frame < kGuardFrames; ++frame) {
    stage.Advance(kSurvivorsStepMs, SurvivorsIntent{});
  }
  REQUIRE(stage.accepts_input());
}

// Quitte la Nuit depuis la pause.
void LeaveNight(SurvivorsStage& stage) {
  for (std::uint32_t frame = 0; frame < kMostFrames && stage.screen() != SurvivorsScreen::kPlaying;
       ++frame) {
    stage.Advance(kSurvivorsStepMs, Passing(stage));
  }
  stage.Advance(kSurvivorsStepMs, SurvivorsIntent{.escape = true});
  REQUIRE(stage.screen() == SurvivorsScreen::kPaused);
  stage.Advance(kSurvivorsStepMs, SurvivorsIntent{.abandon = true});
}

}  // namespace

TEST_CASE("Nuit à l'écran : la victoire la propose, et attend le joueur", "[app][survivors]") {
  SurvivorsStage stage;
  WinRun(stage);
  REQUIRE(stage.ending() != nullptr);
  CHECK(stage.ending()->tally.outcome == SurvivorsOutcome::kVictory);
  CHECK_FALSE(stage.ending()->victory.has_value());
  // Ni le temps, ni un clic ailleurs, ni Échap ne choisissent pour lui.
  const std::uint32_t step = stage.play()->run().field().step;
  for (std::uint32_t frame = 0; frame < kMostFrames; ++frame) {
    stage.Advance(kSurvivorsStepMs, SurvivorsIntent{.escape = true, .proceed = true});
  }
  CHECK(stage.screen() == SurvivorsScreen::kNightOffer);
  CHECK(stage.play()->run().field().step == step);

  stage.Advance(kSurvivorsStepMs, SurvivorsIntent{.night = false});
  CHECK(stage.screen() == SurvivorsScreen::kSummary);
  CHECK(stage.ending()->tally.night_from_step == 0);
}

TEST_CASE("Nuit à l'écran : un clic dans la garde ne choisit rien", "[app][survivors]") {
  SurvivorsStage stage;
  WinRun(stage);
  stage.Advance(kSurvivorsStepMs, SurvivorsIntent{.night = true});
  CHECK(stage.screen() == SurvivorsScreen::kNightOffer);
}

TEST_CASE("Nuit à l'écran : la quitter garde la victoire et le temps tenu", "[app][survivors]") {
  SurvivorsStage stage;
  WinRun(stage);
  const SurvivorsTally won = stage.ending()->tally;
  LiftGuard(stage);
  stage.Advance(kSurvivorsStepMs, SurvivorsIntent{.night = true});
  REQUIRE(stage.screen() == SurvivorsScreen::kPlaying);
  PlayFrames(stage, 100);
  SECTION("depuis la pause") { LeaveNight(stage); }
  SECTION("quand la liaison tombe") { CHECK(stage.Freeze()); }
  // Pas de voile de la mort : le héros est debout.
  REQUIRE(stage.screen() == SurvivorsScreen::kSummary);
  const SurvivorsEnding& ending = *stage.ending();
  CHECK(ending.tally.outcome == SurvivorsOutcome::kVictory);
  CHECK(ending.tally.night_from_step == won.survived_steps);
  CHECK(ro::sim::NightStepsOf(ending.tally) > 0);
  REQUIRE(ending.victory.has_value());
  CHECK(ending.victory->tally == won);
  CHECK(moonclient::VictoryOf(ending).tally == won);
}

TEST_CASE("Nuit à l'écran : y tomber montre la mort, et le bilan reste une victoire",
          "[app][survivors]") {
  SurvivorsStage stage;
  WinRun(stage);
  LiftGuard(stage);
  stage.Advance(kSurvivorsStepMs, SurvivorsIntent{.night = true});
  // Immobile, le héros finit par tomber, bien avant la garde de la Nuit.
  for (std::uint32_t frame = 0; frame < kMostFrames && stage.screen() != SurvivorsScreen::kDying;
       ++frame) {
    REQUIRE(stage.screen() != SurvivorsScreen::kNightOffer);
    REQUIRE(stage.screen() != SurvivorsScreen::kWon);
    stage.Advance(kSurvivorsStepMs, Passing(stage));
  }
  REQUIRE(stage.screen() == SurvivorsScreen::kDying);
  PlayFrames(stage, 200);
  CHECK(stage.screen() == SurvivorsScreen::kSummary);
  CHECK(stage.ending()->tally.outcome == SurvivorsOutcome::kVictory);
  CHECK(stage.ending()->victory.has_value());
}

TEST_CASE("Nuit à l'écran : la liaison perdue devant l'offre donne le bilan de la victoire",
          "[app][survivors]") {
  SurvivorsStage stage;
  WinRun(stage);
  CHECK(stage.Freeze());
  CHECK(stage.screen() == SurvivorsScreen::kSummary);
  CHECK(stage.ending()->tally.outcome == SurvivorsOutcome::kVictory);
}

TEST_CASE("Nuit au carnet : la victoire se verse avant, la Nuit n'ajoute que la sienne",
          "[app][survivors]") {
  const TempDirectory root;
  const auto saved = [&root] { return moonclient::SurvivorsSaveFile().Load(root.path()).save; };
  SurvivorsStage stage;
  SurvivorsBookMode book;
  WinRun(stage);
  REQUIRE(stage.entered() == SurvivorsScreen::kNightOffer);
  bool told_at_victory = true;
  SECTION("la victoire s'est écrite tout de suite") {
    book.FollowEntered(stage, NightRules(), root.path());
    REQUIRE(book.credited());
    CHECK(saved().album.counters.runs == 1);
    CHECK(saved().meta.zeny >= 500);
  }
  SECTION("le disque l'avait refusée : elle se reprend avec la Nuit") { told_at_victory = false; }
  const std::uint64_t victory_zeny = saved().meta.zeny;

  LiftGuard(stage);
  stage.Advance(kSurvivorsStepMs, SurvivorsIntent{.night = true});
  // Immobile, le héros finirait par tomber : quelques secondes suffisent.
  PlayFrames(stage, 400);
  const SurvivorsTally won = stage.play()->run().field().night.victory;
  CHECK(stage.play()->run().tally().kills > won.kills);
  LeaveNight(stage);
  REQUIRE(stage.entered() == SurvivorsScreen::kSummary);
  book.FollowEntered(stage, NightRules(), root.path());
  const SurvivorsSave whole = saved();

  // En deux fois ou d'un bloc, la même partie rapporte la même chose.
  SurvivorsEnding at_once = *stage.ending();
  at_once.victory.reset();
  SurvivorsSave other;
  (void)moonclient::CreditRun(NightRules(), other, at_once, NightStart(), 0);
  CHECK(whole.meta.zeny == other.meta.zeny);
  CHECK(whole.meta.zeny_earned == other.meta.zeny_earned);
  CHECK(whole.album.counters == other.album.counters);
  CHECK(whole.album.counters.runs == 1);
  if (told_at_victory) CHECK(whole.meta.zeny >= victory_zeny);

  // La Nuit a son tableau, au temps tenu.
  const moonclient::SurvivorsBoard* nights = moonclient::FindBoard(
      whole, NightRules().classes.front().key,
      ro::sim::FindArena(NightRules(), NightStart().arena_id)->key, moonclient::kNightBoardKey, {});
  REQUIRE(nights != nullptr);
  REQUIRE(nights->runs.size() == 1);
  CHECK(nights->runs.front().score == ro::sim::NightStepsOf(stage.ending()->tally));
  REQUIRE(book.credit().has_value());
  CHECK(book.credit()->night_rank == std::optional<std::size_t>(0));
  // Et il se relit aux records, à son temps.
  moonclient::SurvivorsRecordRowsHeld held;
  const ro::ui::SurvivorsRecordsView records =
      moonclient::RecordsViewOf(NightRules(), whole, 0, std::nullopt, held, NightStart().arena_id);
  REQUIRE(records.night_runs.size() == 1);
  CHECK(records.night_runs.front().survived_ms ==
        std::uint64_t{ro::sim::NightStepsOf(stage.ending()->tally)} * kSurvivorsStepMs);
  CHECK(records.team_night_runs.empty());

  // Une occasion de plus ne verse rien de plus.
  book.Credit(stage, NightRules(), root.path());
  CHECK(saved() == whole);
}

TEST_CASE("Nuit écrite : la fin d'une partie garde le pas de sa victoire", "[app][survivors]") {
  SurvivorsEnding ending;
  ending.tally.survived_steps = 60000;
  ending.tally.outcome = SurvivorsOutcome::kVictory;
  ending.tally.night_from_step = 45000;
  const auto read = moonclient::DecodeSurvivorsEnding(moonclient::EncodeSurvivorsEnding(ending));
  REQUIRE(read.has_value());
  CHECK(*read == ending);
  // Une Nuit d'après la fin ne se lit pas.
  ending.tally.night_from_step = 60001;
  CHECK_FALSE(moonclient::DecodeSurvivorsEnding(moonclient::EncodeSurvivorsEnding(ending)));
}

// ── L'ÉQUIPE ───────────────────────────────────────────────────────────────

namespace {

// Deux étages en lockstep, jusqu'à l'offre de la Nuit, gardes levées.
struct WonDuo {
  SurvivorsStage first;
  SurvivorsStage second;

  WonDuo() {
    for (SurvivorsStage* stage : {&first, &second}) {
      stage->Open();
      REQUIRE(stage->BeginCoop(NightRules(), std::nullopt, NightStart(1), stage == &first ? 0U : 1U,
                               4));
      stage->Loaded();
    }
    for (std::uint32_t frame = 0;
         frame < kMostFrames && first.screen() != SurvivorsScreen::kNightOffer; ++frame) {
      Frame({}, {});
    }
    for (std::uint32_t frame = 0; frame < kGuardFrames; ++frame) Frame({}, {});
    REQUIRE(first.screen() == SurvivorsScreen::kNightOffer);
    REQUIRE(second.screen() == SurvivorsScreen::kNightOffer);
  }
  void Frame(const SurvivorsIntent& mine, const SurvivorsIntent& theirs) {
    first.Advance(kSurvivorsStepMs, mine);
    second.Advance(kSurvivorsStepMs, theirs);
    while (auto payload = first.TakeCoopFrame()) second.CoopReceive(0, *payload);
    while (auto payload = second.TakeCoopFrame()) first.CoopReceive(1, *payload);
  }
};

}  // namespace

TEST_CASE("Nuit en équipe : le vote garde l'équipe réunie, puis la Nuit s'ouvre chez tous",
          "[app][survivors]") {
  WonDuo duo;
  // Tant qu'on vote, la partie n'est pas finie : personne ne quitte l'équipe.
  CHECK_FALSE(duo.first.coop_over());
  CHECK(duo.first.ending()->tally.outcome == SurvivorsOutcome::kVictory);
  duo.Frame({.night = true}, {.night = true});
  for (std::uint32_t frame = 0; frame < 200; ++frame) duo.Frame({}, {});
  CHECK(duo.first.match()->confirmed().field().night.open);
  CHECK(duo.second.match()->confirmed().field().night.open);
  CHECK(duo.first.screen() != SurvivorsScreen::kNightOffer);
  CHECK_FALSE(duo.first.match()->diverged());
  CHECK_FALSE(duo.second.match()->diverged());
}

TEST_CASE("Nuit en équipe : s'arrêter mène droit au bilan", "[app][survivors]") {
  WonDuo duo;
  duo.Frame({.night = false}, {.night = false});
  for (std::uint32_t frame = 0; frame < 50; ++frame) duo.Frame({}, {});
  CHECK(duo.first.coop_over());
  CHECK(duo.first.screen() == SurvivorsScreen::kSummary);
  CHECK(duo.second.screen() == SurvivorsScreen::kSummary);
  CHECK(duo.first.ending()->tally.outcome == SurvivorsOutcome::kVictory);
}
