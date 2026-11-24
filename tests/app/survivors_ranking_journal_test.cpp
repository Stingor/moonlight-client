// LE JOURNAL D'UNE PARTIE CLASSÉE, DU CLIENT AU SERVEUR : la session l'envoie en
// morceaux avant `END` et le renvoie avec lui, le serveur simulé ne range que
// la partie dont le journal est arrivé entier, et le fichier qui le garde
// pendant l'attente ne rend que le journal de sa propre partie.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/survivors_ranking.h"
#include "ro/net/ui_caps.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_journal.h"
#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_score.h"
#include "ro/sim/survivors_state.h"
#include "ro/sim/survivors_week.h"

#include "support/survivors_golden.h"
#include "support/survivors_ranking_server.h"
#include "support/temp_directory.h"
#include "survivors/survivors_file.h"
#include "survivors/survivors_pending.h"
#include "survivors/survivors_ranking_session.h"

namespace {

namespace rn = ro::net;
namespace sim = ro::sim;
namespace ts = ro::test_support;
using moonclient::SurvivorsPendingResult;
using moonclient::SurvivorsRankingNoticeKind;
using moonclient::SurvivorsRankingNow;
using moonclient::SurvivorsRankingSession;
using moonclient::SurvivorsRunEnd;
using moonclient::SurvivorsRunRanking;
using moonclient::SurvivorsTicketRequest;

constexpr const char* kServerKey = "127.0.0.1:5121";
// La première version de règles dont une partie classée part avec son journal.
constexpr std::uint16_t kRuleset = sim::kFirstJournalRuleset;
constexpr std::uint32_t kAlice = 150001;
constexpr std::uint32_t kAccount = 2000001;
constexpr std::int64_t kMsPerSecond = 1000;
constexpr std::int64_t kFrameMs = 16;
// Le mercredi 21 octobre 2026, à midi UTC : loin d'un changement de semaine.
constexpr sim::CivilDate kBenchDay{.year = 2026, .month = 10, .day = 21};
constexpr std::int64_t kBenchHour = 12;
// Un journal de deux morceaux pleins et d'un reste : trois trames.
constexpr std::size_t kJournalRest = 7;
constexpr std::size_t kJournalSize = 2 * rn::kSurvivorsJournalChunkSize + kJournalRest;
constexpr std::size_t kJournalFrames = 3;

[[nodiscard]] std::int64_t BenchStartUtcS() {
  return sim::DayOfCivilDate(kBenchDay) * sim::kSecondsPerDay + kBenchHour * sim::kSecondsPerHour;
}

// Des octets que rien ne décode : le serveur simulé range un journal sans le lire.
[[nodiscard]] std::vector<std::uint8_t> BytesOfSize(std::size_t size) {
  constexpr std::size_t kByteValues = 251;
  std::vector<std::uint8_t> bytes(size);
  for (std::size_t index = 0; index < size; ++index) {
    bytes[index] = static_cast<std::uint8_t>(index % kByteValues);
  }
  return bytes;
}

// La partie en or courte, arrêtée par une chute à son dernier pas.
[[nodiscard]] sim::SurvivorsTally ShortTally() {
  sim::SurvivorsTally tally = ts::kGoldenTally;
  tally.outcome = sim::SurvivorsOutcome::kFell;
  return tally;
}

[[nodiscard]] std::uint16_t OpcodeOf(std::span<const std::uint8_t> frame) {
  constexpr unsigned kBitsPerByte = 8;
  return static_cast<std::uint16_t>(frame[0] | (frame[1] << kBitsPerByte));
}

// LE BANC : la session et le serveur simulé sur une même horloge.
struct Bench {
  Bench()
      : server(ts::ServingSetup(kRuleset, ts::kGoldenArenaId, ts::kGoldenClassId)),
        session(kRuleset) {
    server.AddCharacter(kAlice, kAccount, "Alice");
    Advance(0);
  }

  void Advance(std::int64_t ms) {
    elapsed_ms += ms;
    server.SetNowMs(BenchStartUtcS() * kMsPerSecond + elapsed_ms);
    session.Tick(SurvivorsRankingNow{.steady_ms = elapsed_ms,
                                     .utc_s = BenchStartUtcS() + elapsed_ms / kMsPerSecond});
    Collect();
  }

  // Le personnage entre en jeu : poignée de main, annonce du service, carte.
  void Connect() {
    session.NoteCharacter(kServerKey, kAlice, "Alice");
    session.NoteHandshakeVerified();
    Deliver(server.AnnounceCaps(kAlice, rn::kUiCapSurvivors));
    session.NoteMapEntered();
  }

  // Ce que la session émet, relevé puis reçu par le serveur ; ses réponses.
  [[nodiscard]] ts::SurvivorsRankingServer::Frames Ship() {
    ts::SurvivorsRankingServer::Frames replies;
    for (std::vector<std::uint8_t>& frame : session.TakeOutgoing()) {
      for (std::vector<std::uint8_t>& reply : server.Receive(kAlice, frame)) {
        replies.push_back(std::move(reply));
      }
      sent.push_back(std::move(frame));
    }
    return replies;
  }

  void Deliver(const ts::SurvivorsRankingServer::Frames& frames) {
    for (const std::vector<std::uint8_t>& frame : frames) {
      switch (OpcodeOf(frame)) {
        case rn::kSurvivorsTicketOpcode:
          session.NoteFrame(rn::DecodeSurvivorsTicket(frame).value());
          break;
        case rn::kSurvivorsResultOpcode:
          results.push_back(rn::DecodeSurvivorsResult(frame).value());
          session.NoteFrame(results.back());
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
    static_cast<void>(session.TakePendingChanges());
    for (auto& notice : session.TakeNotices()) notices.push_back(notice.kind);
  }

  // Une partie classée demandée, accordée et jouée jusqu'à son bilan ; rend
  // son jeton.
  [[nodiscard]] std::uint32_t PlayRanked() {
    REQUIRE(session.AskTicket(SurvivorsTicketRequest{.arena_id = ts::kGoldenArenaId,
                                                     .class_id = ts::kGoldenClassId,
                                                     .board = rn::SurvivorsBoardKind::kRanked,
                                                     .arena_key = "pillar_arena",
                                                     .class_key = "mage",
                                                     .neutral_start = true}) ==
            SurvivorsRunRanking::kAwaiting);
    Deliver(Ship());
    REQUIRE(session.ranked_ticket() != nullptr);
    const std::uint32_t ticket = session.ranked_ticket()->ticket;
    const sim::SurvivorsTally tally = ShortTally();
    Advance((std::int64_t{tally.survived_steps / sim::kStepsPerSecond} + 1) * kMsPerSecond);
    sent.clear();
    return ticket;
  }

  // Les opcodes des trames parties depuis la fin de `PlayRanked`.
  [[nodiscard]] std::vector<std::uint16_t> SentOpcodes() const {
    std::vector<std::uint16_t> opcodes;
    for (const std::vector<std::uint8_t>& frame : sent) opcodes.push_back(OpcodeOf(frame));
    return opcodes;
  }

  [[nodiscard]] std::size_t CountOf(SurvivorsRankingNoticeKind kind) const {
    return static_cast<std::size_t>(std::count(notices.begin(), notices.end(), kind));
  }

  ts::SurvivorsRankingServer server;
  SurvivorsRankingSession session;
  std::int64_t elapsed_ms = 0;
  std::vector<std::vector<std::uint8_t>> sent;
  std::vector<rn::SurvivorsResult> results;
  std::vector<SurvivorsRankingNoticeKind> notices;
};

// Les trames d'un journal de trois morceaux, puis son `END`.
[[nodiscard]] std::vector<std::uint16_t> JournalThenEnd() {
  std::vector<std::uint16_t> opcodes(kJournalFrames, rn::kSurvivorsJournalOpcode);
  opcodes.push_back(rn::kSurvivorsEndOpcode);
  return opcodes;
}

[[nodiscard]] bool Accepted(const rn::SurvivorsResult& result) {
  return result.verdict == rn::SurvivorsVerdict::kAccepted ||
         result.verdict == rn::SurvivorsVerdict::kPersonalBest;
}

// Un vrai journal, qui se décode : celui que le fichier en attente contrôle.
constexpr std::uint64_t kSeed = 20261124;
constexpr std::uint32_t kTicket = 0xA1B2C3D4;
constexpr std::uint32_t kFinalStep = 900;

[[nodiscard]] std::vector<std::uint8_t> RealJournal(std::uint64_t seed = kSeed) {
  sim::SurvivorsJournal journal;
  journal.ruleset_version = kRuleset;
  journal.start = sim::SurvivorsStart{.seed = seed, .class_id = 1, .arena_id = 2};
  journal.entries = {{.step = 40, .kind = sim::JournalKind::kHeading, .value = 16}};
  journal.final_step = kFinalStep;
  return sim::EncodeSurvivorsJournal(journal);
}

// L'entrée en attente dont `journal` est le journal.
[[nodiscard]] SurvivorsPendingResult EntryOf(const std::vector<std::uint8_t>& journal) {
  return SurvivorsPendingResult{
      .server_key = kServerKey,
      .character_id = kAlice,
      .character_name = "Alice",
      .ticket = kTicket,
      .issued_at_utc_s = BenchStartUtcS(),
      .ruleset = kRuleset,
      .arena_key = "midgard_plains",
      .class_key = "mage",
      .board_key = "ranked",
      .seed = kSeed,
      .components =
          sim::EndComponentsOf(ShortTally(), static_cast<std::uint32_t>(journal.size())).value()};
}

}  // namespace

TEST_CASE("Journal classé : il part en morceaux avant END, et le serveur le range entier",
          "[app][survivors]") {
  const std::vector<std::uint8_t> journal = BytesOfSize(kJournalSize);
  Bench bench;
  bench.Connect();
  const std::uint32_t ticket = bench.PlayRanked();
  bench.session.ReportEnd(SurvivorsRunEnd{.tally = ShortTally(), .journal = journal});
  const auto replies = bench.Ship();

  CHECK(bench.SentOpcodes() == JournalThenEnd());
  REQUIRE(bench.session.pending().size() == 1);
  const SurvivorsPendingResult entry = bench.session.pending().front();
  CHECK(entry.components.journal_bytes == kJournalSize);
  REQUIRE(bench.session.journal_of(entry) != nullptr);
  CHECK(*bench.session.journal_of(entry) == journal);

  bench.Deliver(replies);
  REQUIRE(bench.results.size() == 1);
  CHECK(Accepted(bench.results.front()));
  CHECK(bench.results.front().score == sim::SurvivorsScore(ShortTally()));
  CHECK(bench.session.pending().empty());
  CHECK(bench.session.journal_of(entry) == nullptr);
  const std::vector<std::uint8_t>* ranged = bench.server.JournalOf(kAlice, ticket);
  REQUIRE(ranged != nullptr);
  CHECK(*ranged == journal);
  CHECK(bench.CountOf(SurvivorsRankingNoticeKind::kJournalUnsent) == 0);
  CHECK(bench.server.journal_faults() == 0);
  CHECK(bench.server.cuts() == 0);
}

TEST_CASE("Journal classé : un verdict perdu le fait repartir avec END, et la réponse se redit",
          "[app][survivors]") {
  const std::vector<std::uint8_t> journal = BytesOfSize(kJournalSize);
  Bench bench;
  bench.Connect();
  const std::uint32_t ticket = bench.PlayRanked();
  bench.session.ReportEnd(SurvivorsRunEnd{.tally = ShortTally(), .journal = journal});
  // Le serveur a rangé la partie ; sa réponse se perd avec la liaison.
  static_cast<void>(bench.Ship());
  REQUIRE(bench.session.pending().size() == 1);

  bench.sent.clear();
  bench.Connect();
  bench.Advance(kFrameMs);
  const auto replies = bench.Ship();
  // Le renvoi redit tout : le serveur tait les morceaux d'un jeton consommé.
  CHECK(bench.SentOpcodes() == JournalThenEnd());
  bench.Deliver(replies);
  REQUIRE(bench.results.size() == 1);
  CHECK(Accepted(bench.results.front()));
  CHECK(bench.session.pending().empty());
  const std::vector<std::uint8_t>* ranged = bench.server.JournalOf(kAlice, ticket);
  REQUIRE(ranged != nullptr);
  CHECK(*ranged == journal);
  CHECK(bench.server.journal_faults() == 0);
  CHECK(bench.server.cuts() == 0);
}

TEST_CASE("Journal classé : sans journal, END part seul et le serveur refuse la partie",
          "[app][survivors]") {
  Bench bench;
  bench.Connect();
  const std::uint32_t ticket = bench.PlayRanked();
  bench.session.ReportEnd(SurvivorsRunEnd{.tally = ShortTally()});
  const auto replies = bench.Ship();
  CHECK(bench.SentOpcodes() == std::vector<std::uint16_t>{rn::kSurvivorsEndOpcode});

  bench.Deliver(replies);
  REQUIRE(bench.results.size() == 1);
  CHECK(bench.results.front().verdict == rn::SurvivorsVerdict::kJournalMissing);
  CHECK(bench.CountOf(SurvivorsRankingNoticeKind::kJournalUnsent) == 1);
  CHECK(bench.CountOf(SurvivorsRankingNoticeKind::kVerdict) == 1);
  CHECK(bench.session.pending().empty());
  CHECK(bench.server.JournalOf(kAlice, ticket) == nullptr);
  CHECK(bench.server.cuts() == 0);
}

TEST_CASE("Journal classé : une entrée relue du carnet repart avec le journal qu'on lui rend",
          "[app][survivors]") {
  const std::vector<std::uint8_t> journal = BytesOfSize(kJournalSize);
  Bench bench;
  bench.Connect();
  const std::uint32_t ticket = bench.PlayRanked();
  bench.session.ReportEnd(SurvivorsRunEnd{.tally = ShortTally(), .journal = journal});
  // Le client s'arrête avant que rien ne parte : seul le carnet garde l'entrée.
  const std::vector<SurvivorsPendingResult> kept(bench.session.pending().begin(),
                                                 bench.session.pending().end());
  REQUIRE(kept.size() == 1);

  SECTION("son journal relu du disque, la partie se range") {
    bench.session = SurvivorsRankingSession(kRuleset);
    bench.session.LoadPending(kept);
    bench.session.HoldJournal(kept.front(), journal);
    bench.Advance(0);
    bench.Connect();
    bench.Advance(kFrameMs);
    const auto replies = bench.Ship();
    CHECK(bench.SentOpcodes() == JournalThenEnd());
    bench.Deliver(replies);
    REQUIRE(bench.results.size() == 1);
    CHECK(Accepted(bench.results.front()));
    const std::vector<std::uint8_t>* ranged = bench.server.JournalOf(kAlice, ticket);
    REQUIRE(ranged != nullptr);
    CHECK(*ranged == journal);
  }
  SECTION("son journal perdu, END part seul et le serveur la refuse") {
    bench.session = SurvivorsRankingSession(kRuleset);
    bench.session.LoadPending(kept);
    bench.Advance(0);
    bench.Connect();
    bench.Advance(kFrameMs);
    const auto replies = bench.Ship();
    CHECK(bench.SentOpcodes() == std::vector<std::uint16_t>{rn::kSurvivorsEndOpcode});
    CHECK(bench.CountOf(SurvivorsRankingNoticeKind::kJournalUnsent) == 1);
    bench.Deliver(replies);
    REQUIRE(bench.results.size() == 1);
    CHECK(bench.results.front().verdict == rn::SurvivorsVerdict::kJournalMissing);
  }
  CHECK(bench.session.pending().empty());
  CHECK(bench.server.cuts() == 0);
}

TEST_CASE("Journal classé : le journal d'une entrée que la session ne tient pas ne se garde pas",
          "[app][survivors]") {
  const std::vector<std::uint8_t> journal = RealJournal();
  SurvivorsRankingSession session(kRuleset);
  session.HoldJournal(EntryOf(journal), journal);
  CHECK(session.journal_of(EntryOf(journal)) == nullptr);

  session.LoadPending({EntryOf(journal)});
  session.HoldJournal(EntryOf(journal), journal);
  REQUIRE(session.journal_of(EntryOf(journal)) != nullptr);
  // Un second journal pour la même entrée ne remplace pas le premier.
  session.HoldJournal(EntryOf(journal), BytesOfSize(kJournalRest));
  CHECK(*session.journal_of(EntryOf(journal)) == journal);
  // Recharger le carnet oublie les journaux tenus.
  session.LoadPending({EntryOf(journal)});
  CHECK(session.journal_of(EntryOf(journal)) == nullptr);
}

TEST_CASE("Serveur simulé : un morceau en désordre annule le transfert, et END se refuse",
          "[app][survivors]") {
  const std::vector<std::uint8_t> journal = BytesOfSize(kJournalSize);
  Bench bench;
  bench.Connect();
  const std::uint32_t ticket = bench.PlayRanked();
  const std::vector<std::vector<std::uint8_t>> chunks =
      rn::EncodeSurvivorsJournalChunks(ticket, journal);
  REQUIRE(chunks.size() == kJournalFrames);

  // Un morceau d'un jeton qui n'est pas ouvert se tait, sans faute.
  CHECK(bench.server.Receive(kAlice, rn::EncodeSurvivorsJournalChunks(ticket + 1, journal).front())
            .empty());
  CHECK(bench.server.journal_faults() == 0);

  // Le premier, puis le troisième : le trou annule tout, même la suite.
  CHECK(bench.server.Receive(kAlice, chunks[0]).empty());
  CHECK(bench.server.Receive(kAlice, chunks[2]).empty());
  CHECK(bench.server.journal_faults() == 1);
  CHECK(bench.server.Receive(kAlice, chunks[1]).empty());
  CHECK(bench.server.journal_faults() == 2);

  bench.session.ReportEnd(SurvivorsRunEnd{.tally = ShortTally(), .journal = journal});
  // Seul `END` arrive : les morceaux de la session se perdent ici.
  std::vector<std::vector<std::uint8_t>> outgoing = bench.session.TakeOutgoing();
  REQUIRE(outgoing.size() == kJournalFrames + 1);
  bench.Deliver(bench.server.Receive(kAlice, outgoing.back()));
  REQUIRE(bench.results.size() == 1);
  CHECK(bench.results.front().verdict == rn::SurvivorsVerdict::kJournalMissing);
  CHECK(bench.server.JournalOf(kAlice, ticket) == nullptr);
  CHECK(bench.server.cuts() == 0);
}

TEST_CASE("Serveur simulé : un transfert repris du décalage 0 remplace le transfert coupé",
          "[app][survivors]") {
  const std::vector<std::uint8_t> journal = BytesOfSize(kJournalSize);
  Bench bench;
  bench.Connect();
  const std::uint32_t ticket = bench.PlayRanked();
  const std::vector<std::vector<std::uint8_t>> chunks =
      rn::EncodeSurvivorsJournalChunks(ticket, journal);
  // Un premier transfert s'arrête à son premier morceau.
  CHECK(bench.server.Receive(kAlice, chunks[0]).empty());

  bench.session.ReportEnd(SurvivorsRunEnd{.tally = ShortTally(), .journal = journal});
  bench.Deliver(bench.Ship());
  REQUIRE(bench.results.size() == 1);
  CHECK(Accepted(bench.results.front()));
  const std::vector<std::uint8_t>* ranged = bench.server.JournalOf(kAlice, ticket);
  REQUIRE(ranged != nullptr);
  CHECK(*ranged == journal);
  CHECK(bench.server.journal_faults() == 0);
}

TEST_CASE("Journal en attente : écrit une fois, relu pour sa seule partie, puis retiré",
          "[app][survivors]") {
  const ts::TempDirectory root;
  const std::vector<std::uint8_t> journal = RealJournal();
  const SurvivorsPendingResult entry = EntryOf(journal);
  CHECK_FALSE(moonclient::LoadPendingJournal(root.path(), entry).has_value());

  REQUIRE(moonclient::KeepPendingJournal(root.path(), entry, journal).has_value());
  CHECK(moonclient::LoadPendingJournal(root.path(), entry) == journal);
  // Une seconde écriture ne remplace pas le fichier.
  REQUIRE(
      moonclient::KeepPendingJournal(root.path(), entry, BytesOfSize(kJournalRest)).has_value());
  CHECK(moonclient::LoadPendingJournal(root.path(), entry) == journal);

  // Le nom ne dit pas le serveur : une entrée du même nom, d'une autre taille,
  // d'une autre graine ou d'une autre version de règles, n'en reçoit rien.
  SurvivorsPendingResult other_size = entry;
  ++other_size.components.journal_bytes;
  CHECK_FALSE(moonclient::LoadPendingJournal(root.path(), other_size).has_value());
  SurvivorsPendingResult other_seed = entry;
  ++other_seed.seed;
  CHECK_FALSE(moonclient::LoadPendingJournal(root.path(), other_seed).has_value());
  SurvivorsPendingResult other_ruleset = entry;
  ++other_ruleset.ruleset;
  CHECK_FALSE(moonclient::LoadPendingJournal(root.path(), other_ruleset).has_value());
  // Un autre jeton a un autre fichier, qui n'existe pas.
  SurvivorsPendingResult other_ticket = entry;
  ++other_ticket.ticket;
  CHECK_FALSE(moonclient::LoadPendingJournal(root.path(), other_ticket).has_value());

  moonclient::DropPendingJournal(root.path(), entry);
  CHECK_FALSE(std::filesystem::exists(moonclient::PendingJournalPath(root.path(), entry)));
  CHECK_FALSE(moonclient::LoadPendingJournal(root.path(), entry).has_value());
}

TEST_CASE("Journal en attente : un fichier qui ne se décode pas n'est celui de personne",
          "[app][survivors]") {
  const ts::TempDirectory root;
  const std::vector<std::uint8_t> garbage = BytesOfSize(kJournalRest);
  SurvivorsPendingResult entry = EntryOf(garbage);
  REQUIRE(moonclient::KeepPendingJournal(root.path(), entry, garbage).has_value());
  CHECK_FALSE(moonclient::LoadPendingJournal(root.path(), entry).has_value());
}

TEST_CASE("Journal en attente : seuls les fichiers d'un jeton mort depuis longtemps se retirent",
          "[app][survivors]") {
  const ts::TempDirectory root;
  const std::int64_t now = BenchStartUtcS();
  const std::vector<std::uint8_t> journal = RealJournal();
  SurvivorsPendingResult dead = EntryOf(journal);
  dead.issued_at_utc_s = now - moonclient::kPendingJournalKeptS - 1;
  SurvivorsPendingResult alive = EntryOf(journal);
  alive.ticket = kTicket + 1;
  alive.issued_at_utc_s = now - moonclient::kPendingJournalKeptS;
  REQUIRE(moonclient::KeepPendingJournal(root.path(), dead, journal).has_value());
  REQUIRE(moonclient::KeepPendingJournal(root.path(), alive, journal).has_value());
  // Deux fichiers d'un autre nom, que rien ne touche.
  const std::filesystem::path folder =
      moonclient::SurvivorsSavePath(root.path(), moonclient::kPendingJournalFolder);
  const std::filesystem::path stray = folder / "notes.msvj";
  const std::filesystem::path other = folder / "1_2_3.txt";
  root.WriteFile(std::filesystem::relative(stray, root.path()), journal);
  root.WriteFile(std::filesystem::relative(other, root.path()), journal);

  CHECK(moonclient::PrunePendingJournals(root.path(), now) == 1);
  CHECK_FALSE(std::filesystem::exists(moonclient::PendingJournalPath(root.path(), dead)));
  CHECK(std::filesystem::exists(moonclient::PendingJournalPath(root.path(), alive)));
  CHECK(std::filesystem::exists(stray));
  CHECK(std::filesystem::exists(other));
  // Rien de plus au second passage, ni dans une installation sans dossier.
  CHECK(moonclient::PrunePendingJournals(root.path(), now) == 0);
  const ts::TempDirectory empty;
  CHECK(moonclient::PrunePendingJournals(empty.path(), now) == 0);
}
