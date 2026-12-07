// LA COPIE D'UN SET DEPUIS LE BUREAU — contre un serveur en boucle locale : la
// commande part avec le set copié et le nom écrit, le set copié attend son
// verdict, la copie faite se dit et la fiche la suit, un refus se dit au nom
// du set copié.

#include <cstdint>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/world.h"
#include "ro/ui/armory_window.h"

#include "items/armory_desk.h"
#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using moonclient::ArmoryDesk;
using moonclient::ArmoryTables;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryNamedCommandFrame;
using ro::test_support::ArmorySetFrame;
using ro::test_support::ArmorySetListFrame;
using ro::test_support::ArmorySetSpec;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint16_t kMaxSets = 60;
constexpr std::uint32_t kNowMs = 10'000;
constexpr int kSilenceMs = 150;
constexpr std::uint16_t kHuntNo = 3;
constexpr std::uint16_t kCopyNo = 8;
constexpr std::uint16_t kOtherNo = 5;
constexpr std::uint16_t kPlacesCopied = 4;
constexpr std::size_t kNamed = ro::proto::CzMoonlightArmoryCmdName::kWireSize;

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

  // L'OUVERTURE, sans pièce, et deux sets ; la fiche de « Chasse » ouverte.
  void Open() {
    desk.Toggle(state, link, world, now_ms);
    REQUIRE(ro::test_support::WithoutOpenSerial(server.Receive(ArmoryCommandFrame(0, 0).size())) ==
            ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
    Feed(ArmoryListStartFrame(0, kMaxPieces, {}));
    Feed(ArmoryListEndFrame(0));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen)}));
    Feed(ArmorySetListFrame(
        kMaxSets, std::vector<ArmorySetSpec>{{.set_no = kHuntNo, .order = 1, .name = "Chasse"},
                                             {.set_no = kOtherNo, .order = 2, .name = "Autre"}}));
    state.open = true;
    state.tab = ArmoryTab::kSets;
    state.open_set = kHuntNo;
  }

  [[nodiscard]] bool HuntPending() {
    desk.Compose(ArmoryTables{}, world);
    for (const ro::ui::ArmorySetView& set : desk.view().sets) {
      if (set.set_no == kHuntNo) {
        return set.pending;
      }
    }
    FAIL_CHECK("set absent de la vue");
    return false;
  }

  // La copie arrive : le set neuf, au nom que le serveur a gardé, puis le
  // verdict.
  void CopyMade(const char* kept_name = "Battue") {
    Feed(ArmorySetFrame({.set_no = kCopyNo, .order = 3, .name = kept_name}));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetCopy),
                             .arg = kHuntNo,
                             .piece_no = kCopyNo,
                             .count = kPlacesCopied}));
    Do();
    desk.FollowCopy(state);
  }
};

}  // namespace

TEST_CASE("Armurerie : la copie part avec le set et le nom, et la fiche suit la copie faite",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kCopySet, .set_no = kHuntNo, .set_name = "  Battue  "});
  CHECK(bench.server.Receive(kNamed) ==
        ArmoryNamedCommandFrame(Wire(ArmoryCommand::kSetCopy), kHuntNo, "Battue"));
  CHECK(bench.HuntPending());
  // EN VOL, une seconde copie du même set ne part pas.
  bench.Do({.verb = ArmoryVerb::kCopySet, .set_no = kHuntNo, .set_name = "Encore"});
  CHECK(bench.server.Receive(kNamed, kSilenceMs).empty());

  bench.CopyMade();
  CHECK(bench.desk.notice() == "« Chasse » est copié dans « Battue » : 4 place(s) reprise(s).");
  CHECK(bench.state.open_set == kCopyNo);
  CHECK_FALSE(bench.HuntPending());
}

TEST_CASE("Armurerie : la copie faite se dit au nom que le serveur a gardé", "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kCopySet, .set_no = kHuntNo, .set_name = "Battue"});
  REQUIRE(bench.server.Receive(kNamed) ==
          ArmoryNamedCommandFrame(Wire(ArmoryCommand::kSetCopy), kHuntNo, "Battue"));
  // LE SERVEUR A ROGNÉ ce que le client avait laissé.
  bench.CopyMade("Batt");
  CHECK(bench.desk.notice() == "« Chasse » est copié dans « Batt » : 4 place(s) reprise(s).");
}

TEST_CASE("Armurerie : une copie refusée se dit au nom du set copié, et la fiche reste",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kCopySet, .set_no = kHuntNo, .set_name = "Battue"});
  REQUIRE_FALSE(bench.server.Receive(kNamed).empty());
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetCopy),
                                 .result = Wire(ArmoryResult::kSetsFull),
                                 .arg = kHuntNo}));
  bench.Do();
  bench.desk.FollowCopy(bench.state);
  CHECK(bench.desk.notice() ==
        "Chasse : Le nombre maximal de sets est atteint : supprimez-en un d'abord.");
  CHECK(bench.state.open_set == kHuntNo);

  // UN NOM VIDE ne part pas, et le dit.
  bench.Do({.verb = ArmoryVerb::kCopySet, .set_no = kHuntNo, .set_name = "   "});
  CHECK(bench.server.Receive(kNamed, kSilenceMs).empty());
  CHECK(bench.desk.notice() == "Un set a besoin d'un nom.");
}

TEST_CASE("Armurerie : la copie faite ne déplace pas le joueur qui a quitté la fiche",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kCopySet, .set_no = kHuntNo, .set_name = "Battue"});
  REQUIRE_FALSE(bench.server.Receive(kNamed).empty());
  SECTION("une autre fiche") {
    bench.state.open_set = kOtherNo;
    bench.CopyMade();
    CHECK(bench.state.open_set == kOtherNo);
  }
  SECTION("un autre onglet") {
    bench.state.tab = ArmoryTab::kPieces;
    bench.CopyMade();
    CHECK(bench.state.open_set == kHuntNo);
  }
  SECTION("la fenêtre fermée") {
    bench.state.open = false;
    bench.CopyMade();
    CHECK(bench.state.open_set == kHuntNo);
  }
  // UNE COPIE FAITE NE SE SUIT QU'UNE FOIS : revenu sur le set copié, le
  // joueur y reste.
  bench.state = ArmoryWindowState();
  bench.state.open = true;
  bench.state.tab = ArmoryTab::kSets;
  bench.state.open_set = kHuntNo;
  bench.desk.FollowCopy(bench.state);
  CHECK(bench.state.open_set == kHuntNo);
}
