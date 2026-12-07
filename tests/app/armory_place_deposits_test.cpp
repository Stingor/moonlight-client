// UN OBJET DU SAC CHOISI POUR UNE PLACE DE SET — contre un serveur en boucle
// locale : le dépôt part d'abord, et la place n'attend que SON verdict. Chaque
// issue est jouée : dépôt refusé, dépôt fait puis place refusée, fenêtre
// fermée entre les deux, armurerie perdue, dépôt resté sans réponse.

#include "items/armory_place_deposits.h"

#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/character_ledger.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/world.h"
#include "ro/vfs/item_trade_rules.h"

#include "items/armory_desk.h"
#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using moonclient::ArmoryDesk;
using moonclient::ArmoryPlaceDeposit;
using moonclient::ArmoryPlaceDeposits;
using moonclient::ArmoryTables;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryPieceFrame;
using ro::test_support::ArmoryPlaceCommandFrame;
using ro::test_support::ArmorySetFrame;
using ro::test_support::ArmorySetGoneFrame;
using ro::test_support::ArmorySetListFrame;
using ro::test_support::ArmorySetSpec;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;
using ro::ui::ArmoryLayer;
using ro::ui::ArmoryTone;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint32_t kSword = 1116;
constexpr std::uint32_t kGuard = 2101;
constexpr std::uint8_t kWeaponType = 5;
constexpr std::uint8_t kArmorType = 4;
constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint16_t kMaxSets = 60;
constexpr std::uint32_t kNowMs = 10'000;
constexpr int kSilenceMs = 150;
// La pièce rangée que le set tient, l'objet du sac choisi, et le numéro que
// son dépôt lui donne.
constexpr std::uint32_t kStoredNo = 101;
constexpr std::uint16_t kSwordSlot = 40;
constexpr std::uint32_t kNewPieceNo = 207;
constexpr std::uint16_t kHuntNo = 3;
constexpr std::uint8_t kWeaponPlace = 1;
// Au-delà du délai de grâce de toute commande.
constexpr std::uint32_t kLongSilenceMs = ro::sim::kArmoryOrderGraceMs + 1;

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}

const std::vector<ArmoryEntrySpec> kEntries = {
    {.piece_no = kStoredNo,
     .item_id = kGuard,
     .type = kArmorType,
     .location = ro::sim::kEquipShield},
};

struct Bench {
  LoopbackServer server;
  ro::net::Connection link;
  ro::sim::World world;
  ArmoryWindowState state;
  ArmoryDesk desk;
  std::uint32_t now_ms = kNowMs;
  const std::uint32_t weapon_arg = ro::sim::ArmorySetArg(kHuntNo, kWeaponPlace);

  Bench() : link(ro::test::Connect(server)) {
    world.session().armory_protocol = ro::net::kArmoryProtocolPieces;
    world.session().server_rules_received = true;
    ro::sim::InventoryItem sword;
    sword.client_slot = kSwordSlot;
    sword.item_id = kSword;
    sword.type = kWeaponType;
    sword.amount = 1;
    sword.wearable_at = ro::sim::kEquipWeapon;
    sword.identified = true;
    world.inventory().Put(sword);
  }

  [[nodiscard]] std::vector<std::uint8_t> Command(int timeout_ms = 2000) {
    return ro::test_support::WithoutOpenSerial(
        server.Receive(ArmoryCommandFrame(0, 0).size(), timeout_ms));
  }
  [[nodiscard]] bool Silent() { return Command(kSilenceMs).empty(); }
  [[nodiscard]] std::vector<std::uint8_t> Placed() {
    return server.Receive(ro::proto::CzMoonlightArmoryCmdPiece::kWireSize);
  }

  void Feed(std::vector<std::uint8_t> bytes) {
    REQUIRE(desk.ApplyFrame(FrameOf(std::move(bytes)), now_ms) == ro::net::FrameOutcome::kApplied);
  }
  void Do(ArmoryWindowAction asked = {}) { desk.Apply(asked, state, link, world, now_ms); }
  const ro::ui::ArmoryView& Compose(const ArmoryTables& tables = {}) {
    desk.Compose(tables, world);
    return desk.view();
  }

  // Ouvre, reçoit la liste et le set « Chasse ».
  void Open() {
    desk.Toggle(state, link, world, now_ms);
    REQUIRE(Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
    Feed(ArmoryListStartFrame(static_cast<std::uint16_t>(kEntries.size()), kMaxPieces, {}));
    Feed(ArmoryListFrame(kEntries));
    Feed(ArmoryListEndFrame(static_cast<std::uint16_t>(kEntries.size())));
    Feed(ArmoryVerdictFrame(
        {.cmd = Wire(ArmoryCommand::kOpen), .count = static_cast<std::uint16_t>(kEntries.size())}));
    Feed(ArmorySetListFrame(kMaxSets, std::vector<ArmorySetSpec>{ArmorySetSpec{
                                          .set_no = kHuntNo, .order = 1, .name = "Chasse"}}));
  }

  // Choisit l'épée du sac pour la place de l'arme ; le dépôt part.
  void ChooseSword() {
    Do({.verb = ArmoryVerb::kDepositToPlace,
        .bag_slot = kSwordSlot,
        .set_no = kHuntNo,
        .layer = ArmoryLayer::kGeneral,
        .place = kWeaponPlace});
    REQUIRE(Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDeposit), kSwordSlot));
  }

  void DepositVerdict(ArmoryResult result) {
    Feed(ArmoryVerdictFrame(
        {.cmd = Wire(ArmoryCommand::kDeposit),
         .result = Wire(result),
         .arg = kSwordSlot,
         .piece_no = result == ArmoryResult::kOk ? kNewPieceNo : 0,
         .count = static_cast<std::uint16_t>(result == ArmoryResult::kOk ? 1 : 0)}));
  }
};

}  // namespace

TEST_CASE("Armurerie : l'objet du sac se propose à part, et le dépôt le juge d'abord",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  const ro::ui::ArmoryView& view = bench.Compose();
  REQUIRE(view.bag_items.size() == 1);
  CHECK(view.bag_items[0].bag_item);
  CHECK(view.bag_items[0].bag_slot == kSwordSlot);
  CHECK(view.bag_items[0].piece_no == 0);
  CHECK_FALSE(view.bag_items[0].pending);
  CHECK_FALSE(view.bag_items[0].in_equip_switch);
  CHECK_FALSE(view.bag_items[0].not_storable);

  // ENREGISTRÉ POUR L'ÉCHANGE D'ÉQUIPEMENT, ou interdit au storage par sa
  // fiche : le dépôt le refuserait.
  const std::vector<ro::sim::EquipSwitchPiece> switched = {{.client_slot = kSwordSlot}};
  const ro::vfs::ItemTradeRules no_storage{.item_id = kSword, .no_storage = true};
  const ArmoryTables judged{.trade_rules =
                                [&no_storage](std::uint32_t item_id) {
                                  return item_id == kSword ? &no_storage : nullptr;
                                },
                            .equip_switch = switched};
  CHECK(bench.Compose(judged).bag_items[0].in_equip_switch);
  CHECK(bench.Compose(judged).bag_items[0].not_storable);
  // Un compte du niveau qui passe outre aux interdictions range quand même.
  CHECK_FALSE(bench
                  .Compose(ArmoryTables{.trade_rules = judged.trade_rules,
                                        .group_level = ro::vfs::kTradeOverrideDefault})
                  .bag_items[0]
                  .not_storable);

  // SON DÉPÔT EN VOL le marque, et un second choix ne part pas.
  bench.ChooseSword();
  CHECK(bench.Compose().bag_items[0].pending);
  bench.Do({.verb = ArmoryVerb::kDepositToPlace,
            .bag_slot = kSwordSlot,
            .set_no = kHuntNo,
            .place = kWeaponPlace});
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : le dépôt fait, la place part avec le numéro qu'il a donné",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.ChooseSword();
  // UN AUTRE VERDICT ne déclenche rien : ni celui d'une autre place du sac, ni
  // un autre geste.
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDeposit),
                                 .arg = kSwordSlot + 1,
                                 .piece_no = kNewPieceNo + 1,
                                 .count = 1}));
  bench.Do();
  CHECK(bench.Silent());

  bench.DepositVerdict(ArmoryResult::kOk);
  bench.Do();
  CHECK(bench.Placed() ==
        ArmoryPlaceCommandFrame(Wire(ArmoryCommand::kSetPlace), bench.weapon_arg, kNewPieceNo));
  // UNE FOIS : l'enchaînement est fini.
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : un dépôt refusé arrête l'enchaînement, et le refus se dit",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.ChooseSword();
  bench.DepositVerdict(ArmoryResult::kBound);
  bench.Do();
  CHECK(bench.Silent());
  CHECK(bench.Compose().notice_tone == ArmoryTone::kRefusal);
  // Le même dépôt, refait à la main, ne ranime rien.
  bench.Do({.verb = ArmoryVerb::kDeposit, .bag_slot = kSwordSlot});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDeposit), kSwordSlot));
  bench.DepositVerdict(ArmoryResult::kOk);
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : le dépôt fait puis la place refusée, la pièce reste rangée et se dit",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.ChooseSword();
  bench.DepositVerdict(ArmoryResult::kOk);
  bench.Do();
  REQUIRE(bench.Placed() ==
          ArmoryPlaceCommandFrame(Wire(ArmoryCommand::kSetPlace), bench.weapon_arg, kNewPieceNo));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetPlace),
                                 .result = Wire(ArmoryResult::kBadPlace),
                                 .arg = bench.weapon_arg,
                                 .piece_no = kHuntNo}));
  const ro::ui::ArmoryView& view = bench.Compose();
  CHECK(view.notice_tone == ArmoryTone::kRefusal);
  CHECK(view.notice ==
        "« #1116 » est rangée dans l'armurerie, mais n'a pas pu prendre sa place dans « Chasse » "
        ": Cette pièce ne se porte pas à cette place.");
  // RIEN NE SE REJOUE.
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : la fenêtre fermée entre les deux, la place ne part pas", "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.ChooseSword();
  bench.state.open = false;
  bench.Do();
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kClose), 0));
  // Le verdict arrive quand même ; la fenêtre se rouvre.
  bench.DepositVerdict(ArmoryResult::kOk);
  bench.desk.Open(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : l'armurerie perdue entre les deux, la place ne part pas", "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.ChooseSword();
  bench.DepositVerdict(ArmoryResult::kOk);
  // UN AUTRE COMPTE DE JEU A PRIS L'ARMURERIE, et un verdict le dit avant que
  // la place ne parte : la session ne la tient plus.
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kWithdraw),
                                 .result = Wire(ArmoryResult::kInUse),
                                 .arg = kStoredNo}));
  REQUIRE(bench.Compose().blocked);
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : un dépôt resté sans réponse abandonne l'enchaînement", "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.ChooseSword();
  bench.now_ms += kLongSilenceMs;
  bench.Do();
  CHECK(bench.Compose().notice_tone == ArmoryTone::kRefusal);
  // Le verdict tardif ne le ranime pas.
  bench.DepositVerdict(ArmoryResult::kOk);
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : l'enchaînement ne répond qu'au verdict de son dépôt", "[app][armory]") {
  ArmoryPlaceDeposits deposits;
  deposits.Start(ArmoryPlaceDeposit{
      .bag_slot = kSwordSlot, .set_no = kHuntNo, .place = kWeaponPlace, .piece_name = "Épée"});
  // Un retrait au même argument n'est pas un dépôt.
  CHECK_FALSE(
      deposits
          .Resolve(
              {.command = ArmoryCommand::kWithdraw, .arg = kSwordSlot, .piece_no = kNewPieceNo})
          .has_value());
  CHECK_FALSE(deposits.empty());
  const auto due = deposits.Resolve(
      {.command = ArmoryCommand::kDeposit, .arg = kSwordSlot, .piece_no = kNewPieceNo});
  REQUIRE(due.has_value());
  CHECK(due->piece_no == kNewPieceNo);
  CHECK(due->deposit.set_no == kHuntNo);
  CHECK(due->deposit.piece_name == "Épée");
  CHECK(deposits.empty());
  // Un refus ne pose rien, même s'il portait un numéro : la place ne suit
  // qu'un dépôt fait.
  deposits.Start(ArmoryPlaceDeposit{.bag_slot = kSwordSlot});
  CHECK_FALSE(deposits
                  .Resolve({.command = ArmoryCommand::kDeposit,
                            .result = ArmoryResult::kBound,
                            .arg = kSwordSlot,
                            .piece_no = kNewPieceNo})
                  .has_value());
  CHECK(deposits.empty());
  // Un verdict fait sans numéro de pièce ne pose rien.
  deposits.Start(ArmoryPlaceDeposit{.bag_slot = kSwordSlot});
  CHECK_FALSE(
      deposits.Resolve({.command = ArmoryCommand::kDeposit, .arg = kSwordSlot}).has_value());
  CHECK(deposits.empty());
}

namespace {

constexpr const char* kStoredNotPlaced =
    "« #1116 » est rangée dans l'armurerie, mais n'a pas pu prendre sa place dans « Chasse » : ";

// La pièce que le dépôt a faite, telle que sa différence la dit.
[[nodiscard]] ArmoryEntrySpec NewPiece(std::uint32_t item_id = kSword,
                                       std::uint8_t type = kWeaponType,
                                       std::uint32_t location = ro::sim::kEquipWeapon) {
  return ArmoryEntrySpec{
      .piece_no = kNewPieceNo, .item_id = item_id, .type = type, .location = location};
}

}  // namespace

TEST_CASE("Armurerie : un geste plus récent sur la même place l'emporte sur l'enchaînement",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.ChooseSword();
  // PENDANT LE DÉPÔT, le joueur vide la place que l'épée devait prendre.
  bench.Do({.verb = ArmoryVerb::kClearPlace,
            .set_no = kHuntNo,
            .layer = ArmoryLayer::kGeneral,
            .place = kWeaponPlace});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kSetClear), bench.weapon_arg));

  SECTION("le vidage répond avant le dépôt") {
    bench.Feed(
        ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetClear), .arg = bench.weapon_arg}));
    bench.DepositVerdict(ArmoryResult::kOk);
  }
  SECTION("le dépôt répond avant le vidage") {
    bench.DepositVerdict(ArmoryResult::kOk);
    bench.Feed(
        ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetClear), .arg = bench.weapon_arg}));
  }
  // AUCUNE PLACE NE PART : le dernier choix du joueur tient.
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : un autre enchaînement vers la même place remplace le premier",
          "[app][armory]") {
  constexpr std::uint16_t kOtherSlot = 41;
  constexpr std::uint32_t kOtherPieceNo = 208;
  Bench bench;
  ro::sim::InventoryItem other = *bench.world.inventory().Find(kSwordSlot);
  other.client_slot = kOtherSlot;
  bench.world.inventory().Put(other);
  bench.Open();
  bench.ChooseSword();
  bench.Do({.verb = ArmoryVerb::kDepositToPlace,
            .bag_slot = kOtherSlot,
            .set_no = kHuntNo,
            .layer = ArmoryLayer::kGeneral,
            .place = kWeaponPlace});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDeposit), kOtherSlot));
  // Le premier dépôt se fait : sa place ne part plus.
  bench.DepositVerdict(ArmoryResult::kOk);
  bench.Do();
  CHECK(bench.Silent());
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDeposit),
                                 .arg = kOtherSlot,
                                 .piece_no = kOtherPieceNo,
                                 .count = 1}));
  bench.Do();
  CHECK(bench.Placed() ==
        ArmoryPlaceCommandFrame(Wire(ArmoryCommand::kSetPlace), bench.weapon_arg, kOtherPieceNo));
}

TEST_CASE("Armurerie : supprimer le set abandonne l'enchaînement qui le visait", "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.ChooseSword();
  bench.Do({.verb = ArmoryVerb::kDeleteSet, .set_no = kHuntNo});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kSetDelete), kHuntNo));
  bench.DepositVerdict(ArmoryResult::kOk);
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : le set qu'un enchaînement attend se dit en attente", "[app][armory]") {
  Bench bench;
  bench.Open();
  REQUIRE(bench.Compose().sets.size() == 1);
  CHECK_FALSE(bench.Compose().sets[0].pending);
  bench.ChooseSword();
  CHECK(bench.Compose().sets[0].pending);
  // Puis sous sa place en vol, et plus du tout une fois qu'elle a répondu.
  bench.DepositVerdict(ArmoryResult::kOk);
  CHECK(bench.Compose().sets[0].pending);
  bench.Do();
  REQUIRE(bench.Placed() ==
          ArmoryPlaceCommandFrame(Wire(ArmoryCommand::kSetPlace), bench.weapon_arg, kNewPieceNo));
  CHECK(bench.Compose().sets[0].pending);
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetPlace), .arg = bench.weapon_arg}));
  CHECK_FALSE(bench.Compose().sets[0].pending);
}

TEST_CASE("Armurerie : une place refusée sans rien envoyer dit la pièce rangée quand même",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  // Une place pour la même place du set part AVANT l'enchaînement, et attend
  // encore sa réponse quand le dépôt se fait : le client refuse la seconde
  // sans l'envoyer.
  bench.Do({.verb = ArmoryVerb::kSetPlace,
            .piece_no = kStoredNo,
            .set_no = kHuntNo,
            .layer = ArmoryLayer::kGeneral,
            .place = kWeaponPlace});
  REQUIRE(bench.Placed() ==
          ArmoryPlaceCommandFrame(Wire(ArmoryCommand::kSetPlace), bench.weapon_arg, kStoredNo));
  bench.ChooseSword();
  bench.DepositVerdict(ArmoryResult::kOk);
  bench.Do();
  CHECK(bench.Silent());
  const ro::ui::ArmoryView& view = bench.Compose();
  CHECK(view.notice_tone == ArmoryTone::kRefusal);
  CHECK(view.notice ==
        std::string(kStoredNotPlaced) + "Ce geste attend déjà la réponse du serveur.");
}

TEST_CASE("Armurerie : la place se rejuge sur le set devenu, avant de partir", "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.ChooseSword();
  SECTION("le set a disparu pendant le dépôt") {
    bench.Feed(ArmorySetGoneFrame(kHuntNo));
    bench.Feed(ArmoryPieceFrame(NewPiece()));
    bench.DepositVerdict(ArmoryResult::kOk);
    bench.Do();
    CHECK(bench.Silent());
    CHECK(bench.Compose().notice == std::string(kStoredNotPlaced) + "Ce set n'existe plus.");
  }
  SECTION("la pièce faite ne se porte pas à cette place") {
    // L'objet choisi, mais la pièce que le serveur en a faite se porte ailleurs.
    bench.Feed(ArmoryPieceFrame(NewPiece(kSword, kArmorType, ro::sim::kEquipShield)));
    bench.DepositVerdict(ArmoryResult::kOk);
    bench.Do();
    CHECK(bench.Silent());
    CHECK(bench.Compose().notice ==
          std::string(kStoredNotPlaced) + "Cette pièce ne se porte pas à cette place.");
  }
  SECTION("la place la tient déjà : rien ne part, et rien ne se dit de plus") {
    bench.Feed(ArmoryPieceFrame(NewPiece()));
    bench.Feed(ArmorySetFrame(ArmorySetSpec{
        .set_no = kHuntNo, .order = 1, .name = "Chasse", .pieces = {{kWeaponPlace, kNewPieceNo}}}));
    bench.DepositVerdict(ArmoryResult::kOk);
    bench.Do();
    CHECK(bench.Silent());
    CHECK(bench.Compose().notice.find("n'a pas pu") == std::string_view::npos);
  }
  SECTION("la pièce faite va à la place : elle part") {
    bench.Feed(ArmoryPieceFrame(NewPiece()));
    bench.DepositVerdict(ArmoryResult::kOk);
    bench.Do();
    CHECK(bench.Placed() ==
          ArmoryPlaceCommandFrame(Wire(ArmoryCommand::kSetPlace), bench.weapon_arg, kNewPieceNo));
  }
}

TEST_CASE("Armurerie : la place ne part que pour l'objet choisi", "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.ChooseSword();
  SECTION("le dépôt a rangé un autre objet que celui choisi : la place ne part pas") {
    // L'objet de cette place du sac a changé sous l'enchaînement, ou le
    // verdict tardif d'un dépôt plus ancien de la même place est arrivé.
    bench.Feed(ArmoryPieceFrame(NewPiece(kGuard, kArmorType, ro::sim::kEquipShield)));
    bench.DepositVerdict(ArmoryResult::kOk);
    bench.Do();
    CHECK(bench.Silent());
    const ro::ui::ArmoryView& view = bench.Compose();
    CHECK(view.notice_tone == ArmoryTone::kRefusal);
    CHECK(view.notice ==
          "« #2101 » est rangée dans l'armurerie, mais n'a pas pu prendre sa place dans « Chasse » "
          ": Ce n'est pas l'item choisi pour cette place.");
  }
  SECTION("le même objet, même venu d'un autre dépôt, prend la place") {
    bench.Feed(ArmoryPieceFrame(NewPiece()));
    bench.DepositVerdict(ArmoryResult::kOk);
    bench.Do();
    CHECK(bench.Placed() ==
          ArmoryPlaceCommandFrame(Wire(ArmoryCommand::kSetPlace), bench.weapon_arg, kNewPieceNo));
  }
}

TEST_CASE("Armurerie : rangé par la fenêtre après le refus d'une place, l'objet le dit",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  constexpr const char* kReason = "Elle ne va pas à cette place.";
  bench.Do({.verb = ArmoryVerb::kDeposit,
            .bag_slot = kSwordSlot,
            .set_no = kHuntNo,
            .unplaced_reason = kReason});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDeposit), kSwordSlot));
  bench.DepositVerdict(ArmoryResult::kOk);
  bench.Do();
  // AUCUNE PLACE NE PART : seul le dépôt était demandé.
  CHECK(bench.Silent());
  const ro::ui::ArmoryView& view = bench.Compose();
  CHECK(view.notice_tone == ArmoryTone::kRefusal);
  CHECK(view.notice == std::string(kStoredNotPlaced) + kReason);
}
