// L'ÉTOILE DES FAVORIS DEPUIS L'ARMURERIE — contre un serveur en boucle
// locale : la commande part désignée par sa pièce, une seconde sur la même
// pièce attend, un refus se dit au nom de la pièce, et la vue montre l'étoile
// du sac pour une pièce sur moi, celle de sa ligne sinon. Un objet du sac qui
// n'est pas une pièce change la sienne par le geste de l'Inventory.

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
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
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint32_t kGuard = 2101;
constexpr std::uint8_t kArmorType = 4;
constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint32_t kNowMs = 10'000;
constexpr int kSilenceMs = 150;
constexpr std::uint32_t kStoredNo = 101;
constexpr std::uint32_t kOnMeNo = 102;
constexpr std::uint16_t kGuardSlot = 52;
// UN OBJET DU SAC SANS LIGNE : une pièce hors set reprise perd la sienne.
// Raffiné, il ne ressemble pas à la pièce sur moi, qui le prendrait.
constexpr std::uint16_t kLooseSlot = 60;
constexpr std::uint8_t kLooseRefine = 4;
// Le refus, au nom que le bureau a retenu au départ : sans table d'objets, le
// numéro de l'objet.
constexpr std::string_view kAwayNotice = "#2101 : Cette pièce est sortie par un autre personnage.";

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}

[[nodiscard]] ArmoryEntrySpec Guard(std::uint32_t piece_no, ro::sim::ArmoryWhere where,
                                    std::uint16_t bag_slot = 0) {
  return {.piece_no = piece_no,
          .where = static_cast<std::uint8_t>(where),
          .bag_slot = bag_slot,
          .item_id = kGuard,
          .type = kArmorType,
          .location = ro::sim::kEquipShield};
}

// L'étoile, telle qu'elle part : 13 octets.
[[nodiscard]] std::vector<std::uint8_t> StarFrame(std::uint32_t piece_no, bool on) {
  return {0x7A,
          0x0F,
          13,
          0,
          Wire(ArmoryCommand::kFavorite),
          static_cast<std::uint8_t>(on),
          0,
          0,
          0,
          static_cast<std::uint8_t>(piece_no),
          0,
          0,
          0};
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

  [[nodiscard]] std::vector<std::uint8_t> Star(int timeout_ms = 2000) {
    return server.Receive(ro::proto::CzMoonlightArmoryCmdPiece::kWireSize, timeout_ms);
  }

  void Feed(std::vector<std::uint8_t> bytes) {
    REQUIRE(desk.ApplyFrame(FrameOf(std::move(bytes)), now_ms) == ro::net::FrameOutcome::kApplied);
  }
  void Do(ArmoryWindowAction asked = {}) { desk.Apply(asked, state, link, world, now_ms); }

  // L'OUVERTURE : une pièce rangée, et une sur moi que le sac tient.
  void Open() {
    desk.Toggle(state, link, world, now_ms);
    REQUIRE(ro::test_support::WithoutOpenSerial(server.Receive(ArmoryCommandFrame(0, 0).size())) ==
            ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
    const std::vector<ArmoryEntrySpec> entries = {
        Guard(kStoredNo, ro::sim::ArmoryWhere::kStored),
        Guard(kOnMeNo, ro::sim::ArmoryWhere::kOnMe, kGuardSlot)};
    Feed(ArmoryListStartFrame(2, kMaxPieces, {}));
    Feed(ArmoryListFrame(entries));
    Feed(ArmoryListEndFrame(2));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = 2}));
  }

  void PutInBag(bool favorite, std::uint16_t slot = kGuardSlot, std::uint8_t refine_level = 0) {
    ro::sim::InventoryItem guard;
    guard.client_slot = slot;
    guard.item_id = kGuard;
    guard.type = kArmorType;
    guard.amount = 1;
    guard.wearable_at = ro::sim::kEquipShield;
    guard.identified = true;
    guard.favorite = favorite;
    guard.refine_level = refine_level;
    world.inventory().Put(guard);
  }

  [[nodiscard]] const ro::ui::ArmoryPieceView& Shown(std::uint32_t piece_no) {
    desk.Compose(ArmoryTables{}, world);
    const auto& pieces = desk.view().pieces;
    const auto found = std::ranges::find(pieces, piece_no, &ro::ui::ArmoryPieceView::piece_no);
    REQUIRE(found != pieces.end());
    return *found;
  }
};

}  // namespace

TEST_CASE("Armurerie : l'étoile part désignée par sa pièce, et une seconde sur la même attend",
          "[app][armory][favorites]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kFavorite, .piece_no = kStoredNo, .favorite = true});
  CHECK(bench.Star() == StarFrame(kStoredNo, true));
  CHECK(bench.Shown(kStoredNo).favorite_pending);
  CHECK_FALSE(bench.Shown(kStoredNo).pending);

  // LA MÊME PIÈCE, même dans l'autre sens, ne repart pas : le bureau le dit.
  bench.Do({.verb = ArmoryVerb::kFavorite, .piece_no = kStoredNo, .favorite = false});
  CHECK(bench.Star(kSilenceMs).empty());
  CHECK(bench.desk.notice() == "Ce geste attend déjà la réponse du serveur.");
  // UNE AUTRE PIÈCE part pendant ce temps, pour perdre son étoile.
  bench.PutInBag(true);
  bench.Do({.verb = ArmoryVerb::kFavorite, .piece_no = kOnMeNo, .favorite = false});
  CHECK(bench.Star() == StarFrame(kOnMeNo, false));

  // LE VERDICT D'UNE ÉTOILE FAITE NE DIT RIEN : la case la montre.
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kFavorite), .arg = 1, .piece_no = kStoredNo, .count = 1}));
  bench.Do();
  CHECK_FALSE(bench.Shown(kStoredNo).favorite_pending);
  CHECK(bench.desk.notice() == "Ce geste attend déjà la réponse du serveur.");

  // UN REFUS SE DIT, au nom de la pièce que le verdict rend.
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kFavorite),
                                 .result = Wire(ArmoryResult::kPieceAway),
                                 .piece_no = kOnMeNo}));
  bench.Do();
  CHECK(bench.desk.notice() == kAwayNotice);
  CHECK(bench.desk.armory().orders().empty());
}

TEST_CASE("Armurerie : une étoile refusée sans sa pièce répond à la plus ancienne en vol",
          "[app][armory][favorites]") {
  Bench bench;
  bench.Open();
  bench.PutInBag(false);
  bench.Do({.verb = ArmoryVerb::kFavorite, .piece_no = kStoredNo, .favorite = true});
  REQUIRE(bench.Star() == StarFrame(kStoredNo, true));
  bench.Do({.verb = ArmoryVerb::kFavorite, .piece_no = kOnMeNo, .favorite = true});
  REQUIRE(bench.Star() == StarFrame(kOnMeNo, true));

  // REFUSÉE POUR SA CADENCE, sans dire laquelle : la première partie.
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kFavorite), .result = Wire(ArmoryResult::kTooFast)}));
  bench.Do();
  CHECK_FALSE(bench.Shown(kStoredNo).favorite_pending);
  CHECK(bench.Shown(kOnMeNo).favorite_pending);
  CHECK(bench.desk.notice() == "#2101 : Doucement : attendez un instant avant le geste suivant.");

  // PUIS L'AUTRE.
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kFavorite), .result = Wire(ArmoryResult::kTooFast)}));
  bench.Do();
  CHECK_FALSE(bench.Shown(kOnMeNo).favorite_pending);
  CHECK(bench.desk.armory().orders().empty());
}

TEST_CASE("Armurerie : sur moi, l'étoile est celle du sac ; rangée, celle de sa ligne",
          "[app][armory][favorites]") {
  Bench bench;
  bench.Open();
  // LE SAC L'A ÉTOILÉE sans que la ligne le sache : la vue suit le sac.
  bench.PutInBag(true);
  CHECK(bench.Shown(kOnMeNo).favorite);
  bench.PutInBag(false);
  CHECK_FALSE(bench.Shown(kOnMeNo).favorite);

  // RANGÉE : sa ligne dit l'étoile.
  CHECK_FALSE(bench.Shown(kStoredNo).favorite);
  ro::test_support::ArmoryEntrySpec starred = Guard(kStoredNo, ro::sim::ArmoryWhere::kStored);
  starred.item_flags = ro::test_support::kArmoryIdentified | ro::test_support::kArmoryFavoriteItem;
  bench.Feed(ro::test_support::ArmoryPieceFrame(starred));
  CHECK(bench.Shown(kStoredNo).favorite);
}

TEST_CASE("Armurerie : l'objet du sac sans ligne change son étoile par le geste de l'Inventory",
          "[app][armory][favorites]") {
  Bench bench;
  bench.Open();
  bench.PutInBag(true, kLooseSlot, kLooseRefine);
  bench.desk.Compose(ArmoryTables{}, bench.world);
  const auto& loose = bench.desk.view().bag_items;
  const auto found = std::ranges::find(loose, kLooseSlot, &ro::ui::ArmoryPieceView::bag_slot);
  REQUIRE(found != loose.end());
  CHECK(found->favorite);

  bench.Do({.verb = ArmoryVerb::kBagFavorite, .bag_slot = kLooseSlot, .favorite = false});
  // LE PAQUET DU SAC, et non une commande de l'armurerie.
  CHECK(bench.server.Receive(ro::proto::CzInventoryTab::kWireSize) ==
        ro::proto::Encode(ro::proto::CzInventoryTab{.index = kLooseSlot, .favorite = true}));
  CHECK(bench.desk.armory().orders().empty());

  // UNE PLACE QUE LE SAC N'A PLUS : rien ne part.
  bench.Do({.verb = ArmoryVerb::kBagFavorite, .bag_slot = kLooseSlot + 1, .favorite = true});
  CHECK(bench.server.Receive(ro::proto::CzInventoryTab::kWireSize, kSilenceMs).empty());
}
