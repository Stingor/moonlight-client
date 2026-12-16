// LA NUIT CLASSÉE DE BOUT EN BOUT : une vraie partie gagnée, son envoi à l'offre,
// et sa Nuit coupée, gardée au carnet avec son journal.

#include <cstdint>
#include <optional>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/survivors_journal.h"
#include "ro/sim/survivors_rules.h"

#include "support/survivors_night_fixture.h"
#include "support/survivors_ranking_bench.h"
#include "survivors/survivors_file.h"
#include "survivors/survivors_save.h"

using namespace ranking_bench;  // NOLINT : le banc de cet essai

TEST_CASE("Classement survivors : la Nuit d'une partie gagnée, coupée, attend au carnet",
          "[app][survivors]") {
  const sim::SurvivorsRules& rules = ts::NightRules();
  Bench bench(ts::ServingSetup(sim::kSurvivorsRulesetVersion, ts::kTerrainArenaId,
                               rules.classes.front().class_id));
  bench.Deliver(bench.server.AnnounceCaps(kAlice, bench.mode.caps()));
  bench.book.ChooseArena(rules, ts::kTerrainArenaId);
  bench.book.Choose(SurvivorsBoardKind::kRanked);
  const auto asked = bench.mode.Launch(bench.book, rules, bench.root.path(), kLocalSeed);
  REQUIRE(asked.has_value());
  bench.Pump();
  const auto settled = bench.mode.Settle(bench.book, rules, bench.root.path());
  REQUIRE(settled.has_value());
  REQUIRE(bench.stage.Begin(rules, std::nullopt, settled->start, settled->board).has_value());
  bench.stage.Loaded();
  const auto frame = [&bench](std::optional<bool> night) {
    moonclient::SurvivorsIntent intent{.proceed = true, .night = night};
    if (bench.stage.screen() == SurvivorsScreen::kChoosing) intent.answer.emplace();
    bench.stage.Advance(sim::kSurvivorsStepMs, intent);
    bench.elapsed_ms += sim::kSurvivorsStepMs;
  };
  for (int frames = 0; bench.stage.screen() != SurvivorsScreen::kNightOffer; ++frames) {
    REQUIRE(frames < kMostFrames);
    frame(std::nullopt);
    bench.mode.FollowNight(bench.stage);
  }
  // LA VICTOIRE PART À L'OFFRE, avant que le joueur ne choisisse.
  bench.mode.FollowEnded(bench.stage, false);
  bench.Pump();
  REQUIRE(bench.mode.session().run_result().has_value());
  CHECK(bench.mode.session().run_result()->verdict == rn::SurvivorsVerdict::kPersonalBest);
  CHECK(bench.Save().pending_results.empty() == false);
  bench.Pump();
  CHECK(bench.Save().pending_results.empty());

  for (int frames = 0; frames < 200; ++frames) frame(true);
  REQUIRE(bench.stage.play()->run().field().night.open);
  bench.mode.FollowNight(bench.stage);
  bench.Pump();
  REQUIRE(bench.mode.session().night_state() == SurvivorsRunRanking::kRanked);

  // LA COUPURE : la Nuit est une fin, écrite sans attendre une image de plus.
  REQUIRE(bench.stage.Freeze());
  bench.mode.FollowEnded(bench.stage, true);
  bench.mode.Flush(bench.root.path());
  const moonclient::SurvivorsSave saved = bench.Save();
  REQUIRE(saved.pending_results.size() == 1);
  const moonclient::SurvivorsPendingResult& entry = saved.pending_results.front();
  CHECK(entry.board_key == moonclient::kNightBoardKey);
  CHECK(entry.seed == settled->start.seed);
  CHECK(moonclient::LoadPendingJournal(bench.root.path(), entry) ==
        sim::EncodeSurvivorsJournal(bench.stage.play()->journal()));
  CHECK(bench.server.cuts() == 0);
}
