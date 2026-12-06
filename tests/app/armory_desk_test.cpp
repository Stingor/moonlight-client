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
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/render/sprite_catalog.h"
#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/world.h"
#include "ro/vfs/server_db.h"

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
using ro::test_support::ArmoryNamedCommandFrame;
using ro::test_support::ArmoryPieceGoneFrame;
using ro::test_support::ArmoryPlaceCommandFrame;
using ro::test_support::ArmorySetFrame;
using ro::test_support::ArmorySetGoneFrame;
using ro::test_support::ArmorySetListFrame;
using ro::test_support::ArmorySetSpec;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::ArmoryVerdictSpec;
using ro::test_support::FrameOf;
using ro::ui::ArmoryFamily;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmorySetView;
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
  // La base du serveur, non lue tant qu'un essai ne la pose pas.
  ro::vfs::ServerDb server_db;
  std::uint32_t now_ms = kNowMs;

  Bench() : link(ro::test::Connect(server)) {
    world.session().armory_protocol = ro::net::kArmoryProtocolPieces;
    world.session().server_rules_received = true;
  }

  // La commande que le serveur vient de recevoir, vide s'il n'a rien reçu.
  [[nodiscard]] std::vector<std::uint8_t> Command(int timeout_ms = 2000) {
    return ro::test_support::WithoutOpenSerial(
        server.Receive(ArmoryCommandFrame(0, 0).size(), timeout_ms));
  }
  [[nodiscard]] bool Silent() { return Command(kSilenceMs).empty(); }
  // Une commande à suite : un nom de set, ou une pièce.
  [[nodiscard]] std::vector<std::uint8_t> CommandOf(std::size_t size) {
    return server.Receive(size);
  }

  void Feed(std::vector<std::uint8_t> bytes) {
    REQUIRE(desk.ApplyFrame(FrameOf(std::move(bytes)), now_ms) == ro::net::FrameOutcome::kApplied);
  }

  void Do(ArmoryWindowAction asked) { desk.Apply(asked, state, link, world, now_ms); }

  const ro::ui::ArmoryView& Compose() {
    desk.Compose(ArmoryTables{.server_db = &server_db}, world);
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

  [[nodiscard]] const ArmorySetView* Set(std::uint16_t set_no) {
    for (const ArmorySetView& set : Compose().sets) {
      if (set.set_no == set_no) {
        return &set;
      }
    }
    return nullptr;
  }
};

// Un set de la liste : l'arme à deux mains rangée à sa place, et le bouclier
// sorti par un autre personnage.
constexpr std::uint16_t kHuntNo = 3;
constexpr std::uint16_t kMaxSets = 60;
constexpr std::uint8_t kWeaponPlace = 1;
constexpr std::uint8_t kShieldPlace = 5;
// Un job que la table de l'essai ne nomme pas : les tables sont vides.
constexpr std::uint16_t kKnightJob = 7;

[[nodiscard]] ArmorySetSpec Hunt() {
  return ArmorySetSpec{.set_no = kHuntNo,
                       .order = 1,
                       .job = kKnightJob,
                       .name = "Chasse",
                       .pieces = {{kWeaponPlace, kStoredNo}}};
}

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
  // Le masque du serveur déclare les deux mains, mais la base n'est pas lue :
  // la fenêtre ne le prétend pas.
  CHECK_FALSE(stored->two_handed);
  CHECK(stored->wearable_here);
  CHECK(stored->name == "#" + std::to_string(kTwoHandSword));
  CHECK(stored->set_nos.empty());

  CHECK_FALSE(stored->lost);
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
  CHECK_FALSE(on_me->lost);
  // Sur moi d'après le serveur, mais le sac ne l'a plus : ni portée, ni
  // dans l'Inventory.
  CHECK_FALSE(bench.Piece(kLostNo)->worn);
  CHECK(bench.Piece(kLostNo)->lost);

  // La base lue recompose : elle seule dit les deux mains.
  bench.server_db =
      ro::vfs::ServerDb::Known({{.item_id = kTwoHandSword, .locations = {"Both_Hand"}},
                                {.item_id = kSword, .locations = {"Right_Hand"}}},
                               {}, {});
  REQUIRE(bench.Piece(kStoredNo) != nullptr);
  CHECK(bench.Piece(kStoredNo)->two_handed);
  REQUIRE(bench.Piece(kOnMeNo) != nullptr);
  CHECK_FALSE(bench.Piece(kOnMeNo)->two_handed);
}

TEST_CASE("Armurerie : le compte de l'équipement non porté se lit dans le sac", "[app][armory]") {
  Bench bench;
  // Deux pièces non portées, une portée, une munition et une favorite : seules
  // les deux premières iraient à l'armurerie, qui laisse les favorites au sac.
  bench.world.inventory().Put(BagItem(2, kSword, kWeaponType, ro::sim::kEquipWeapon, 0, 0));
  bench.world.inventory().Put(BagItem(3, kGuard, kArmorType, ro::sim::kEquipShield, 0, 0));
  bench.world.inventory().Put(
      BagItem(4, kCap, kArmorType, ro::sim::kEquipHeadTop, ro::sim::kEquipHeadTop, 0));
  bench.world.inventory().Put(BagItem(5, kCap, kArmorType, ro::sim::kEquipAmmo, 0, 0));
  ro::sim::InventoryItem favorite = BagItem(6, kSword, kWeaponType, ro::sim::kEquipWeapon, 0, 0);
  favorite.favorite = true;
  bench.world.inventory().Put(favorite);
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

  bench.Do({.verb = ArmoryVerb::kDeposit, .bag_slot = kLooseSlot});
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

TEST_CASE("Armurerie : une liste incomplète se redemande une fois, puis se dit et grise tout",
          "[app][armory]") {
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
  // ⚠ UNE SEULE REDEMANDE : une troisième ouverture tomberait sous la cadence
  // du serveur, deux d'affilée.
  lying_list();
  bench.Do({});
  CHECK(bench.Silent());
  const ro::ui::ArmoryView& view = bench.Compose();
  CHECK(view.incomplete);
  CHECK(ro::ui::ArmoryGesturesShut(view));
  CHECK(view.retry_offered);
  // L'avis du verdict s'éteint ; la liste, elle, reste dite incomplète.
  bench.now_ms += ro::sim::kArmoryOrderGraceMs * 2;
  bench.Do({});
  CHECK(bench.Compose().incomplete);
  // « Réessayer » la redemande.
  bench.Do({.verb = ArmoryVerb::kRetry});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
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

TEST_CASE("Armurerie : les sets se composent depuis sim, avec le vrai plafond", "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.Feed(ArmorySetListFrame(kMaxSets, std::vector<ArmorySetSpec>{Hunt()}));
  const ro::ui::ArmoryView& view = bench.Compose();
  CHECK(view.set_capacity == kMaxSets);
  REQUIRE(view.sets.size() == 1);
  const ArmorySetView* hunt = bench.Set(kHuntNo);
  REQUIRE(hunt != nullptr);
  CHECK(hunt->name == "Chasse");
  CHECK(hunt->kind == ro::ui::ArmoryLayer::kGeneral);
  CHECK(hunt->order == 1);
  // Sans table des jobs, le job ne se nomme pas.
  CHECK(hunt->job.empty());
  REQUIRE(hunt->places.size() == 1);
  CHECK(hunt->places[0].place == kWeaponPlace);
  CHECK(hunt->places[0].piece_no == kStoredNo);
  CHECK(hunt->wearable_here);
  CHECK_FALSE(hunt->pending);
  // La pièce dit le set qui la cite.
  REQUIRE(bench.Piece(kStoredNo)->set_nos.size() == 1);
  CHECK(bench.Piece(kStoredNo)->set_nos[0] == kHuntNo);
  CHECK(bench.Piece(kAwayNo)->set_nos.empty());

  // Une différence change la vue, et sa révision : le bouclier, que ce
  // personnage ne peut pas porter, rejoint le set.
  const std::uint32_t revision = bench.Compose().revision;
  ArmorySetSpec changed = Hunt();
  changed.pieces.emplace_back(kShieldPlace, kAwayNo);
  bench.Feed(ArmorySetFrame(changed));
  CHECK(bench.Compose().revision != revision);
  CHECK(bench.Set(kHuntNo)->places.size() == 2);
  CHECK_FALSE(bench.Set(kHuntNo)->wearable_here);
  CHECK(bench.Piece(kAwayNo)->set_nos.size() == 1);

  bench.Feed(ArmorySetGoneFrame(kHuntNo));
  CHECK(bench.Compose().sets.empty());
  CHECK(bench.Piece(kStoredNo)->set_nos.empty());
}

TEST_CASE("Armurerie : chaque geste de set part avec ce que l'émetteur désigne", "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.Feed(ArmorySetListFrame(kMaxSets, std::vector<ArmorySetSpec>{Hunt()}));
  constexpr std::size_t kNamed = ro::proto::CzMoonlightArmoryCmdName::kWireSize;
  constexpr std::size_t kPlaced = ro::proto::CzMoonlightArmoryCmdPiece::kWireSize;

  // Créer : un nom d'usine qu'aucun set ne porte, et ce que je porte.
  bench.Do({.verb = ArmoryVerb::kCreateSet, .from_worn = true});
  CHECK(bench.CommandOf(kNamed) == ArmoryNamedCommandFrame(Wire(ArmoryCommand::kSetCreate),
                                                           ro::sim::kArmorySetFromWorn, "Set 2"));
  // Renommer : sans les blancs des bords.
  bench.Do({.verb = ArmoryVerb::kRenameSet, .set_no = kHuntNo, .set_name = "  Battue  "});
  CHECK(bench.CommandOf(kNamed) ==
        ArmoryNamedCommandFrame(Wire(ArmoryCommand::kSetRename), kHuntNo, "Battue"));
  // Poser et ôter : le numéro du set, et sa place dans les seize bits hauts.
  const std::uint32_t weapon_arg = ro::sim::ArmorySetArg(kHuntNo, kWeaponPlace);
  bench.Do({.verb = ArmoryVerb::kSetPlace,
            .piece_no = kStoredNo,
            .set_no = kHuntNo,
            .layer = ro::ui::ArmoryLayer::kGeneral,
            .place = kWeaponPlace});
  CHECK(bench.CommandOf(kPlaced) ==
        ArmoryPlaceCommandFrame(Wire(ArmoryCommand::kSetPlace), weapon_arg, kStoredNo));
  const std::uint32_t costume_arg = ro::sim::ArmorySetArg(
      kHuntNo, ro::sim::ArmorySetSlot(ro::sim::ArmorySetLayer::kCostume, kWeaponPlace + 1));
  bench.Do({.verb = ArmoryVerb::kClearPlace,
            .set_no = kHuntNo,
            .layer = ro::ui::ArmoryLayer::kCostume,
            .place = kWeaponPlace + 1});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kSetClear), costume_arg));
  // Prendre, porter en rangeant ce qu'il remplace, ranger, supprimer.
  bench.Do({.verb = ArmoryVerb::kTakeSet, .set_no = kHuntNo});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kSetTake), kHuntNo));
  CHECK(bench.Set(kHuntNo)->pending);
  bench.Do({.verb = ArmoryVerb::kWearSet, .set_no = kHuntNo, .store_replaced = true});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kSetWear),
                                              kHuntNo | ro::sim::kArmorySetWearStoresReplaced));
  bench.Do({.verb = ArmoryVerb::kStoreSet, .set_no = kHuntNo});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kSetStore), kHuntNo));
  bench.Do({.verb = ArmoryVerb::kDeleteSet, .set_no = kHuntNo});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kSetDelete), kHuntNo));
  // Porter sans ranger : le bit est absent.
  bench.Do({.verb = ArmoryVerb::kWearSet, .set_no = kHuntNo + 1, .store_replaced = false});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kSetWear), kHuntNo + 1));

  // Un nom vide ne part pas, et le dit.
  bench.Do({.verb = ArmoryVerb::kRenameSet, .set_no = kHuntNo, .set_name = "   "});
  CHECK(bench.Silent());
  CHECK(bench.Compose().notice == "Un set a besoin d'un nom.");
}

TEST_CASE("Armurerie : les verdicts des sets se disent au nom du set", "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.Feed(ArmorySetListFrame(kMaxSets, std::vector<ArmorySetSpec>{Hunt()}));
  const auto verdict = [&bench](ArmoryCommand command, std::uint32_t arg, ArmoryResult result,
                                std::uint16_t count, std::uint16_t remaining) {
    bench.Feed(ArmoryVerdictFrame({.cmd = Wire(command),
                                   .result = Wire(result),
                                   .arg = arg,
                                   .piece_no = kHuntNo,
                                   .count = count,
                                   .remaining = remaining}));
  };

  bench.Do({.verb = ArmoryVerb::kTakeSet, .set_no = kHuntNo});
  REQUIRE_FALSE(bench.Command().empty());
  verdict(ArmoryCommand::kSetTake, kHuntNo, ArmoryResult::kOk, 2, 1);
  CHECK(bench.Compose().notice ==
        "« Chasse » : 2 pièce(s) prise(s) dans l'Inventory. 1 pièce(s) du set laissée(s) de "
        "côté : absentes, sur un autre perso, non portables ou non identifiées.");
  CHECK(bench.Compose().notice_tone == ArmoryTone::kDone);
  CHECK_FALSE(bench.Set(kHuntNo)->pending);

  // « Prendre et porter » refusé d'emblée : rien n'est sorti.
  bench.Do({.verb = ArmoryVerb::kWearSet, .set_no = kHuntNo});
  REQUIRE_FALSE(bench.Command().empty());
  verdict(ArmoryCommand::kSetWear, kHuntNo, ArmoryResult::kEquipLocked, 0, 0);
  CHECK(bench.Compose().notice ==
        "Chasse : Votre personnage ne peut pas changer d'équipement en ce moment : rien n'a "
        "bougé.");
  CHECK(bench.Compose().notice_tone == ArmoryTone::kRefusal);

  // La création : au nom envoyé, avec ce que la photo n'a pas pris.
  bench.Do({.verb = ArmoryVerb::kCreateSet, .from_worn = true});
  REQUIRE_FALSE(bench.CommandOf(ro::proto::CzMoonlightArmoryCmdName::kWireSize).empty());
  verdict(ArmoryCommand::kSetCreate, ro::sim::kArmorySetFromWorn, ArmoryResult::kOk, 3, 1);
  CHECK(bench.Compose().notice ==
        "Le set « Set 2 » est créé. 1 pièce(s) portée(s) n'y entrent pas : l'armurerie les "
        "refuse.");

  // Un renommage refusé se dit au nom que le joueur a écrit.
  bench.Do({.verb = ArmoryVerb::kRenameSet, .set_no = kHuntNo, .set_name = "Battue"});
  REQUIRE_FALSE(bench.CommandOf(ro::proto::CzMoonlightArmoryCmdName::kWireSize).empty());
  verdict(ArmoryCommand::kSetRename, kHuntNo, ArmoryResult::kBadName, 0, 0);
  CHECK(bench.Compose().notice.starts_with("Battue : Ce nom de set est refusé"));

  // Créer et supprimer ont leur cadence : TOO_FAST se dit comme un refus.
  bench.Do({.verb = ArmoryVerb::kDeleteSet, .set_no = kHuntNo});
  REQUIRE_FALSE(bench.Command().empty());
  verdict(ArmoryCommand::kSetDelete, kHuntNo, ArmoryResult::kTooFast, 0, 0);
  CHECK(bench.Compose().notice ==
        "Chasse : Doucement : attendez un instant avant le geste suivant.");
}

TEST_CASE("Armurerie : une commande sans réponse voit son attente levée, et le dit",
          "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.Feed(ArmorySetListFrame(kMaxSets, std::vector<ArmorySetSpec>{Hunt()}));
  bench.Do({.verb = ArmoryVerb::kTakeSet, .set_no = kHuntNo});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kSetTake), kHuntNo));
  CHECK(bench.Set(kHuntNo)->pending);

  // Le serveur se tait : avant le délai de grâce, on attend encore.
  bench.now_ms += ro::sim::kArmoryOrderGraceMs - 1;
  bench.Do({});
  CHECK(bench.Set(kHuntNo)->pending);
  CHECK(bench.Compose().notice.empty());

  bench.now_ms += 1;
  bench.Do({});
  CHECK_FALSE(bench.Set(kHuntNo)->pending);
  CHECK(bench.Compose().notice ==
        "Le serveur n'a pas répondu à temps : réessayez dans un instant.");
  CHECK(bench.Compose().notice_tone == ArmoryTone::kRefusal);

  // Le geste se redemande.
  bench.Do({.verb = ArmoryVerb::kTakeSet, .set_no = kHuntNo});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kSetTake), kHuntNo));
}

TEST_CASE("Armurerie : le rangement non porté s'arrête quand un lot ne range rien",
          "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.Do({.verb = ArmoryVerb::kStoreUnworn});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDepositUnworn), 0));
  // Cinq pièces restent, mais ce lot n'en a rangé aucune : le suivant buterait
  // sur les mêmes.
  bench.Feed(
      ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDepositUnworn), .count = 0, .remaining = 5}));
  CHECK(bench.Compose().notice.starts_with("Rien à ranger"));
  bench.now_ms += ro::sim::kArmoryUnwornCadenceMs;
  bench.Do({});
  CHECK(bench.Silent());
  bench.now_ms += ro::sim::kArmoryOrderGraceMs;
  bench.Do({});
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : un lot qui échoue après avoir rangé dit son bilan avec le refus",
          "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.Do({.verb = ArmoryVerb::kStoreUnworn});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDepositUnworn), 0));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDepositUnworn),
                                 .result = Wire(ArmoryResult::kFail),
                                 .count = 4,
                                 .remaining = 2}));
  CHECK(bench.Compose().notice ==
        "4 pièce(s) rangée(s) dans l'armurerie. L'armurerie n'a pas pu faire ce geste.");
  CHECK(bench.Compose().notice_tone == ArmoryTone::kRefusal);
  // Le lot s'est arrêté.
  bench.now_ms += ro::sim::kArmoryUnwornCadenceMs;
  bench.Do({});
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : un renommage se dit au nom que le serveur a gardé", "[app][armory]") {
  Bench bench;
  bench.OpenWithList();
  bench.Feed(ArmorySetListFrame(kMaxSets, std::vector<ArmorySetSpec>{Hunt()}));
  // Une espace insécable en bord : le client l'envoie, le serveur la rogne.
  const std::string written = "Battue\xC2\xA0";
  bench.Do({.verb = ArmoryVerb::kRenameSet, .set_no = kHuntNo, .set_name = written});
  REQUIRE(bench.CommandOf(ro::proto::CzMoonlightArmoryCmdName::kWireSize) ==
          ArmoryNamedCommandFrame(Wire(ArmoryCommand::kSetRename), kHuntNo, written));
  ArmorySetSpec renamed = Hunt();
  renamed.name = "Battue";
  bench.Feed(ArmorySetFrame(renamed));
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kSetRename), .arg = kHuntNo, .piece_no = kHuntNo}));
  CHECK(bench.Compose().notice == "Le set s'appelle désormais « Battue ».");
}

namespace {

// UNE TOILE D'ESSAI : elle retient l'apparence peinte et dit si elle vit.
class RecordingCanvas final : public moonclient::ArmoryMannequinCanvas {
 public:
  RecordingCanvas(int& alive, ro::render::ActorLook& painted) : alive_(alive), painted_(painted) {
    ++alive_;
  }
  ~RecordingCanvas() override { --alive_; }
  RecordingCanvas(const RecordingCanvas&) = delete;
  RecordingCanvas& operator=(const RecordingCanvas&) = delete;
  RecordingCanvas(RecordingCanvas&&) = delete;
  RecordingCanvas& operator=(RecordingCanvas&&) = delete;

  [[nodiscard]] ro::ui::SkinImage Paint(const ro::render::ActorLook& look) override {
    painted_ = look;
    return ro::ui::SkinImage{.id = 1,
                             .width = ro::ui::kArmoryMannequinWidthPixels,
                             .height = ro::ui::kArmoryMannequinHeightPixels};
  }

 private:
  int& alive_;
  ro::render::ActorLook& painted_;
};

}  // namespace

TEST_CASE("Armurerie : le mannequin d'un set se pose sur sa vue et se libère à la fermeture",
          "[app][armory][mannequin]") {
  Bench bench;
  int alive = 0;
  ro::render::ActorLook painted;
  bench.desk.SeeMannequinCanvas([&]() -> std::unique_ptr<moonclient::ArmoryMannequinCanvas> {
    return std::make_unique<RecordingCanvas>(alive, painted);
  });
  bench.OpenWithList();
  bench.Feed(ArmorySetListFrame(kMaxSets, std::vector<ArmorySetSpec>{Hunt()}));
  REQUIRE_FALSE(bench.Set(kHuntNo)->mannequin.usable());

  ro::render::ActorLook body;
  body.player = true;
  body.job = kKnightJob;
  const std::vector<std::uint16_t> drawn = {kHuntNo};
  bench.desk.ComposeMannequins(&body, drawn);
  CHECK(bench.Set(kHuntNo)->mannequin.usable());
  CHECK(painted.job == kKnightJob);
  CHECK(painted.weapon == kTwoHandSword);
  CHECK(alive == 1);

  // Une composition refaite par une différence garde l'image.
  ArmorySetSpec renamed = Hunt();
  renamed.name = "Battue";
  bench.Feed(ArmorySetFrame(renamed));
  CHECK(bench.Set(kHuntNo)->mannequin.usable());

  bench.Do({.verb = ArmoryVerb::kClose});
  CHECK(alive == 0);
  CHECK(bench.desk.mannequins().held() == 0);
  const ArmorySetView* closed = bench.Set(kHuntNo);
  CHECK((closed == nullptr || !closed->mannequin.usable()));
}
