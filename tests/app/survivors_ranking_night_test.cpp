// LA NUIT AU CLASSEMENT : une seconde fin, jointe à la victoire classée que le
// serveur vient d'accepter. Son jeton reprend la graine de cette partie, son
// score est son temps, et rien ne l'ouvre sans cette victoire.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/survivors_ranking.h"
#include "ro/net/ui_caps.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_score.h"
#include "ro/sim/survivors_state.h"
#include "ro/sim/survivors_week.h"

#include "game/survivors_ranking_desk.h"
#include "support/survivors_golden.h"
#include "support/survivors_ranking_server.h"
#include "survivors/survivors_pending.h"
#include "survivors/survivors_ranking_session.h"
#include "survivors/survivors_save.h"

namespace {

namespace rn = ro::net;
namespace sim = ro::sim;
namespace ts = ro::test_support;
using moonclient::SurvivorsBoardKind;
using moonclient::SurvivorsPendingResult;
using moonclient::SurvivorsRankingNoticeKind;
using moonclient::SurvivorsRankingNow;
using moonclient::SurvivorsRankingSession;
using moonclient::SurvivorsRunEnd;
using moonclient::SurvivorsRunRanking;
using moonclient::SurvivorsTicketRequest;

constexpr std::uint32_t kAlice = 150001;
constexpr std::uint32_t kAccount = 2000001;
constexpr const char* kServerKey = "127.0.0.1:5121";
constexpr std::uint16_t kRuleset = sim::kSurvivorsRulesetVersion;
constexpr std::int64_t kMsPerSecond = 1000;
constexpr std::uint32_t kMinuteSteps = 60 * sim::kStepsPerSecond;
constexpr std::uint32_t kWonAt = 16 * kMinuteSteps;

[[nodiscard]] std::int64_t StartUtcS() {
  return sim::DayOfCivilDate(sim::CivilDate{.year = 2026, .month = 12, .day = 16}) *
         sim::kSecondsPerDay;
}

// Une partie gagnée à 16:00, puis `night_steps` de Nuit.
[[nodiscard]] sim::SurvivorsTally Won(std::uint32_t night_steps = 0) {
  return sim::SurvivorsTally{.survived_steps = kWonAt + night_steps,
                             .kills = 4000 + night_steps / 10,
                             .boss_kills = 5,
                             .kill_points = 80000 + night_steps,
                             .level = 40,
                             .outcome = sim::SurvivorsOutcome::kVictory,
                             .night_from_step = night_steps == 0 ? 0 : kWonAt};
}

[[nodiscard]] std::uint16_t OpcodeOf(std::span<const std::uint8_t> frame) {
  constexpr unsigned kBitsPerByte = 8;
  return static_cast<std::uint16_t>(frame[0] | (frame[1] << kBitsPerByte));
}

struct Bench {
  Bench()
      : server(ts::ServingSetup(kRuleset, ts::kGoldenArenaId, ts::kGoldenClassId)),
        session(kRuleset) {
    server.AddCharacter(kAlice, kAccount, "Alice");
    Advance(0);
    Connect();
  }

  void Advance(std::int64_t ms) {
    elapsed_ms += ms;
    server.SetNowMs(StartUtcS() * kMsPerSecond + elapsed_ms);
    session.Tick(SurvivorsRankingNow{.steady_ms = elapsed_ms,
                                     .utc_s = StartUtcS() + elapsed_ms / kMsPerSecond});
    Collect();
  }

  void Connect() {
    session.NoteCharacter(kServerKey, kAlice, "Alice");
    session.NoteHandshakeVerified();
    Deliver(server.AnnounceCaps(kAlice, rn::kUiCapSurvivors));
    session.NoteMapEntered();
  }

  // Ce que la session émet, reçu par le serveur, et ses réponses rendues.
  void Exchange() {
    ts::SurvivorsRankingServer::Frames replies;
    for (std::vector<std::uint8_t>& frame : session.TakeOutgoing()) {
      for (std::vector<std::uint8_t>& reply : server.Receive(kAlice, frame)) {
        replies.push_back(std::move(reply));
      }
      sent.push_back(std::move(frame));
    }
    Deliver(replies);
  }

  void Deliver(const ts::SurvivorsRankingServer::Frames& frames) {
    for (const std::vector<std::uint8_t>& frame : frames) {
      switch (OpcodeOf(frame)) {
        case rn::kSurvivorsTicketOpcode:
          session.NoteFrame(rn::DecodeSurvivorsTicket(frame).value());
          break;
        case rn::kSurvivorsResultOpcode:
          session.NoteFrame(rn::DecodeSurvivorsResult(frame).value());
          break;
        case rn::kSurvivorsBoardOpcode:
          session.NoteFrame(rn::DecodeSurvivorsBoard(frame).value());
          break;
        case rn::kSurvivorsServiceOpcode:
          session.NoteService(rn::DecodeSurvivorsService(frame).value());
          break;
        default:
          FAIL("trame inattendue");
      }
    }
    Collect();
  }

  void Collect() {
    for (const auto& change : session.TakePendingChanges()) changes.push_back(change);
    for (const auto& notice : session.TakeNotices()) notices.push_back(notice);
  }

  [[nodiscard]] std::size_t CountOf(SurvivorsRankingNoticeKind kind) const {
    return static_cast<std::size_t>(
        std::ranges::count_if(notices, [kind](const auto& notice) { return notice.kind == kind; }));
  }

  // Une partie demandée, jouée et rapportée avec ce bilan ; sa graine.
  std::uint64_t Play(const sim::SurvivorsTally& tally,
                     rn::SurvivorsBoardKind board = rn::SurvivorsBoardKind::kRanked) {
    REQUIRE(session.AskTicket(SurvivorsTicketRequest{.arena_id = ts::kGoldenArenaId,
                                                     .class_id = ts::kGoldenClassId,
                                                     .board = board,
                                                     .arena_key = "pillar_arena",
                                                     .class_key = "mage",
                                                     .neutral_start = true}) ==
            SurvivorsRunRanking::kAwaiting);
    Exchange();
    REQUIRE(session.ranked_ticket() != nullptr);
    const std::uint64_t seed = session.ranked_ticket()->seed;
    Advance(std::int64_t{tally.survived_steps / sim::kStepsPerSecond + 1} * kMsPerSecond);
    session.ReportEnd(SurvivorsRunEnd{.tally = tally, .journal = journal});
    return seed;
  }

  // La Nuit de la partie tout juste rapportée, demandée puis tenue.
  void HoldNight(std::uint32_t night_steps) {
    session.AskNight();
    Exchange();
    Advance(std::int64_t{night_steps / sim::kStepsPerSecond + 1} * kMsPerSecond);
  }

  ts::SurvivorsRankingServer server;
  SurvivorsRankingSession session;
  std::int64_t elapsed_ms = 0;
  std::vector<std::uint8_t> journal = std::vector<std::uint8_t>(3000, 7);
  std::vector<std::vector<std::uint8_t>> sent;
  std::vector<moonclient::SurvivorsPendingChange> changes;
  std::vector<moonclient::SurvivorsRankingNotice> notices;
};

}  // namespace

TEST_CASE("Nuit classée : une seconde fin, jugée à son temps, sans toucher à la première",
          "[app][survivors]") {
  constexpr std::uint32_t kNight = 6 * kMinuteSteps;
  Bench bench;
  const std::uint64_t seed = bench.Play(Won());
  // LE VERDICT DE LA VICTOIRE N'EST PAS ENCORE REVENU : la Nuit se demande quand
  // même, et le serveur a jugé la victoire avant de la lire.
  bench.HoldNight(kNight);
  REQUIRE(bench.session.run_result().has_value());
  CHECK(bench.session.run_result()->score == sim::SurvivorsScore(Won()));
  REQUIRE(bench.session.night_state() == SurvivorsRunRanking::kRanked);
  CHECK(moonclient::HudRankedOf(bench.session, SurvivorsBoardKind::kRanked));

  bench.journal.resize(9000, 8);
  bench.session.ReportNight(SurvivorsRunEnd{.tally = Won(kNight), .journal = bench.journal});
  REQUIRE(bench.session.pending().size() == 1);
  const SurvivorsPendingResult entry = bench.session.pending().front();
  CHECK(entry.board_key == moonclient::kNightBoardKey);
  CHECK(entry.seed == seed);
  bench.Exchange();

  REQUIRE(bench.session.night_result().has_value());
  CHECK(bench.session.night_result()->verdict == rn::SurvivorsVerdict::kPersonalBest);
  CHECK(bench.session.night_result()->score == kNight);
  CHECK(bench.session.night_result()->rank == 1);
  CHECK(bench.session.pending().empty());
  CHECK(bench.CountOf(SurvivorsRankingNoticeKind::kScoreMismatch) == 0);
  // Le verdict de la partie reste le sien.
  CHECK(bench.session.run_result()->score == sim::SurvivorsScore(Won()));
  const std::vector<std::uint8_t>* kept = bench.server.JournalOf(kAlice, entry.ticket);
  REQUIRE(kept != nullptr);
  CHECK(*kept == bench.journal);

  // L'écran de fin dit les deux rangs, la Nuit en millisecondes.
  const auto ranking = moonclient::SummaryRankOf(bench.session, SurvivorsBoardKind::kRanked);
  REQUIRE(ranking.has_value());
  REQUIRE(ranking->night.has_value());
  CHECK(ranking->night->status == ro::ui::SurvivorsRankStatus::kPersonalBest);
  CHECK(ranking->night->best_score == std::uint64_t{kNight} * sim::kSurvivorsStepMs);

  // Le tableau des Nuits a sa page, et celui des parties la sienne.
  const rn::SurvivorsBoardAsk board{.ruleset = kRuleset,
                                    .arena_id = ts::kGoldenArenaId,
                                    .class_id = ts::kGoldenClassId,
                                    .board = rn::SurvivorsBoardKind::kNight};
  bench.Advance(moonclient::kSurvivorsBoardCadenceMs);
  REQUIRE(bench.session.AskBoard(board));
  bench.Exchange();
  const moonclient::SurvivorsBoardShown shown{.arena_id = ts::kGoldenArenaId,
                                              .class_id = ts::kGoldenClassId};
  moonclient::SurvivorsRankingRowsHeld held;
  const ro::ui::SurvivorsRankingView view =
      moonclient::RankingViewOf(bench.session, bench.session.now(), held, shown, "");
  CHECK_FALSE(view.ranked.received);
  REQUIRE(view.night.rows.size() == 1);
  CHECK(view.night.rows.front().score == std::uint64_t{kNight} * sim::kSurvivorsStepMs);
  CHECK(view.night.own_rank == 1);
  CHECK(bench.server.cuts() == 0);
}

TEST_CASE("Nuit classée : une seule par victoire, et jamais sans elle", "[app][survivors]") {
  Bench bench;
  SECTION("la même victoire n'en ouvre pas deux") {
    bench.Play(Won());
    bench.HoldNight(kMinuteSteps);
    REQUIRE(bench.session.night_state() == SurvivorsRunRanking::kRanked);
    const std::size_t sent = bench.sent.size();
    bench.session.AskNight();
    bench.Exchange();
    CHECK(bench.sent.size() == sent);
    // Forgée, la seconde demande est refusée par le serveur.
    bench.Advance(60 * kMsPerSecond);
    const auto replies = bench.server.Receive(
        kAlice, *rn::EncodeSurvivorsBegin({.ruleset = kRuleset,
                                           .arena_id = ts::kGoldenArenaId,
                                           .class_id = ts::kGoldenClassId,
                                           .board = rn::SurvivorsBoardKind::kNight}));
    REQUIRE(replies.size() == 1);
    CHECK(rn::DecodeSurvivorsTicket(replies.front())->result !=
          rn::SurvivorsTicketResult::kGranted);
  }
  SECTION("une victoire refusée n'en demande pas") {
    sim::SurvivorsTally impossible = Won();
    impossible.level = ts::kTestBoundLevel + 1;
    bench.Play(impossible);
    bench.Exchange();
    REQUIRE(bench.session.run_result()->verdict == rn::SurvivorsVerdict::kImplausible);
    bench.HoldNight(kMinuteSteps);
    CHECK(bench.session.night_state() == SurvivorsRunRanking::kFree);
  }
  SECTION("une chute n'en ouvre pas, même demandée") {
    sim::SurvivorsTally fell = Won();
    fell.outcome = sim::SurvivorsOutcome::kFell;
    bench.Play(fell);
    bench.HoldNight(kMinuteSteps);
    CHECK(bench.session.night_state() == SurvivorsRunRanking::kFree);
    CHECK(bench.CountOf(SurvivorsRankingNoticeKind::kTicketRefused) == 1);
  }
  SECTION("le défi de la semaine n'en classe pas") {
    bench.Play(Won(), rn::SurvivorsBoardKind::kChallenge);
    const std::size_t sent = bench.sent.size();
    bench.HoldNight(kMinuteSteps);
    CHECK(bench.session.night_state() == SurvivorsRunRanking::kFree);
    CHECK(bench.sent.size() > sent);  // la fin du défi, et elle seule
    CHECK(OpcodeOf(bench.sent.back()) == rn::kSurvivorsEndOpcode);
  }
  CHECK(bench.server.cuts() == 0);
}

TEST_CASE("Nuit classée : figée par la coupure, elle attend et repart", "[app][survivors]") {
  constexpr std::uint32_t kNight = 4 * kMinuteSteps;
  Bench bench;
  bench.Play(Won());
  bench.HoldNight(kNight);
  REQUIRE(bench.session.night_state() == SurvivorsRunRanking::kRanked);
  const std::size_t sent = bench.sent.size();
  bench.session.ReportNight(
      SurvivorsRunEnd{.tally = Won(kNight), .journal = bench.journal, .frozen_by_link_loss = true});
  bench.session.NoteHandshakeLost();
  bench.Collect();
  CHECK(bench.session.TakeOutgoing().empty());
  CHECK(bench.sent.size() == sent);
  // Le carnet la reçoit tout de suite, avec son journal tenu.
  REQUIRE_FALSE(bench.changes.empty());
  CHECK(bench.changes.back().kind == moonclient::SurvivorsPendingChangeKind::kAdd);
  CHECK(bench.changes.back().entry.board_key == moonclient::kNightBoardKey);
  CHECK(bench.session.journal_of(bench.changes.back().entry) != nullptr);

  bench.Advance(60 * kMsPerSecond);
  bench.Connect();
  bench.Advance(16);
  bench.Exchange();
  REQUIRE(bench.session.night_result().has_value());
  CHECK(bench.session.night_result()->score == kNight);
  CHECK(bench.session.pending().empty());
  CHECK(bench.server.cuts() == 0);
}

TEST_CASE("Nuit classée : un temps nul ne part pas, et un redémarrage la perd",
          "[app][survivors]") {
  Bench bench;
  bench.Play(Won());
  bench.HoldNight(kMinuteSteps);
  SECTION("partie aussitôt") {
    sim::SurvivorsTally at_once = Won();
    at_once.night_from_step = kWonAt;
    bench.session.ReportNight(SurvivorsRunEnd{.tally = at_once, .journal = bench.journal});
    CHECK(bench.session.pending().empty());
    CHECK_FALSE(bench.session.submitted_night().has_value());
  }
  SECTION("le serveur a redémarré") {
    bench.server.Restart();
    bench.Connect();
    bench.session.ReportNight(
        SurvivorsRunEnd{.tally = Won(kMinuteSteps), .journal = bench.journal});
    bench.Exchange();
    REQUIRE(bench.session.night_result().has_value());
    CHECK(bench.session.night_result()->verdict == rn::SurvivorsVerdict::kUnknownTicket);
    CHECK(bench.CountOf(SurvivorsRankingNoticeKind::kResultLost) == 1);
  }
}

TEST_CASE("Nuit classée : rejouer aussitôt attend la cadence du serveur, et reste classé",
          "[app][survivors]") {
  Bench bench;
  bench.Play(Won());
  bench.session.AskNight();
  bench.Exchange();
  REQUIRE(bench.session.night_state() == SurvivorsRunRanking::kRanked);
  // Trois secondes de Nuit, puis « Rejouer ».
  bench.Advance(3 * kMsPerSecond);
  bench.session.ReportNight(
      SurvivorsRunEnd{.tally = Won(3 * sim::kStepsPerSecond), .journal = bench.journal});
  bench.Exchange();
  bench.session.ForgetRun();
  const std::size_t sent = bench.sent.size();
  REQUIRE(bench.session.AskTicket(SurvivorsTicketRequest{.arena_id = ts::kGoldenArenaId,
                                                         .class_id = ts::kGoldenClassId,
                                                         .board = rn::SurvivorsBoardKind::kRanked,
                                                         .arena_key = "pillar_arena",
                                                         .class_key = "mage",
                                                         .neutral_start = true}) ==
          SurvivorsRunRanking::kAwaiting);
  // Retenue, et son échéance avec elle.
  bench.Exchange();
  CHECK(bench.sent.size() == sent);
  bench.Advance(5 * kMsPerSecond);
  bench.Exchange();
  CHECK(bench.sent.size() == sent);
  CHECK(bench.session.run_state() == SurvivorsRunRanking::kAwaiting);
  bench.Advance(3 * kMsPerSecond);
  bench.Exchange();
  CHECK(bench.sent.size() == sent + 1);
  CHECK(bench.session.run_state() == SurvivorsRunRanking::kRanked);
  CHECK(bench.CountOf(SurvivorsRankingNoticeKind::kTicketRefused) == 0);
}
