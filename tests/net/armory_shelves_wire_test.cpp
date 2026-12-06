// LES DEUX ÉTAGÈRES DE L'ARMURERIE : les pièces et les costumes, chacune son
// plafond. Le début de liste `ZC 0x0F7B` donne les deux, une entrée dit sa
// famille par le drapeau `0x02`, et le verdict 28 dit l'étagère des costumes
// pleine. `sim::Armory` compte les lignes de chaque étagère, et le rangement
// du non porté continue tant qu'une étagère a encore de la place.
//
// Les trames sont bâties octet par octet d'après le fil du serveur, pas par
// l'encodeur engendré.

#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/inventory.h"

#include "support/armory_frames.h"
#include "support/net_frames.h"

using ro::net::ApplyArmoryFrame;
using ro::net::FrameOutcome;
using ro::sim::Armory;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::sim::ArmoryShelf;
using ro::sim::ArmoryShelfOf;
using ro::sim::ArmoryShelfRank;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryOldListStartFrame;
using ro::test_support::ArmoryPieceFrame;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;

namespace {

constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint16_t kMaxCostumes = 1500;
constexpr std::uint32_t kNowMs = 10'000;
constexpr std::uint8_t kArmorType = 4;
constexpr std::uint8_t kWeaponType = 5;
constexpr std::uint8_t kWearableHereEntry = 0x01;
constexpr std::uint8_t kCostumeEntry = 0x02;
// Le verdict « étagère des costumes pleine », tel que le serveur l'écrit.
constexpr std::uint8_t kCostumesFullWire = 28;

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}

[[nodiscard]] ArmoryEntrySpec Piece(std::uint32_t piece_no) {
  return ArmoryEntrySpec{
      .piece_no = piece_no, .type = kArmorType, .location = ro::sim::kEquipArmor};
}

[[nodiscard]] ArmoryEntrySpec Costume(std::uint32_t piece_no) {
  return ArmoryEntrySpec{.piece_no = piece_no,
                         .flags = kCostumeEntry,
                         .type = kArmorType,
                         .location = ro::sim::kEquipCostumeHeadTop};
}

// Une armurerie ouverte sur ces lignes, sous les deux plafonds.
[[nodiscard]] Armory OpenedWith(const std::vector<ArmoryEntrySpec>& entries,
                                std::uint16_t max_pieces = kMaxPieces,
                                std::uint16_t max_costumes = kMaxCostumes) {
  Armory armory;
  const auto count = static_cast<std::uint16_t>(entries.size());
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(count, max_pieces, {}, -1, max_costumes)),
                           armory) == FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListFrame(entries)), armory) == FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListEndFrame(count)), armory) == FrameOutcome::kApplied);
  return armory;
}

[[nodiscard]] int Rows(const Armory& armory, ArmoryShelf shelf) {
  return armory.ShelfRows()[ArmoryShelfRank(shelf)];
}

}  // namespace

TEST_CASE("Armurerie, étagères : le début de liste donne les deux plafonds",
          "[net][armory][shelves]") {
  const auto start = ro::net::DecodeArmoryListStart(
      ArmoryListStartFrame(5, kMaxPieces, {"Aldric"}, -1, kMaxCostumes));
  REQUIRE(start.has_value());
  CHECK(start->total == 5);
  CHECK(start->max_pieces == kMaxPieces);
  CHECK(start->max_costumes == kMaxCostumes);
  REQUIRE(start->holder_names.size() == 1);
  CHECK(start->holder_names[0] == "Aldric");

  // Un plafond nul se garde tel quel : le serveur refuse alors cette famille.
  const auto closed =
      ro::net::DecodeArmoryListStart(ArmoryListStartFrame(0, kMaxPieces, {}, -1, 0));
  REQUIRE(closed.has_value());
  CHECK(closed->max_costumes == 0);

  Armory armory = OpenedWith({}, kMaxPieces, kMaxCostumes);
  CHECK(armory.max_pieces() == kMaxPieces);
  CHECK(armory.max_costumes() == kMaxCostumes);
  CHECK(armory.Capacity(ArmoryShelf::kPieces) == kMaxPieces);
  CHECK(armory.Capacity(ArmoryShelf::kCostumes) == kMaxCostumes);

  // L'oubli efface les deux plafonds.
  armory.Forget();
  CHECK(armory.max_pieces() == 0);
  CHECK(armory.max_costumes() == 0);
}

TEST_CASE("Armurerie, étagères : le début de liste de l'ancien serveur est refusé",
          "[net][armory][shelves]") {
  // Sans noms, il a deux octets de moins que la plus courte trame admise ; avec
  // un nom, sa queue ne tombe plus sur des noms entiers. Aucun des deux ne se
  // lit comme un plafond de costumes fait de deux octets de nom.
  CHECK_FALSE(ro::net::DecodeArmoryListStart(ArmoryOldListStartFrame(3, kMaxPieces, {})));
  CHECK_FALSE(ro::net::DecodeArmoryListStart(ArmoryOldListStartFrame(3, kMaxPieces, {"Aldric"})));
  CHECK_FALSE(
      ro::net::DecodeArmoryListStart(ArmoryOldListStartFrame(3, kMaxPieces, {"Aldric", "Lyra"})));

  // Appliqué, il n'ouvre rien et ne touche à rien.
  Armory armory;
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryOldListStartFrame(0, kMaxPieces, {"Aldric"})), armory) ==
        FrameOutcome::kUndecodable);
  CHECK_FALSE(armory.open());
  CHECK(armory.max_pieces() == 0);
}

TEST_CASE("Armurerie, étagères : l'ouverture d'un serveur à l'ancien format ne tient rien",
          "[net][armory][shelves]") {
  // La séquence entière : le début de liste refusé, la liste et sa fin sans
  // liste où se poser, puis le verdict qui dit l'ouverture faite.
  Armory armory;
  armory.NoteSent(ArmoryCommand::kOpen, 0, 0);
  const std::vector<ArmoryEntrySpec> entries = {Piece(1), Costume(2)};
  const auto count = static_cast<std::uint16_t>(entries.size());
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryOldListStartFrame(count, kMaxPieces, {})), armory) ==
        FrameOutcome::kUndecodable);
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryListFrame(entries)), armory) == FrameOutcome::kIgnored);
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryListEndFrame(count)), armory) != FrameOutcome::kUndecodable);
  CHECK(ApplyArmoryFrame(
            FrameOf(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = count})),
            armory) == FrameOutcome::kApplied);
  CHECK_FALSE(armory.open());
  CHECK(armory.list_unreadable());
  CHECK_FALSE(armory.list_incomplete());
  CHECK_FALSE(armory.InFlight(ArmoryCommand::kOpen, 0));
}

TEST_CASE("Armurerie, étagères : une entrée dit sa famille par le drapeau 0x02",
          "[net][armory][shelves]") {
  ArmoryEntrySpec wearable_costume = Costume(2);
  wearable_costume.flags = kCostumeEntry | kWearableHereEntry;
  ArmoryEntrySpec wearable_piece = Piece(3);
  wearable_piece.flags = kWearableHereEntry;
  // Un costume que le serveur ne marque pas reste une pièce : la famille est
  // celle du fil, pas celle que le client déduirait de l'emplacement.
  ArmoryEntrySpec unflagged = Costume(4);
  unflagged.flags = 0;
  const std::vector<ArmoryEntrySpec> entries = {Piece(1), wearable_costume, wearable_piece,
                                                unflagged};

  const auto pieces = ro::net::DecodeArmoryList(ArmoryListFrame(entries), 0);
  REQUIRE(pieces.has_value());
  REQUIRE(pieces->size() == 4);
  CHECK_FALSE((*pieces)[0].costume);
  CHECK((*pieces)[1].costume);
  CHECK((*pieces)[1].wearable_here);
  CHECK_FALSE((*pieces)[2].costume);
  CHECK((*pieces)[2].wearable_here);
  CHECK_FALSE((*pieces)[3].costume);

  const auto single = ro::net::DecodeArmoryPiece(ArmoryPieceFrame(Costume(9)), 0);
  REQUIRE(single.has_value());
  CHECK(single->costume);
  CHECK(ArmoryShelfOf(*single) == ArmoryShelf::kCostumes);
}

TEST_CASE("Armurerie, étagères : le verdict 28 dit les costumes pleins", "[net][armory][shelves]") {
  CHECK(Wire(ArmoryResult::kCostumesFull) == kCostumesFullWire);
  const auto verdict = ro::net::DecodeArmoryVerdict(
      ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDeposit), .result = kCostumesFullWire}));
  REQUIRE(verdict.has_value());
  CHECK(verdict->result == ArmoryResult::kCostumesFull);
  CHECK(verdict->result != ArmoryResult::kFull);
}

TEST_CASE("Armurerie, étagères : chaque étagère compte ses lignes, sorties comprises",
          "[net][armory][shelves]") {
  ArmoryEntrySpec on_me_costume = Costume(3);
  on_me_costume.where = static_cast<std::uint8_t>(ro::sim::ArmoryWhere::kOnMe);
  Armory armory = OpenedWith({Piece(1), Piece(2), on_me_costume, Costume(4), Costume(5)});
  CHECK(Rows(armory, ArmoryShelf::kPieces) == 2);
  CHECK(Rows(armory, ArmoryShelf::kCostumes) == 3);

  // Une différence ajoute à l'étagère de sa ligne.
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryPieceFrame(Costume(6))), armory) ==
          FrameOutcome::kApplied);
  CHECK(Rows(armory, ArmoryShelf::kPieces) == 2);
  CHECK(Rows(armory, ArmoryShelf::kCostumes) == 4);
}

TEST_CASE("Armurerie, étagères : l'étagère d'un objet du sac", "[sim][armory][shelves]") {
  ro::sim::InventoryItem item;
  item.type = kArmorType;
  item.wearable_at = ro::sim::kEquipCostumeHeadTop;
  CHECK(ArmoryShelfOf(item) == ArmoryShelf::kCostumes);
  item.wearable_at = ro::sim::kEquipCostumeGarment;
  CHECK(ArmoryShelfOf(item) == ArmoryShelf::kCostumes);

  item.wearable_at = ro::sim::kEquipArmor;
  CHECK(ArmoryShelfOf(item) == ArmoryShelf::kPieces);

  // Une arme n'est jamais un costume, quel que soit son emplacement.
  item.type = kWeaponType;
  item.wearable_at = ro::sim::kEquipCostumeHeadTop;
  CHECK(ArmoryShelfOf(item) == ArmoryShelf::kPieces);
}

TEST_CASE("Armurerie, étagères : le non porté continue après une étagère pleine",
          "[net][armory][shelves]") {
  Armory armory = OpenedWith({});
  armory.NoteSent(ArmoryCommand::kDepositUnworn, 0, kNowMs);

  // Le lot range deux costumes, puis bute sur les pièces.
  ArmoryEntrySpec back = Piece(1);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryPieceFrame(Costume(2))), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryPieceFrame(Costume(3))), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDepositUnworn),
                                                       .result = Wire(ArmoryResult::kFull),
                                                       .count = 2,
                                                       .remaining = 4})),
                           armory) == FrameOutcome::kApplied);
  CHECK(armory.unworn_running());
  CHECK(armory.unworn_stored() == 2);
  CHECK(armory.unworn_stored_on(ArmoryShelf::kCostumes) == 2);
  CHECK(armory.unworn_stored_on(ArmoryShelf::kPieces) == 0);
  CHECK(armory.UnwornBatchDue(kNowMs + ro::sim::kArmoryUnwornCadenceMs));

  // Le lot suivant range une pièce revenue et bute sur les costumes ; une
  // pièce déjà rangée qui se redit ne compte pas deux fois.
  armory.NoteSent(ArmoryCommand::kDepositUnworn, 0, kNowMs + ro::sim::kArmoryUnwornCadenceMs);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryPieceFrame(back)), armory) == FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryPieceFrame(Costume(2))), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDepositUnworn),
                                                       .result = Wire(ArmoryResult::kCostumesFull),
                                                       .count = 1,
                                                       .remaining = 3})),
                           armory) == FrameOutcome::kApplied);
  CHECK(armory.unworn_running());
  CHECK(armory.unworn_stored() == 3);
  CHECK(armory.unworn_stored_on(ArmoryShelf::kPieces) == 1);
  CHECK(armory.unworn_stored_on(ArmoryShelf::kCostumes) == 2);

  // Le lot qui ne range plus rien arrête l'enchaînement, sans rien oublier.
  armory.NoteSent(ArmoryCommand::kDepositUnworn, 0, kNowMs + 2 * ro::sim::kArmoryUnwornCadenceMs);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDepositUnworn),
                                                       .result = Wire(ArmoryResult::kCostumesFull),
                                                       .count = 0,
                                                       .remaining = 3})),
                           armory) == FrameOutcome::kApplied);
  CHECK_FALSE(armory.unworn_running());
  CHECK(armory.unworn_stored() == 3);
  CHECK(armory.unworn_stored_on(ArmoryShelf::kCostumes) == 2);

  // Un nouveau rangement repart de zéro.
  armory.NoteSent(ArmoryCommand::kDepositUnworn, 0, kNowMs + 3 * ro::sim::kArmoryUnwornCadenceMs);
  CHECK(armory.unworn_stored() == 0);
  CHECK(armory.unworn_stored_on(ArmoryShelf::kCostumes) == 0);
}

TEST_CASE("Armurerie, étagères : un autre refus arrête le non porté", "[net][armory][shelves]") {
  Armory armory = OpenedWith({});
  armory.NoteSent(ArmoryCommand::kDepositUnworn, 0, kNowMs);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDepositUnworn),
                                                       .result = Wire(ArmoryResult::kFail),
                                                       .count = 2,
                                                       .remaining = 4})),
                           armory) == FrameOutcome::kApplied);
  CHECK_FALSE(armory.unworn_running());
}

TEST_CASE("Armurerie, étagères : un dépôt mené pendant le non porté n'entre pas dans son bilan",
          "[net][armory][shelves]") {
  constexpr std::uint16_t kBagSlot = 40;
  constexpr std::uint32_t kDepositedNo = 2;
  Armory armory = OpenedWith({});
  // Le dépôt part avant le lot : le serveur range son costume et le juge,
  // puis range la pièce du lot et juge celui-ci.
  armory.NoteSent(ArmoryCommand::kDeposit, kBagSlot, kNowMs);
  armory.NoteSent(ArmoryCommand::kDepositUnworn, 0, kNowMs);
  const auto apply = [&armory](std::vector<std::uint8_t> bytes) {
    REQUIRE(ApplyArmoryFrame(FrameOf(std::move(bytes)), armory) == FrameOutcome::kApplied);
  };
  apply(ArmoryPieceFrame(Costume(kDepositedNo)));
  apply(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDeposit),
                            .result = Wire(ArmoryResult::kOk),
                            .arg = kBagSlot,
                            .piece_no = kDepositedNo,
                            .count = 1}));
  apply(ArmoryPieceFrame(Piece(3)));
  apply(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDepositUnworn),
                            .result = Wire(ArmoryResult::kOk),
                            .count = 1,
                            .remaining = 0}));
  CHECK(armory.unworn_stored() == 1);
  CHECK(armory.unworn_stored_on(ArmoryShelf::kPieces) == 1);
  CHECK(armory.unworn_stored_on(ArmoryShelf::kCostumes) == 0);
}
