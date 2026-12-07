// LE JOURNAL DE L'ARMURERIE DEPUIS LE BUREAU — contre un serveur en boucle
// locale : l'onglet qui s'ouvre demande les plus récentes, une fois ; « Plus
// anciennes » part avec le curseur de la plus ancienne ligne lue ; un geste
// fait relit le journal une fois, quand tout s'est tu ; une page refusée pour
// sa vitesse se redemande après une seconde. Aucune boucle de lecture.

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/armory_batch.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/world.h"
#include "ro/ui/armory_journal.h"
#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "items/armory_desk.h"
#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using moonclient::ArmoryDesk;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::sim::kArmoryManyMost;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryLogFrame;
using ro::test_support::ArmoryLogLineSpec;
using ro::test_support::ArmorySetFrame;
using ro::test_support::ArmorySetStyleFrame;
using ro::test_support::ArmorySetStyleSpec;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint32_t kNowMs = 10'000;
constexpr int kSilenceMs = 150;
constexpr std::uint16_t kSet = 1;
constexpr std::uint16_t kOtherSet = 2;
constexpr std::uint32_t kPage = 50;
constexpr std::uint32_t kRetryMs = 1000;
// Deux lignes lues : la plus ancienne porte ce curseur.
constexpr std::uint64_t kNewest = 9;
constexpr std::uint64_t kOldest = 8;
constexpr std::uint8_t kRenameAction = 11;
// [op:2][len:2][cmd:1][arg:4][before:8].
constexpr std::size_t kLogRequestBytes = 17;
// Une commande groupée : [op:2][len:2][cmd:1][arg:4], puis 4 par entrée ;
// `arg` est son numéro de demande.
constexpr std::size_t kManyHeadBytes = 9;
constexpr std::size_t kEntryBytes = 4;
constexpr std::size_t kManyRequestAt = 5;
// Dix-sept dagues rangées : une commande pleine, puis une.
constexpr std::uint32_t kDagger = 1201;
constexpr std::uint8_t kWeaponType = 5;
constexpr std::uint32_t kFirstPiece = 101;
constexpr std::size_t kSeventeen = 17;

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}

// LA DEMANDE D'UNE PAGE, octet par octet.
[[nodiscard]] std::vector<std::uint8_t> LogRequest(std::uint64_t before,
                                                   std::uint32_t limit = kPage) {
  std::vector<std::uint8_t> bytes =
      ro::test_support::Opened(ro::proto::CzMoonlightArmoryCmd::kOpcode);
  bytes.push_back(Wire(ArmoryCommand::kLog));
  ro::test_support::PutU32(bytes, limit);
  ro::test_support::PutU64(bytes, before);
  return ro::test_support::Sealed(std::move(bytes));
}

struct Bench {
  LoopbackServer server;
  ro::net::Connection link;
  ro::sim::World world;
  ArmoryWindowState state;
  ArmoryDesk desk;
  std::uint32_t now_ms = kNowMs;

  Bench() : link(ro::test::Connect(server)) {
    world.session().armory_protocol = ro::net::kArmoryProtocolPieces;
    world.session().server_rules_received = true;
  }

  void Feed(std::vector<std::uint8_t> bytes) {
    REQUIRE(desk.ApplyFrame(FrameOf(std::move(bytes)), now_ms) == ro::net::FrameOutcome::kApplied);
  }
  void Do(ArmoryWindowAction asked = {}) { desk.Apply(asked, state, link, world, now_ms); }
  [[nodiscard]] bool Silent() { return server.Receive(1, kSilenceMs).empty(); }

  // L'OUVERTURE, `stored` dagues rangées, un set, et la règle 40 ; l'onglet
  // Journal ouvert.
  void Open(std::size_t stored = 0) {
    desk.Toggle(state, link, world, now_ms);
    REQUIRE(ro::test_support::WithoutOpenSerial(server.Receive(ArmoryCommandFrame(0, 0).size())) ==
            ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
    std::vector<ArmoryEntrySpec> entries;
    for (std::size_t rank = 0; rank < stored; ++rank) {
      entries.push_back({.piece_no = kFirstPiece + static_cast<std::uint32_t>(rank),
                         .where = static_cast<std::uint8_t>(ro::sim::ArmoryWhere::kStored),
                         .item_id = kDagger,
                         .type = kWeaponType,
                         .location = ro::sim::kEquipWeapon});
    }
    const auto total = static_cast<std::uint16_t>(entries.size());
    Feed(ArmoryListStartFrame(total, kMaxPieces, {}));
    if (!entries.empty()) {
      Feed(ArmoryListFrame(entries));
    }
    Feed(ArmoryListEndFrame(total));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = total}));
    Feed(ArmorySetFrame({.set_no = kSet, .order = 1, .name = "Un"}));
    Feed(ArmorySetFrame({.set_no = kOtherSet, .order = 2, .name = "Deux"}));
    world.session().armory_organize_served = true;
    state.tab = ArmoryTab::kJournal;
  }

  // UNE PAGE DE DEUX LIGNES, dont il reste des plus anciennes, et son verdict.
  void FeedPage() {
    const std::vector<ArmoryLogLineSpec> lines = {
        {.cursor = kNewest, .action = kRenameAction, .set_no = kSet, .set_name = "Un"},
        {.cursor = kOldest, .action = kRenameAction, .set_no = kSet, .set_name = "Un"}};
    Feed(ArmoryLogFrame(lines));
    Feed(ArmoryVerdictFrame(
        {.cmd = Wire(ArmoryCommand::kLog), .arg = kPage, .count = 2, .remaining = 1}));
  }

  // L'ONGLET OUVERT : la première page demandée, lue.
  void ReadFirstPage(std::size_t stored = 0) {
    Open(stored);
    Do();
    REQUIRE(server.Receive(kLogRequestBytes) == LogRequest(0));
    FeedPage();
    Do();
  }

  [[nodiscard]] const ro::ui::ArmoryJournalView& Journal() {
    desk.Compose({}, world);
    REQUIRE(desk.view().journal != nullptr);
    return *desk.view().journal;
  }
};

}  // namespace

TEST_CASE("Armurerie, journal : l'onglet qui s'ouvre lit les plus récentes, une fois",
          "[app][armory][journal]") {
  Bench bench;
  bench.Open();
  bench.Do();
  CHECK(bench.server.Receive(kLogRequestBytes) == LogRequest(0));
  CHECK(bench.Journal().asking);
  // UNE SEULE DEMANDE tant qu'elle attend.
  bench.Do();
  CHECK(bench.Silent());

  bench.FeedPage();
  bench.Do();
  const ro::ui::ArmoryJournalView& journal = bench.Journal();
  CHECK_FALSE(journal.asking);
  CHECK(journal.read);
  CHECK(journal.more);
  REQUIRE(journal.lines.size() == 2);
  CHECK(journal.lines[0].cursor == kNewest);
  CHECK(journal.lines[0].set == "Un");
  // LA PAGE LUE NE SE DIT PAS, et rien ne se relit de soi.
  CHECK(bench.desk.notice().empty());
  bench.now_ms += 10 * kRetryMs;
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie, journal : sans son onglet, ou sans organisation, rien ne se lit",
          "[app][armory][journal]") {
  Bench bench;
  bench.Open();
  SECTION("un autre onglet") {
    bench.state.tab = ArmoryTab::kSets;
    bench.Do();
    CHECK(bench.Silent());
  }
  SECTION("la règle 40 absente : ni lecture ni onglet") {
    bench.world.session().armory_organize_served = false;
    bench.Do();
    CHECK(bench.Silent());
    bench.desk.Compose({}, bench.world);
    CHECK(bench.desk.view().journal == nullptr);
  }
}

TEST_CASE("Armurerie, journal : Plus anciennes et Actualiser", "[app][armory][journal]") {
  Bench bench;
  bench.ReadFirstPage();
  SECTION("Plus anciennes part avec le curseur de la plus ancienne ligne lue") {
    bench.Do({.verb = ArmoryVerb::kLogOlder});
    CHECK(bench.server.Receive(kLogRequestBytes) == LogRequest(kOldest));
  }
  SECTION("Actualiser relit les plus récentes") {
    bench.Do({.verb = ArmoryVerb::kLogRefresh});
    CHECK(bench.server.Receive(kLogRequestBytes) == LogRequest(0));
  }
}

TEST_CASE("Armurerie, journal : un geste fait se relit une fois, quand tout s'est tu",
          "[app][armory][journal]") {
  constexpr std::uint8_t kTeal = static_cast<std::uint8_t>(ro::ui::ArmorySetHue::kTeal);
  Bench bench;
  bench.ReadFirstPage();
  // DEUX GESTES EN VOL : la marque de deux sets.
  const std::uint32_t arg = ro::sim::ArmorySetStyleArg(kSet, kTeal, false);
  const std::uint32_t other_arg = ro::sim::ArmorySetStyleArg(kOtherSet, kTeal, false);
  bench.Do({.verb = ArmoryVerb::kStyleSet, .set_no = kSet, .color = kTeal});
  REQUIRE(bench.server.Receive(ArmoryCommandFrame(0, 0).size()) ==
          ArmoryCommandFrame(Wire(ArmoryCommand::kSetStyle), arg));
  bench.Do({.verb = ArmoryVerb::kStyleSet, .set_no = kOtherSet, .color = kTeal});
  REQUIRE(bench.server.Receive(ArmoryCommandFrame(0, 0).size()) ==
          ArmoryCommandFrame(Wire(ArmoryCommand::kSetStyle), other_arg));
  // PAS PENDANT QU'UN GESTE ATTEND, même quand l'autre est fait.
  bench.Do();
  CHECK(bench.Silent());
  const std::vector<ArmorySetStyleSpec> styles = {{.set_no = kSet, .color = kTeal}};
  bench.Feed(ArmorySetStyleFrame(styles));
  bench.Feed(
      ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetStyle), .arg = arg, .piece_no = kSet}));
  bench.Do();
  CHECK(bench.Silent());

  const std::vector<ArmorySetStyleSpec> other = {{.set_no = kOtherSet, .color = kTeal}};
  bench.Feed(ArmorySetStyleFrame(other));
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kSetStyle), .arg = other_arg, .piece_no = kOtherSet}));
  bench.Do();
  CHECK(bench.server.Receive(kLogRequestBytes) == LogRequest(0));
  bench.FeedPage();
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie, journal : un geste groupé se relit à sa fin, pas entre ses commandes",
          "[app][armory][journal]") {
  Bench bench;
  bench.ReadFirstPage(kSeventeen);
  std::vector<std::uint32_t> pieces;
  for (std::size_t rank = 0; rank < kSeventeen; ++rank) {
    pieces.push_back(kFirstPiece + static_cast<std::uint32_t>(rank));
  }
  bench.Do({.verb = ArmoryVerb::kWithdrawMany, .entries = pieces});
  const std::vector<std::uint8_t> first =
      bench.server.Receive(kManyHeadBytes + kArmoryManyMost * kEntryBytes);
  REQUIRE(first.size() == kManyHeadBytes + kArmoryManyMost * kEntryBytes);
  const std::uint32_t request = ro::test_support::ReadU32(first, kManyRequestAt);
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kWithdrawMany),
                                 .arg = request,
                                 .count = static_cast<std::uint16_t>(kArmoryManyMost)}));
  // ENTRE DEUX COMMANDES, rien n'attend, mais le geste court.
  bench.Do();
  CHECK(bench.Silent());
  bench.now_ms += ro::sim::ArmoryManyPaceMs(ArmoryCommand::kWithdrawMany, kArmoryManyMost);
  bench.Do();
  const std::vector<std::uint8_t> second = bench.server.Receive(kManyHeadBytes + kEntryBytes);
  REQUIRE(second.size() == kManyHeadBytes + kEntryBytes);
  CHECK(second[ro::test_support::kArmoryCommandAt] == Wire(ArmoryCommand::kWithdrawMany));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kWithdrawMany),
                                 .arg = ro::test_support::ReadU32(second, kManyRequestAt),
                                 .count = 1}));
  bench.Do();
  CHECK(bench.server.Receive(kLogRequestBytes) == LogRequest(0));
}

TEST_CASE("Armurerie, journal : un geste groupé refusé en partie se relit aussi",
          "[app][armory][journal]") {
  constexpr std::size_t kTwo = 2;
  Bench bench;
  bench.ReadFirstPage(kTwo);
  bench.Do({.verb = ArmoryVerb::kWithdrawMany, .entries = {kFirstPiece, kFirstPiece + 1}});
  const std::vector<std::uint8_t> sent = bench.server.Receive(kManyHeadBytes + kTwo * kEntryBytes);
  REQUIRE(sent.size() == kManyHeadBytes + kTwo * kEntryBytes);
  const std::uint32_t request = ro::test_support::ReadU32(sent, kManyRequestAt);
  SECTION("une pièce prise, la seconde refusée : le journal se relit") {
    bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kWithdrawMany),
                                   .result = Wire(ArmoryResult::kNoPiece),
                                   .arg = request,
                                   .piece_no = 2,
                                   .count = 1}));
    bench.Do();
    CHECK(bench.server.Receive(kLogRequestBytes) == LogRequest(0));
  }
  SECTION("rien de pris : rien ne s'est écrit, rien ne se relit") {
    bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kWithdrawMany),
                                   .result = Wire(ArmoryResult::kNoPiece),
                                   .arg = request,
                                   .piece_no = 1}));
    bench.Do();
    CHECK(bench.Silent());
  }
}

TEST_CASE("Armurerie, journal : une page refusée pour sa vitesse se redemande après une seconde",
          "[app][armory][journal]") {
  Bench bench;
  bench.ReadFirstPage();
  bench.Do({.verb = ArmoryVerb::kLogOlder});
  REQUIRE(bench.server.Receive(kLogRequestBytes) == LogRequest(kOldest));
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kLog), .result = Wire(ArmoryResult::kTooFast), .arg = kPage}));
  bench.Do();
  // LE REFUS NE SE DIT PAS : l'onglet montre la lecture qui attend.
  CHECK(bench.desk.notice().empty());
  CHECK(bench.Journal().asking);
  bench.now_ms += kRetryMs - 1;
  bench.Do();
  CHECK(bench.Silent());
  bench.now_ms += 1;
  bench.Do();
  CHECK(bench.server.Receive(kLogRequestBytes) == LogRequest(kOldest));
}

TEST_CASE("Armurerie, journal : après une page sans réponse, la réponse en retard ne compte pas",
          "[app][armory][journal]") {
  constexpr std::uint32_t kShorter = kPage - 1;
  Bench bench;
  bench.ReadFirstPage();
  bench.Do({.verb = ArmoryVerb::kLogOlder});
  REQUIRE(bench.server.Receive(kLogRequestBytes) == LogRequest(kOldest));
  bench.now_ms += ro::sim::kArmoryOrderGraceMs + 1;
  bench.Do();
  CHECK_FALSE(bench.Journal().asking);
  // REDEMANDÉE, ELLE PREND UNE AUTRE TAILLE.
  bench.Do({.verb = ArmoryVerb::kLogOlder});
  REQUIRE(bench.server.Receive(kLogRequestBytes) == LogRequest(kOldest, kShorter));
  // LE REFUS EN RETARD de la première ne se rejoue pas.
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kLog), .result = Wire(ArmoryResult::kTooFast), .arg = kPage}));
  bench.Do();
  CHECK(bench.Journal().asking);
  bench.now_ms += kRetryMs;
  bench.Do();
  CHECK(bench.Silent());
  const std::vector<ArmoryLogLineSpec> older = {
      {.cursor = kOldest - 1, .action = kRenameAction, .set_no = kSet, .set_name = "Un"}};
  bench.Feed(ArmoryLogFrame(older));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kLog), .arg = kShorter, .count = 1}));
  bench.Do();
  CHECK_FALSE(bench.Journal().asking);
  CHECK(bench.Journal().lines.size() == 3);
}

TEST_CASE("Armurerie, journal : une page arrivée sans ses lignes se dit",
          "[app][armory][journal]") {
  Bench bench;
  bench.ReadFirstPage();
  bench.Do({.verb = ArmoryVerb::kLogRefresh});
  REQUIRE(bench.server.Receive(kLogRequestBytes) == LogRequest(0));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kLog), .arg = kPage, .count = 2}));
  bench.Do();
  CHECK_FALSE(bench.desk.notice().empty());
  const ro::ui::ArmoryJournalView& journal = bench.Journal();
  CHECK_FALSE(journal.asking);
  REQUIRE(journal.lines.size() == 2);
  CHECK(journal.lines[0].cursor == kNewest);
}

TEST_CASE("Armurerie, journal : une page refusée pour une autre raison se dit",
          "[app][armory][journal]") {
  Bench bench;
  bench.Open();
  bench.Do();
  REQUIRE(bench.server.Receive(kLogRequestBytes) == LogRequest(0));
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kLog), .result = Wire(ArmoryResult::kFail), .arg = kPage}));
  bench.Do();
  CHECK_FALSE(bench.desk.notice().empty());
  CHECK_FALSE(bench.Journal().asking);
}
