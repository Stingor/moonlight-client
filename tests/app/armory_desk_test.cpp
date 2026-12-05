// L'ARMURERIE, VUE DE LA PARTIE — contre un serveur en boucle locale.
//
// 🔴 CE BANC TIENT CE QUE LA FENÊTRE NE PEUT PAS FAIRE SEULE :
//
//   · la vue d'une pièce se compose depuis `sim::Armory` ET le sac — une pièce
//     « sur moi » se retrouve dans le sac même quand sa place a bougé ;
//   · chaque intention part avec ce que son émetteur porte, et rien d'autre :
//     le numéro d'une pièce, ou une place du sac ;
//   · chaque geste aboutit ou dit son refus, y compris les refus que le client
//     prononce sans rien envoyer — les sets, une règle absente.

#include "items/armory_desk.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/world.h"

#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using moonclient::ArmoryDesk;
using moonclient::ArmoryTables;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::sim::ArmoryWhere;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryPieceGoneFrame;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::ArmoryVerdictSpec;
using ro::test_support::FrameOf;
using ro::ui::ArmoryFamily;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmoryTone;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint32_t kSword = 1116;
constexpr std::uint32_t kTwoHandSword = 1158;
constexpr std::uint32_t kGuard = 2101;
constexpr std::uint32_t kCap = 2220;
constexpr std::uint32_t kCostumeHat = 19500;
constexpr std::uint8_t kWeaponType = 5;
constexpr std::uint8_t kArmorType = 4;
constexpr std::uint8_t kWearable = ro::net::kArmoryWearableFlag;
constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint32_t kNowMs = 10'000;
// Ce que le serveur dit d'une pièce « sur moi » : sa place au moment de
// l'envoi. Le sac l'a déplacée depuis.
constexpr std::uint16_t kPhotoSlot = 30;
constexpr std::uint16_t kMovedSlot = 42;
constexpr std::uint16_t kLooseSlot = 51;
// Assez court pour qu'un essai qui n'attend RIEN ne traîne pas.
constexpr int kSilenceMs = 150;
// Un résultat qu'aucun serveur de ce client ne rend.
constexpr std::uint8_t kUnknownResult = 99;
// Une pièce rangée, une sortie par un autre personnage, une sur moi.
constexpr std::uint32_t kStoredNo = 101;
constexpr std::uint32_t kAwayNo = 102;
constexpr std::uint32_t kOnMeNo = 103;
constexpr std::uint32_t kCostumeNo = 104;
constexpr std::uint32_t kLostNo = 105;

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryWhere where) {
  return static_cast<std::uint8_t>(where);
}

const std::vector<ArmoryEntrySpec> kEntries = {
    {.piece_no = kStoredNo,
     .flags = kWearable,
     .item_id = kTwoHandSword,
     .type = kWeaponType,
     .location = ro::sim::kEquipBothHands},
    {.piece_no = kAwayNo,
     .where = Wire(ArmoryWhere::kAway),
     .holder = 1,
     .item_id = kGuard,
     .type = kArmorType,
     .location = ro::sim::kEquipShield},
    {.piece_no = kOnMeNo,
     .where = Wire(ArmoryWhere::kOnMe),
     .flags = kWearable,
     .bag_slot = kPhotoSlot,
     .item_id = kSword,
     .type = kWeaponType,
     .location = ro::sim::kEquipWeapon,
     .refine = 7},
    {.piece_no = kCostumeNo,
     .item_id = kCostumeHat,
     .type = kArmorType,
     .location = ro::sim::kEquipCostumeHeadTop},
    {.piece_no = kLostNo,
     .where = Wire(ArmoryWhere::kOnMe),
     .bag_slot = kLooseSlot,
     .item_id = kCap,
     .type = kArmorType,
     .location = ro::sim::kEquipHeadTop},
};

[[nodiscard]] ro::sim::InventoryItem BagItem(std::uint16_t slot, std::uint32_t item_id,
                                             std::uint8_t type, std::uint32_t wearable_at,
                                             std::uint32_t worn_at, std::uint8_t refine) {
  ro::sim::InventoryItem item;
  item.client_slot = slot;
  item.item_id = item_id;
  item.type = type;
  item.amount = 1;
  item.wearable_at = wearable_at;
  item.worn_at = worn_at;
  item.refine_level = refine;
  item.identified = true;
  return item;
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
  }

  // La commande que le serveur vient de recevoir, vide s'il n'a rien reçu.
  [[nodiscard]] std::vector<std::uint8_t> Command(int timeout_ms = 2000) {
    return server.Receive(ArmoryCommandFrame(0, 0).size(), timeout_ms);
  }
  [[nodiscard]] bool Silent() { return Command(kSilenceMs).empty(); }

  void Feed(std::vector<std::uint8_t> bytes) {
    REQUIRE(desk.ApplyFrame(FrameOf(std::move(bytes)), now_ms) == ro::net::FrameOutcome::kApplied);
  }

  void Do(ArmoryWindowAction asked) { desk.Apply(asked, state, link, world, now_ms); }

  const ro::ui::ArmoryView& Compose() {
    desk.Compose(ArmoryTables{}, world);
    return desk.view();
  }

  // Ouvre, puis reçoit la liste entière et le verdict de l'ouverture.
  void OpenWithList() {
    desk.Toggle(state, link, world, now_ms);
    REQUIRE(Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
    Feed(ArmoryListStartFrame(static_cast<std::uint16_t>(kEntries.size()), kMaxPieces, {"Lyra"}));
    Feed(ArmoryListFrame(kEntries));
    Feed(ArmoryListEndFrame(static_cast<std::uint16_t>(kEntries.size())));
    Feed(ArmoryVerdictFrame(
        {.cmd = Wire(ArmoryCommand::kOpen), .count = static_cast<std::uint16_t>(kEntries.size())}));
  }

  [[nodiscard]] const ArmoryPieceView* Piece(std::uint32_t piece_no) {
    for (const ArmoryPieceView& piece : Compose().pieces) {
      if (piece.piece_no == piece_no) {
        return &piece;
      }
    }
    return nullptr;
  }
};

}  // namespace

TEST_CASE("Armurerie : sans la règle du serveur, rien ne s'ouvre et le refus se dit",
          "[app][armory]") {
  Bench bench;
  bench.world.session().armory_protocol = 0;
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  CHECK_FALSE(bench.state.open);
  CHECK(bench.Silent());
  REQUIRE_FALSE(bench.world.chat_lines().empty());
  CHECK(bench.world.chat_lines().back().text == "Ce serveur ne sert pas l'armurerie.");
}

TEST_CASE("Armurerie : l'ouvrir prend l'armurerie au serveur, et la vue charge", "[app][armory]") {
  Bench bench;
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  CHECK(bench.state.open);
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
  CHECK(bench.Compose().loading);
  CHECK(bench.Compose().pieces.empty());
}

TEST_CASE("Armurerie : la vue d'une pièce se compose depuis sim et le sac", "[app][armory]") {
  Bench bench;
  // La pièce « sur moi » a quitté la place que le serveur a photographiée : le
  // sac la tient ailleurs, portée. La place photographiée tient autre chose.
  bench.world.inventory().Put(
      BagItem(kMovedSlot, kSword, kWeaponType, ro::sim::kEquipWeapon, ro::sim::kEquipWeapon, 7));
  bench.world.inventory().Put(
      BagItem(kPhotoSlot, kSword, kWeaponType, ro::sim::kEquipWeapon, 0, 0));
  bench.OpenWithList();
  const ro::ui::ArmoryView& view = bench.Compose();
  CHECK_FALSE(view.loading);
  CHECK_FALSE(view.blocked);
  CHECK(view.piece_capacity == kMaxPieces);
  CHECK(view.notice.empty());
  REQUIRE(view.pieces.size() == kEntries.size());

  const ArmoryPieceView* stored = bench.Piece(kStoredNo);
  REQUIRE(stored != nullptr);
  CHECK(stored->place == ArmoryPlace::kStored);
  CHECK(stored->family == ArmoryFamily::kWeapon);
  CHECK(stored->two_handed);
  CHECK(stored->wearable_here);
  CHECK(stored->name == "#" + std::to_string(kTwoHandSword));
  CHECK(stored->set_nos.empty());

  const ArmoryPieceView* away = bench.Piece(kAwayNo);
  REQUIRE(away != nullptr);
  CHECK(away->place == ArmoryPlace::kElsewhere);
  CHECK(away->holder == "Lyra");
  CHECK(away->family == ArmoryFamily::kShield);
  CHECK_FALSE(away->wearable_here);

  const ArmoryPieceView* on_me = bench.Piece(kOnMeNo);
  REQUIRE(on_me != nullptr);
  CHECK(on_me->place == ArmoryPlace::kOnMe);
  CHECK(on_me->worn);

  CHECK(bench.Piece(kCostumeNo)->family == ArmoryFamily::kCostume);
  // Sur moi d'après le serveur, mais le sac ne l'a plus : elle n'est pas portée.
  CHECK_FALSE(bench.Piece(kLostNo)->worn);
}

TEST_CASE("Armurerie : le compte de l'équipement non porté se lit dans le sac", "[app][armory]") {
  Bench bench;
  // Deux pièces non portées, une portée, et une munition : seules les deux
  // premières iraient à l'armurerie.
  bench.world.inventory().Put(BagItem(2, kSword, kWeaponType, ro::sim::kEquipWeapon, 0, 0));
  bench.world.inventory().Put(BagItem(3, kGuard, kArmorType, ro::sim::kEquipShield, 0, 0));
  bench.world.inventory().Put(
      BagItem(4, kCap, kArmorType, ro::sim::kEquipHeadTop, ro::sim::kEquipHeadTop, 0));
  bench.world.inventory().Put(BagItem(5, kCap, kArmorType, ro::sim::kEquipAmmo, 0, 0));
  bench.OpenWithList();
  CHECK(bench.Compose().unworn_count == 2);
}

TEST_CASE("Armurerie : chaque intention des pièces part avec ce que l'émetteur porte",
          "[app][armory]") {
  Bench bench;
  bench.OpenWithList();

  bench.Do({.verb = ArmoryVerb::kWithdraw, .piece_no = kStoredNo});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kWithdraw), kStoredNo));
  CHECK(bench.Piece(kStoredNo)->pending);

  bench.Do({.verb = ArmoryVerb::kStore, .piece_no = kOnMeNo});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDepositPiece), kOnMeNo));
  CHECK(bench.Piece(kOnMeNo)->pending);

  bench.Do({.verb = ArmoryVerb::kDeposit, .bag_slot = kLooseSlot, .deposit_worn = true});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDeposit), kLooseSlot));

  bench.Do({.verb = ArmoryVerb::kStoreUnworn});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDepositUnworn), 0));

  bench.Do({.verb = ArmoryVerb::kClose});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kClose), 0));
  CHECK(bench.Compose().pieces.empty());
}

TEST_CASE("Armurerie : un second clic ne redemande pas, et le dit", "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.Do({.verb = ArmoryVerb::kWithdraw, .piece_no = kStoredNo});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kWithdraw), kStoredNo));
  bench.Do({.verb = ArmoryVerb::kWithdraw, .piece_no = kStoredNo});
  CHECK(bench.Silent());
  CHECK(bench.Compose().notice == "Ce geste attend déjà la réponse du serveur.");
  CHECK(bench.Compose().notice_tone == ArmoryTone::kRefusal);
}

TEST_CASE("Armurerie : un retrait fait se dit au nom de la pièce, même partie de la liste",
          "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.Do({.verb = ArmoryVerb::kWithdraw, .piece_no = kStoredNo});
  REQUIRE_FALSE(bench.Command().empty());
  // L'ordre du serveur : la différence, puis le verdict.
  bench.Feed(ArmoryPieceGoneFrame(kStoredNo));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kWithdraw),
                                 .arg = kStoredNo,
                                 .piece_no = kStoredNo,
                                 .count = 1}));
  const ro::ui::ArmoryView& view = bench.Compose();
  CHECK(view.notice == "« #" + std::to_string(kTwoHandSword) + " » est dans votre Inventory.");
  CHECK(view.notice_tone == ArmoryTone::kDone);
  CHECK(bench.Piece(kStoredNo) == nullptr);
}

TEST_CASE("Armurerie : un refus du serveur se dit, puis s'éteint", "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.Do({.verb = ArmoryVerb::kWithdraw, .piece_no = kStoredNo});
  REQUIRE_FALSE(bench.Command().empty());
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kWithdraw),
                                 .result = Wire(ArmoryResult::kInventoryFull),
                                 .arg = kStoredNo}));
  CHECK(bench.Compose().notice ==
        "#" + std::to_string(kTwoHandSword) + " : Votre Inventory est plein.");
  CHECK(bench.Compose().notice_tone == ArmoryTone::kRefusal);
  // La marque « en vol » est levée : le geste se rend.
  CHECK_FALSE(bench.Piece(kStoredNo)->pending);

  bench.now_ms += 60'000;
  bench.Do({});
  CHECK(bench.Compose().notice.empty());
}

TEST_CASE("Armurerie : un refus inconnu dit son code", "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.Do({.verb = ArmoryVerb::kDeposit, .bag_slot = kLooseSlot});
  REQUIRE_FALSE(bench.Command().empty());
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kDeposit), .result = kUnknownResult, .arg = kLooseSlot}));
  CHECK(bench.Compose().notice == "L'armurerie a refusé ce geste (code 99).");
}

TEST_CASE("Armurerie : un autre compte de jeu la tient, et les gestes se grisent",
          "[app][armory]") {
  Bench bench;
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE_FALSE(bench.Command().empty());
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kOpen), .result = Wire(ArmoryResult::kInUse)}));
  const ro::ui::ArmoryView& view = bench.Compose();
  CHECK(view.blocked);
  CHECK_FALSE(view.loading);
  CHECK(view.notice_tone == ArmoryTone::kRefusal);
  CHECK(view.notice.starts_with("L'armurerie est déjà ouverte sur un autre"));
}

TEST_CASE("Armurerie : les gestes des sets ne partent pas, et le disent", "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  for (const ArmoryVerb verb :
       {ArmoryVerb::kCreateSet, ArmoryVerb::kRenameSet, ArmoryVerb::kDeleteSet,
        ArmoryVerb::kSetPlace, ArmoryVerb::kClearPlace, ArmoryVerb::kTakeSet, ArmoryVerb::kWearSet,
        ArmoryVerb::kStoreSet}) {
    bench.Do({.verb = verb, .piece_no = kStoredNo, .set_no = 1});
    CHECK(bench.Compose().notice_tone == ArmoryTone::kRefusal);
    CHECK(bench.Compose().notice.starts_with("Les sets ne sont pas encore servis"));
  }
  CHECK(bench.Silent());
  CHECK(bench.Compose().sets.empty());
}

TEST_CASE("Armurerie : le rangement non porté s'enchaîne par lots et dit son bilan",
          "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.Do({.verb = ArmoryVerb::kStoreUnworn});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDepositUnworn), 0));
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kDepositUnworn), .count = 24, .remaining = 3}));
  CHECK(bench.Compose().notice == "Rangement en cours : 24 pièce(s) rangée(s)...");
  // Un second clic pendant l'enchaînement ne relance rien.
  bench.Do({.verb = ArmoryVerb::kStoreUnworn});
  CHECK(bench.Compose().notice == "Le rangement de l'équipement non porté est déjà en cours.");
  CHECK(bench.Silent());

  // Le lot suivant part à son pas, sans geste du joueur.
  bench.now_ms += ro::sim::kArmoryUnwornCadenceMs;
  bench.Do({});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDepositUnworn), 0));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDepositUnworn), .count = 3}));
  CHECK(bench.Compose().notice == "27 pièce(s) rangée(s) dans l'armurerie.");
  bench.now_ms += ro::sim::kArmoryUnwornCadenceMs;
  bench.Do({});
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : une liste incomplète se redemande, puis se dit", "[app][armory]") {
  Bench bench;
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE_FALSE(bench.Command().empty());
  const auto lying_list = [&bench] {
    bench.Feed(ArmoryListStartFrame(2, kMaxPieces, {}));
    bench.Feed(ArmoryListFrame(std::vector<ArmoryEntrySpec>{kEntries[0]}));
    bench.Feed(ArmoryListEndFrame(2));
    bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = 2}));
  };
  lying_list();
  bench.Do({});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
  lying_list();
  bench.Do({});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
  lying_list();
  bench.Do({});
  CHECK(bench.Silent());
  CHECK(bench.Compose().notice ==
        "La liste de l'armurerie est arrivée incomplète : fermez et rouvrez la fenêtre.");
}

TEST_CASE("Armurerie : « Vers l'armurerie » et le glisser vers le sac", "[app][armory]") {
  Bench bench;
  bench.world.inventory().Put(BagItem(kLooseSlot, kCap, kArmorType, ro::sim::kEquipHeadTop, 0, 0));
  bench.OpenWithList();
  bench.desk.Deposit(kLooseSlot, bench.link, bench.world, bench.now_ms);
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDeposit), kLooseSlot));
  bench.desk.Withdraw(kStoredNo, bench.link, bench.world, bench.now_ms);
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kWithdraw), kStoredNo));
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kDeposit), .arg = kLooseSlot, .piece_no = 106, .count = 1}));
  CHECK(bench.Compose().notice == "« #" + std::to_string(kCap) + " » est rangée dans l'armurerie.");
}

TEST_CASE("Armurerie : la session finie oublie tout, sans un mot au serveur", "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.desk.Forget(bench.state, false);
  CHECK_FALSE(bench.state.open);
  CHECK_FALSE(bench.state.store_replaced);
  CHECK(bench.Compose().pieces.empty());
  CHECK(bench.Compose().notice.empty());
  CHECK(bench.Silent());
  REQUIRE(bench.desk.PieceLink(kStoredNo) == std::nullopt);
}
