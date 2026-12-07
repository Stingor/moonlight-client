// L'ORGANISATION DES SETS DEPUIS LE BUREAU — contre un serveur en boucle
// locale : un set déplacé part en SET_MOVE, attend son verdict, et la grille
// ne bouge qu'avec les rangs que le serveur renvoie ; le succès se tait, le
// refus se dit au nom du set. La marque et le verrou partent ensemble en
// SET_STYLE, et la vue ne les change qu'avec la trame du serveur.

#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/sim/armory.h"
#include "ro/sim/world.h"
#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "items/armory_desk.h"
#include "items/armory_words.h"
#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using moonclient::ArmoryDesk;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmorySetFrame;
using ro::test_support::ArmorySetStyleFrame;
using ro::test_support::ArmorySetStyleSpec;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint32_t kNowMs = 10'000;
constexpr std::uint16_t kFirst = 1;
constexpr std::uint16_t kSecond = 2;
constexpr std::string_view kSecondName = "Deux";

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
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

  // L'OUVERTURE, sans pièce, puis deux sets aux rangs 1 et 2, et la règle 40.
  void Open() {
    desk.Toggle(state, link, world, now_ms);
    REQUIRE(ro::test_support::WithoutOpenSerial(server.Receive(ArmoryCommandFrame(0, 0).size())) ==
            ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
    Feed(ArmoryListStartFrame(0, kMaxPieces, {}));
    Feed(ArmoryListEndFrame(0));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen)}));
    Feed(ArmorySetFrame({.set_no = kFirst, .order = 1, .name = "Un"}));
    Feed(ArmorySetFrame({.set_no = kSecond, .order = 2, .name = std::string(kSecondName)}));
    world.session().armory_organize_served = true;
  }

  [[nodiscard]] const ro::ui::ArmorySetView& SetView(std::uint16_t set_no) {
    desk.Compose({}, world);
    const std::span<const ro::ui::ArmorySetView> sets = desk.view().sets;
    const auto found = std::ranges::find(sets, set_no, &ro::ui::ArmorySetView::set_no);
    REQUIRE(found != sets.end());
    return *found;
  }
};

}  // namespace

TEST_CASE("Armurerie, organisation : un set déplacé part, et la grille suit le serveur",
          "[app][armory][organize]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kMoveSet, .set_no = kSecond, .before_set_no = kFirst});
  const std::uint32_t arg = ro::sim::ArmorySetMoveArg(kSecond, kFirst);
  CHECK(bench.server.Receive(ArmoryCommandFrame(0, 0).size()) ==
        ArmoryCommandFrame(Wire(ArmoryCommand::kSetMove), arg));
  // RIEN NE BOUGE AVANT LE SERVEUR, et le set attend son verdict.
  CHECK(bench.SetView(kSecond).order == 2);
  CHECK(bench.SetView(kSecond).pending);

  bench.Feed(ArmorySetFrame({.set_no = kSecond, .order = 1, .name = std::string(kSecondName)}));
  bench.Feed(ArmorySetFrame({.set_no = kFirst, .order = 2, .name = "Un"}));
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kSetMove), .arg = arg, .piece_no = kSecond, .count = 2}));
  bench.Do();
  CHECK(bench.SetView(kSecond).order == 1);
  CHECK(bench.SetView(kFirst).order == 2);
  CHECK_FALSE(bench.SetView(kSecond).pending);
  CHECK(bench.desk.notice().empty());
}

TEST_CASE("Armurerie, organisation : un déplacement refusé se dit au nom du set",
          "[app][armory][organize]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kMoveSet, .set_no = kSecond});
  const std::uint32_t arg = ro::sim::ArmorySetMoveArg(kSecond, 0);
  REQUIRE(bench.server.Receive(ArmoryCommandFrame(0, 0).size()) ==
          ArmoryCommandFrame(Wire(ArmoryCommand::kSetMove), arg));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetMove),
                                 .result = Wire(ArmoryResult::kNoSet),
                                 .arg = arg,
                                 .piece_no = kSecond}));
  bench.Do();
  const std::string notice(bench.desk.notice());
  CHECK(notice.find(kSecondName) != std::string::npos);
  CHECK(notice.find(moonclient::ArmoryRefusalText(ArmoryResult::kNoSet)) != std::string::npos);
}

TEST_CASE("Armurerie, organisation : la marque part avec le verrou, et la vue suit le serveur",
          "[app][armory][organize]") {
  constexpr std::uint8_t kTeal = static_cast<std::uint8_t>(ro::ui::ArmorySetHue::kTeal);
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kStyleSet, .set_no = kSecond, .color = kTeal, .locked = true});
  const std::uint32_t arg = ro::sim::ArmorySetStyleArg(kSecond, kTeal, true);
  CHECK(bench.server.Receive(ArmoryCommandFrame(0, 0).size()) ==
        ArmoryCommandFrame(Wire(ArmoryCommand::kSetStyle), arg));
  // RIEN NE CHANGE AVANT LE SERVEUR, et le set attend son verdict.
  CHECK(bench.SetView(kSecond).color == 0);
  CHECK_FALSE(bench.SetView(kSecond).locked);
  CHECK(bench.SetView(kSecond).pending);

  const std::vector<ArmorySetStyleSpec> styles = {
      {.set_no = kSecond, .color = kTeal, .flags = ro::test_support::kArmorySetLockedWire}};
  bench.Feed(ArmorySetStyleFrame(styles));
  bench.Feed(
      ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetStyle), .arg = arg, .piece_no = kSecond}));
  bench.Do();
  CHECK(bench.SetView(kSecond).color == kTeal);
  CHECK(bench.SetView(kSecond).locked);
  CHECK_FALSE(bench.SetView(kSecond).pending);
  CHECK(bench.SetView(kFirst).color == 0);
  CHECK(bench.desk.notice().empty());
}

TEST_CASE("Armurerie, organisation : un costume enfilé refait la grille des sets",
          "[app][armory][organize]") {
  constexpr std::uint32_t kSelf = 150'001;
  constexpr std::uint16_t kKnightJob = 7;
  constexpr std::uint16_t kSniperJob = 4012;
  constexpr std::uint16_t kWeddingJob = 22;
  Bench bench;
  bench.Open();
  bench.Feed(ArmorySetFrame({.set_no = kSecond, .order = 2, .job = kSniperJob, .name = "Deux"}));
  bench.world.set_player_id(kSelf);
  ro::sim::Actor self;
  self.id = kSelf;
  self.kind = ro::sim::ActorKind::kPlayer;
  self.look.job = kKnightJob;
  bench.world.Spawn(self);
  CHECK_FALSE(bench.SetView(kSecond).job_here);
  const std::uint32_t knight_revision = bench.desk.view().sets_revision;
  const std::uint32_t pieces_revision = bench.desk.view().revision;

  // SOUS LE COSTUME, aucun job ne se lit : tous les sets en sont. Seuls les
  // sets se sont recomposés, et leur révision le dit.
  self.look.job = kWeddingJob;
  bench.world.Spawn(self);
  CHECK(bench.SetView(kSecond).job_here);
  CHECK(bench.desk.view().sets_revision != knight_revision);
  CHECK(bench.desk.view().revision == pieces_revision);
}
