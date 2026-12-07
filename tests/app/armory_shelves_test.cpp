// LES DEUX ÉTAGÈRES DE L'ARMURERIE, VUES DE LA PARTIE : les pièces et les
// costumes, chacune sous son plafond, contre un serveur en boucle locale.
//
// 🔴 CE BANC TIENT LES CONTRÔLES AVANT LE GESTE : un objet du sac dont
// l'étagère est pleine se marque, et la fenêtre comme l'Inventory refusent de
// l'y lâcher ; l'autre étagère se range quand même. Une pièce sur moi qui
// revient garde sa ligne : aucun plafond ne la retient.

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/i18n.h"
#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/world.h"
#include "ro/vfs/server_db.h"

#include "items/armory_desk.h"
#include "items/armory_words.h"
#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using moonclient::ArmoryDesk;
using moonclient::ArmoryTables;
using moonclient::ArmoryUnwornSummary;
using moonclient::ArmoryUnwornTally;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::sim::ArmoryShelf;
using ro::sim::ArmoryShelfRank;
using ro::sim::ArmoryWhere;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryPieceFrame;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryTone;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint32_t kSword = 1116;
constexpr std::uint32_t kShirt = 2301;
constexpr std::uint32_t kCap = 2220;
constexpr std::uint32_t kCostumeHat = 19500;
constexpr std::uint32_t kCostumeCape = 20500;
constexpr std::uint8_t kWeaponType = 5;
constexpr std::uint8_t kArmorType = 4;
constexpr std::uint8_t kCostumeEntry = ro::net::kArmoryCostumeFlag;
constexpr std::uint8_t kRefine = 7;
constexpr std::uint32_t kNowMs = 10'000;

// Les lignes : une pièce rangée, une sur moi, un costume rangé, et une coiffe
// costume que le serveur ne marque pas — elle compte avec les pièces.
constexpr std::uint32_t kShirtNo = 201;
constexpr std::uint32_t kOnMeNo = 202;
constexpr std::uint32_t kHatNo = 203;
constexpr std::uint32_t kUnflaggedNo = 204;
// Ce qu'un lot range : une pièce et un costume neufs.
constexpr std::uint32_t kNewCapNo = 205;
constexpr std::uint32_t kNewHatNo = 206;
constexpr int kPieceRows = 3;
constexpr int kCostumeRows = 1;

// Le sac : la pièce sur moi, deux coiffes et deux costumes sans ligne.
constexpr std::uint16_t kOnMeSlot = 30;
constexpr std::uint16_t kCapSlot = 51;
constexpr std::uint16_t kOtherCapSlot = 52;
constexpr std::uint16_t kHatSlot = 53;
constexpr std::uint16_t kCapeSlot = 54;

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
    {.piece_no = kShirtNo, .item_id = kShirt, .type = kArmorType, .location = ro::sim::kEquipArmor},
    {.piece_no = kOnMeNo,
     .where = Wire(ArmoryWhere::kOnMe),
     .bag_slot = kOnMeSlot,
     .item_id = kSword,
     .type = kWeaponType,
     .location = ro::sim::kEquipWeapon,
     .refine = kRefine},
    {.piece_no = kHatNo,
     .flags = kCostumeEntry,
     .item_id = kCostumeHat,
     .type = kArmorType,
     .location = ro::sim::kEquipCostumeHeadTop},
    {.piece_no = kUnflaggedNo,
     .item_id = kCostumeHat,
     .type = kArmorType,
     .location = ro::sim::kEquipCostumeHeadTop},
};

[[nodiscard]] ro::sim::InventoryItem BagItem(std::uint16_t slot, std::uint32_t item_id,
                                             std::uint8_t type, std::uint32_t wearable_at,
                                             std::uint8_t refine = 0) {
  ro::sim::InventoryItem item;
  item.client_slot = slot;
  item.item_id = item_id;
  item.type = type;
  item.amount = 1;
  item.wearable_at = wearable_at;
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
  ro::vfs::ServerDb server_db;
  std::uint32_t now_ms = kNowMs;

  Bench() : link(ro::test::Connect(server)) {
    world.session().armory_protocol = ro::net::kArmoryProtocolPieces;
    world.session().server_rules_received = true;
    world.inventory().Put(BagItem(kOnMeSlot, kSword, kWeaponType, ro::sim::kEquipWeapon, kRefine));
    world.inventory().Put(BagItem(kCapSlot, kCap, kArmorType, ro::sim::kEquipHeadTop));
    world.inventory().Put(BagItem(kOtherCapSlot, kCap, kArmorType, ro::sim::kEquipHeadTop));
    world.inventory().Put(
        BagItem(kHatSlot, kCostumeHat, kArmorType, ro::sim::kEquipCostumeHeadTop));
    world.inventory().Put(
        BagItem(kCapeSlot, kCostumeCape, kArmorType, ro::sim::kEquipCostumeGarment));
  }

  [[nodiscard]] std::vector<std::uint8_t> Command(int timeout_ms = 2000) {
    return ro::test_support::WithoutOpenSerial(
        server.Receive(ArmoryCommandFrame(0, 0).size(), timeout_ms));
  }

  void Feed(std::vector<std::uint8_t> bytes) {
    REQUIRE(desk.ApplyFrame(FrameOf(std::move(bytes)), now_ms) == ro::net::FrameOutcome::kApplied);
  }

  void Do(ArmoryWindowAction asked) { desk.Apply(asked, state, link, world, now_ms); }

  const ro::ui::ArmoryView& Compose() {
    desk.Compose(ArmoryTables{.server_db = &server_db}, world);
    return desk.view();
  }

  // Ouvre sous ces deux plafonds, puis reçoit la liste et son verdict.
  void OpenUnder(std::uint16_t max_pieces, std::uint16_t max_costumes) {
    desk.Toggle(state, link, world, now_ms);
    REQUIRE(Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
    const auto count = static_cast<std::uint16_t>(kEntries.size());
    Feed(ArmoryListStartFrame(count, max_pieces, {}, -1, max_costumes));
    Feed(ArmoryListFrame(kEntries));
    Feed(ArmoryListEndFrame(count));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = count}));
  }

  [[nodiscard]] const ArmoryPieceView* Piece(std::uint32_t piece_no) {
    for (const ArmoryPieceView& piece : Compose().pieces) {
      if (piece.piece_no == piece_no) {
        return &piece;
      }
    }
    return nullptr;
  }

  [[nodiscard]] const ArmoryPieceView* BagView(std::uint16_t bag_slot) {
    for (const ArmoryPieceView& item : Compose().bag_items) {
      if (item.bag_slot == bag_slot) {
        return &item;
      }
    }
    return nullptr;
  }

  [[nodiscard]] std::vector<std::uint16_t> FullSlots() {
    const ro::ui::ArmoryView& view = Compose();
    return {view.shelf_full_slots.begin(), view.shelf_full_slots.end()};
  }
};

}  // namespace

TEST_CASE("Armurerie, étagères : les deux plafonds passent à la vue", "[app][armory][shelves]") {
  constexpr std::uint16_t kMaxPieces = 3000;
  constexpr std::uint16_t kMaxCostumes = 1500;
  Bench bench;
  // Avant la liste, aucun plafond n'est connu : un zéro n'y dit rien.
  CHECK_FALSE(bench.Compose().shelves_known);
  bench.OpenUnder(kMaxPieces, kMaxCostumes);
  const ro::ui::ArmoryView& view = bench.Compose();
  CHECK(view.shelves_known);
  CHECK(view.piece_capacity == kMaxPieces);
  CHECK(view.costume_capacity == kMaxCostumes);
  CHECK(view.shelf_full_slots.empty());
  // Tout le non porté entre : la pièce qui revient, deux coiffes, deux costumes.
  CHECK(view.unworn_count == 5);

  // Fermée, l'armurerie oublie les plafonds de sa dernière liste.
  bench.Do({.verb = ArmoryVerb::kClose});
  CHECK(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kClose), 0));
  CHECK_FALSE(bench.Compose().shelves_known);
}

TEST_CASE("Armurerie, étagères : « Ranger tous les costumes » vise les costumes qui entrent",
          "[app][armory][shelves]") {
  Bench bench;
  SECTION("l'étagère libre") {
    bench.OpenUnder(3000, 3000);
    // Ni la pièce qui revient, ni les coiffes : les deux costumes seuls.
    CHECK(std::ranges::equal(bench.Compose().unworn_costume_slots,
                             std::vector<std::uint16_t>{kHatSlot, kCapeSlot}));
  }
  SECTION("une seule place aux costumes") {
    bench.OpenUnder(3000, kCostumeRows + 1);
    CHECK(std::ranges::equal(bench.Compose().unworn_costume_slots,
                             std::vector<std::uint16_t>{kHatSlot}));
  }
  SECTION("l'étagère pleine") {
    bench.OpenUnder(3000, kCostumeRows);
    CHECK(bench.Compose().unworn_costume_slots.empty());
  }
}

TEST_CASE("Armurerie, étagères : la famille d'une ligne est celle du fil",
          "[app][armory][shelves]") {
  Bench bench;
  bench.OpenUnder(3000, 3000);
  REQUIRE(bench.Piece(kHatNo) != nullptr);
  CHECK(bench.Piece(kHatNo)->costume);
  // Même emplacement, sans le drapeau : la ligne compte avec les pièces.
  REQUIRE(bench.Piece(kUnflaggedNo) != nullptr);
  CHECK_FALSE(bench.Piece(kUnflaggedNo)->costume);
  CHECK_FALSE(bench.Piece(kShirtNo)->costume);

  // L'objet du sac sans ligne se juge par son type et son emplacement.
  REQUIRE(bench.BagView(kHatSlot) != nullptr);
  CHECK(bench.BagView(kHatSlot)->costume);
  CHECK(bench.BagView(kCapeSlot)->costume);
  CHECK_FALSE(bench.BagView(kCapSlot)->costume);
}

TEST_CASE("Armurerie, étagères : une étagère pleine refuse ce qui y entrerait, pas l'autre",
          "[app][armory][shelves]") {
  Bench bench;
  SECTION("les pièces pleines, les costumes libres") {
    bench.OpenUnder(kPieceRows, 5);
    CHECK(bench.FullSlots() == std::vector<std::uint16_t>{kCapSlot, kOtherCapSlot});
    CHECK(bench.BagView(kCapSlot)->shelf_full);
    CHECK_FALSE(bench.BagView(kHatSlot)->shelf_full);
    // La pièce qui revient, et les deux costumes ; les coiffes restent.
    CHECK(bench.Compose().unworn_count == 3);
  }
  SECTION("les costumes pleins, les pièces libres") {
    bench.OpenUnder(10, kCostumeRows);
    CHECK(bench.FullSlots() == std::vector<std::uint16_t>{kHatSlot, kCapeSlot});
    CHECK(bench.BagView(kHatSlot)->shelf_full);
    CHECK_FALSE(bench.BagView(kCapSlot)->shelf_full);
    CHECK(bench.Compose().unworn_count == 3);
  }
  SECTION("une seule place de chaque côté") {
    bench.OpenUnder(kPieceRows + 1, kCostumeRows + 1);
    CHECK(bench.FullSlots().empty());
    CHECK(bench.Compose().unworn_count == 3);
  }
  SECTION("un plafond nul ferme son étagère") {
    bench.OpenUnder(10, 0);
    CHECK(bench.FullSlots() == std::vector<std::uint16_t>{kHatSlot, kCapeSlot});
    CHECK(bench.Compose().costume_capacity == 0);
    // Le zéro vient de la liste : le titre l'écrira.
    CHECK(bench.Compose().shelves_known);
  }
  // La pièce sur moi garde sa ligne : jamais retenue, quelle que soit l'étagère.
  for (const std::uint16_t slot : bench.FullSlots()) {
    CHECK(slot != kOnMeSlot);
  }
}

TEST_CASE("Armurerie, étagères : une pièce sortie puis raffinée revient malgré l'étagère pleine",
          "[app][armory][shelves]") {
  // L'épée sortie, photographiée à +7, est montée à +9 dans le sac : le
  // serveur ne refait pas la photo. Elle garde sa ligne, et revient.
  constexpr std::uint8_t kRefinedAgain = 9;
  Bench bench;
  bench.OpenUnder(kPieceRows, 5);
  bench.world.inventory().Put(
      BagItem(kOnMeSlot, kSword, kWeaponType, ro::sim::kEquipWeapon, kRefinedAgain));
  CHECK(bench.FullSlots() == std::vector<std::uint16_t>{kCapSlot, kOtherCapSlot});
  CHECK(bench.Compose().unworn_count == 3);
}

TEST_CASE("Armurerie, étagères : une pièce sortie revient modifiée à une autre place du sac",
          "[app][armory][shelves]") {
  // Le sac ne porte aucun numéro de pièce : l'épée montée à +9 ailleurs
  // qu'à sa place n'a plus de ligne. Elle est de la sorte de la pièce perdue,
  // donc aucun plafond ne la retient ; le serveur jugera. Une seconde épée de
  // la même sorte, elle, n'a plus de pièce perdue à prendre.
  constexpr std::uint8_t kRefinedAgain = 9;
  constexpr std::uint16_t kMovedSlot = 60;
  constexpr std::uint16_t kSecondSwordSlot = 61;
  Bench bench;
  bench.OpenUnder(kPieceRows, 5);
  REQUIRE(bench.world.inventory().Take(kOnMeSlot, 1));
  bench.world.inventory().Put(
      BagItem(kMovedSlot, kSword, kWeaponType, ro::sim::kEquipWeapon, kRefinedAgain));
  CHECK(bench.FullSlots() == std::vector<std::uint16_t>{kCapSlot, kOtherCapSlot});
  REQUIRE(bench.BagView(kMovedSlot) != nullptr);
  CHECK_FALSE(bench.BagView(kMovedSlot)->shelf_full);
  CHECK(bench.Compose().unworn_count == 3);

  bench.world.inventory().Put(
      BagItem(kSecondSwordSlot, kSword, kWeaponType, ro::sim::kEquipWeapon));
  CHECK(bench.FullSlots() == std::vector<std::uint16_t>{kCapSlot, kOtherCapSlot, kSecondSwordSlot});
  CHECK(bench.BagView(kSecondSwordSlot)->shelf_full);
  CHECK_FALSE(bench.BagView(kMovedSlot)->shelf_full);
  CHECK(bench.Compose().unworn_count == 3);
}

TEST_CASE("Armurerie, étagères : l'Inventory reçoit les places que l'étagère pleine refuse",
          "[app][armory][shelves]") {
  Bench bench;
  bench.OpenUnder(kPieceRows, 5);
  (void)bench.Compose();
  ro::ui::InventoryWindowView bag;
  bench.desk.DressBag(bag, bench.state, bench.world);
  CHECK(bag.armory_accepts);
  CHECK(std::vector<std::uint16_t>(bag.armory_full_slots.begin(), bag.armory_full_slots.end()) ==
        std::vector<std::uint16_t>{kCapSlot, kOtherCapSlot});

  // Fenêtre fermée, le sac n'y envoie plus rien.
  bench.state.open = false;
  bench.desk.DressBag(bag, bench.state, bench.world);
  CHECK_FALSE(bag.armory_accepts);
}

TEST_CASE("Armurerie, étagères : porter un set dit les pièces remplacées restées au sac",
          "[app][armory][shelves]") {
  constexpr std::uint32_t kSetNo = 4;
  constexpr std::uint32_t kKept = 3;
  Bench bench;
  bench.OpenUnder(kPieceRows, 5);
  const auto worn = [&bench](ArmoryResult kept_result, std::uint32_t kept) {
    bench.Feed(ArmoryVerdictFrame(
        {.cmd = Wire(ArmoryCommand::kSetWear),
         .arg = kSetNo | ro::sim::kArmorySetWearStoresReplaced,
         .piece_no = kSetNo | (kept << ro::sim::kArmoryWearKeptShift) |
                     (std::uint32_t{Wire(kept_result)} << ro::sim::kArmoryWearKeptResultShift),
         .count = 2}));
    return bench.Compose().notice;
  };
  const std::string done = "Le set est porté : 2 pièce(s) habillée(s).";
  CHECK(worn(ArmoryResult::kOk, 0) == done);
  CHECK(worn(ArmoryResult::kCostumesFull, kKept) ==
        done +
            " 3 pièce(s) remplacée(s) restée(s) dans l'Inventory : L'armurerie n'a plus de "
            "place pour les costumes.");
  CHECK(worn(ArmoryResult::kFull, 1) ==
        done +
            " 1 pièce(s) remplacée(s) restée(s) dans l'Inventory : L'armurerie n'a plus de "
            "place pour les pièces.");
  // Le refus propre à une pièce se dit avec le mot de son verdict.
  CHECK(worn(ArmoryResult::kBound, 1) ==
        done + " 1 pièce(s) remplacée(s) restée(s) dans l'Inventory : " +
            moonclient::ArmoryRefusalText(ArmoryResult::kBound));
  // Un code que le client ne connaît pas se dit par son numéro.
  constexpr auto kUnknownResult = static_cast<ArmoryResult>(200);
  CHECK(worn(kUnknownResult, 2) ==
        done +
            " 2 pièce(s) remplacée(s) restée(s) dans l'Inventory : L'armurerie a refusé ce "
            "geste (code 200).");
  // Des pièces retenues sans raison : le compte seul, sans deux-points pendants.
  CHECK(worn(ArmoryResult::kOk, kKept) ==
        done + " 3 pièce(s) remplacée(s) restée(s) dans l'Inventory.");
  // FAIL ne dit pas l'échec du geste : le set est porté, ses pièces non rangées.
  CHECK(worn(ArmoryResult::kFail, 1) ==
        done +
            " 1 pièce(s) remplacée(s) restée(s) dans l'Inventory : L'armurerie n'a pas pu "
            "la ranger.");
  CHECK(worn(ArmoryResult::kFail, kKept) ==
        done +
            " 3 pièce(s) remplacée(s) restée(s) dans l'Inventory : L'armurerie n'a pas pu "
            "les ranger.");
  // Le compte tient dans un octet : à son plafond, il peut y en avoir plus.
  constexpr std::uint32_t kCappedKept = 255;
  constexpr std::uint32_t kBelowCap = 254;
  CHECK(worn(ArmoryResult::kFull, kCappedKept) ==
        done +
            " 255 ou plus pièce(s) remplacée(s) restée(s) dans l'Inventory : L'armurerie n'a "
            "plus de place pour les pièces.");
  CHECK(worn(ArmoryResult::kFull, kBelowCap) ==
        done +
            " 254 pièce(s) remplacée(s) restée(s) dans l'Inventory : L'armurerie n'a plus de "
            "place pour les pièces.");

  // LES DEUX AUTRES LANGUES, lues dans les catalogues que le dépôt livre.
  // Le français revient à la sortie, même sur un échec.
  struct FrenchAfter {
    FrenchAfter() = default;
    FrenchAfter(const FrenchAfter&) = delete;
    FrenchAfter& operator=(const FrenchAfter&) = delete;
    ~FrenchAfter() { ro::core::UseFrench(); }
  };
  const FrenchAfter french_after;
  const std::filesystem::path lang =
      std::filesystem::path(__FILE__).parent_path() / ".." / ".." / "lang";
  REQUIRE(ro::core::LoadLanguage(lang / "en.txt", "en").has_value());
  CHECK(worn(ArmoryResult::kFail, kCappedKept)
            .ends_with(" 255 or more replaced piece(s) left in the Inventory: The armory could "
                       "not store them."));
  CHECK(worn(ArmoryResult::kFail, 1).ends_with("The armory could not store it."));
  REQUIRE(ro::core::LoadLanguage(lang / "es.txt", "es").has_value());
  CHECK(worn(ArmoryResult::kFail, kCappedKept)
            .ends_with(" 255 o más pieza(s) reemplazada(s) se queda(n) en el Inventory: La "
                       "armería no pudo guardarlas."));
  CHECK(worn(ArmoryResult::kFail, 1).ends_with("La armería no pudo guardarla."));
}

TEST_CASE("Armurerie, étagères : un serveur d'avant les étagères n'ouvre pas une armurerie vide",
          "[app][armory][shelves]") {
  // La réponse entière d'un serveur à un seul plafond : son début de liste,
  // que le client refuse, une liste et sa fin qu'il n'a donc plus où poser,
  // et le verdict qui dit l'ouverture faite.
  Bench bench;
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
  const auto apply = [&bench](std::vector<std::uint8_t> bytes) {
    return bench.desk.ApplyFrame(FrameOf(std::move(bytes)), bench.now_ms);
  };
  const auto count = static_cast<std::uint16_t>(kEntries.size());
  CHECK(apply(ro::test_support::ArmoryOldListStartFrame(count, kPieceRows, {})) ==
        ro::net::FrameOutcome::kUndecodable);
  CHECK(apply(ArmoryListFrame(kEntries)) == ro::net::FrameOutcome::kIgnored);
  CHECK(apply(ArmoryListEndFrame(count)) != ro::net::FrameOutcome::kUndecodable);
  CHECK(apply(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = count})) ==
        ro::net::FrameOutcome::kApplied);

  CHECK_FALSE(bench.desk.armory().open());
  CHECK(bench.desk.armory().list_unreadable());
  const ro::ui::ArmoryView& view = bench.Compose();
  CHECK(view.unheld);
  CHECK_FALSE(view.loading);
  CHECK(view.pieces.empty());
  CHECK(view.notice_tone == ArmoryTone::kRefusal);
  CHECK(view.notice ==
        moonclient::ArmoryLocalRefusalText(moonclient::ArmoryLocalRefusal::kUnreadableList));
  // La fenêtre offre de réessayer, comme pour toute armurerie non tenue.
  CHECK(view.retry_offered);

  // Un serveur à jour, à l'ouverture suivante : la session la tient.
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  (void)bench.Command(150);
  // Fermée, la fenêtre oublie ce que la dernière ouverture a dit.
  CHECK_FALSE(bench.desk.armory().list_unreadable());
  bench.OpenUnder(kPieceRows, 5);
  CHECK(bench.desk.armory().open());
  CHECK_FALSE(bench.desk.armory().list_unreadable());
}

TEST_CASE("Armurerie, étagères : le refus 28 se dit par l'étagère des costumes",
          "[app][armory][shelves]") {
  Bench bench;
  bench.OpenUnder(3000, 3000);
  bench.Do({.verb = ArmoryVerb::kDeposit, .bag_slot = kHatSlot});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDeposit), kHatSlot));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDeposit),
                                 .result = Wire(ArmoryResult::kCostumesFull),
                                 .arg = kHatSlot}));
  CHECK(bench.Compose().notice ==
        "#" + std::to_string(kCostumeHat) + " : L'armurerie n'a plus de place pour les costumes.");
  CHECK(bench.Compose().notice_tone == ArmoryTone::kRefusal);

  bench.Do({.verb = ArmoryVerb::kDeposit, .bag_slot = kCapSlot});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDeposit), kCapSlot));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDeposit),
                                 .result = Wire(ArmoryResult::kFull),
                                 .arg = kCapSlot}));
  CHECK(bench.Compose().notice ==
        "#" + std::to_string(kCap) + " : L'armurerie n'a plus de place pour les pièces.");
}

TEST_CASE("Armurerie, étagères : un rangement mêlé dit ce qui est entré et ce qui reste",
          "[app][armory][shelves]") {
  Bench bench;
  // Une place de chaque côté.
  bench.OpenUnder(kPieceRows + 1, kCostumeRows + 1);
  bench.Do({.verb = ArmoryVerb::kStoreUnworn});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDepositUnworn), 0));

  // Le lot : la pièce sur moi revient, une coiffe et un costume entrent ; les
  // deux plafonds sont atteints, le verdict dit le premier.
  bench.Feed(ArmoryPieceFrame(
      {.piece_no = kOnMeNo, .item_id = kSword, .type = kWeaponType, .refine = kRefine}));
  bench.Feed(ArmoryPieceFrame({.piece_no = kNewCapNo,
                               .item_id = kCap,
                               .type = kArmorType,
                               .location = ro::sim::kEquipHeadTop}));
  bench.Feed(ArmoryPieceFrame({.piece_no = kNewHatNo,
                               .flags = kCostumeEntry,
                               .item_id = kCostumeHat,
                               .type = kArmorType,
                               .location = ro::sim::kEquipCostumeHeadTop}));
  REQUIRE(bench.world.inventory().Take(kOnMeSlot, 1));
  REQUIRE(bench.world.inventory().Take(kCapSlot, 1));
  REQUIRE(bench.world.inventory().Take(kHatSlot, 1));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDepositUnworn),
                                 .result = Wire(ArmoryResult::kFull),
                                 .count = 3,
                                 .remaining = 2}));
  CHECK(bench.Compose().notice == "Rangement en cours : 3 pièce(s) rangée(s)...");
  CHECK(bench.FullSlots() == std::vector<std::uint16_t>{kOtherCapSlot, kCapeSlot});

  // Une étagère pleine n'arrête pas l'enchaînement : le lot suivant part, et
  // c'est lui, qui ne range plus rien, qui l'arrête.
  bench.now_ms += ro::sim::kArmoryUnwornCadenceMs;
  bench.Do({});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDepositUnworn), 0));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDepositUnworn),
                                 .result = Wire(ArmoryResult::kFull),
                                 .remaining = 2}));
  const ro::ui::ArmoryView& view = bench.Compose();
  CHECK(view.notice ==
        "2 pièce(s) et 1 costume(s) rangés dans l'armurerie. 1 pièce(s) reste(nt) dans "
        "l'Inventory : l'armurerie n'a plus de place pour les pièces. 1 costume(s) reste(nt) "
        "dans l'Inventory : l'armurerie n'a plus de place pour les costumes.");
  CHECK(view.notice_tone == ArmoryTone::kRefusal);
  CHECK(view.unworn_count == 0);
}

TEST_CASE("Armurerie, étagères : le bilan du non porté, par famille", "[app][armory][shelves]") {
  const auto rank = [](ArmoryShelf shelf) { return ArmoryShelfRank(shelf); };
  ArmoryUnwornTally tally;
  CHECK(ArmoryUnwornSummary(tally).text.starts_with("Rien à ranger"));

  tally.stored[rank(ArmoryShelf::kPieces)] = 2;
  CHECK(ArmoryUnwornSummary(tally).text == "2 pièce(s) rangée(s) dans l'armurerie.");
  CHECK(ArmoryUnwornSummary(tally).tone == ArmoryTone::kDone);

  tally = {};
  tally.stored[rank(ArmoryShelf::kCostumes)] = 3;
  CHECK(ArmoryUnwornSummary(tally).text == "3 costume(s) rangé(s) dans l'armurerie.");

  // Rien n'est entré, mais le plafond a retenu : c'est un refus, pas « rien ».
  tally = {};
  tally.left[rank(ArmoryShelf::kCostumes)] = 2;
  CHECK(ArmoryUnwornSummary(tally).text ==
        "2 costume(s) reste(nt) dans l'Inventory : l'armurerie n'a plus de place pour les "
        "costumes.");
  CHECK(ArmoryUnwornSummary(tally).tone == ArmoryTone::kRefusal);
}
