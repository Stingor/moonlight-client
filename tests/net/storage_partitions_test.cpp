// LES PARTITIONS DU COFFRE, décodées — et les deux demandes.
//
// 🔴 CE BANC PORTE TROIS CHOSES QU'AUCUNE SESSION NE MONTRERAIT VITE :
//
//   · la PREMIÈRE trame remet toutes les cases à zéro avant d'appliquer les
//     siennes — un coffre relisté ne garde pas les marques d'avant ;
//   · les trames suivantes ne changent QUE les cases qu'elles citent ;
//   · chaque trame redit la partition affichée, même sans entrée.

#include "ro/net/storage_partitions.h"

#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/connection.h"
#include "ro/net/inventory.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/inventory.h"
#include "ro/sim/world.h"

#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"
#include "support/wire_bytes.h"

using ro::net::ApplyStorageFavoriteFrame;
using ro::net::ApplyStoragePartitionDefsFrame;
using ro::net::ApplyStoragePartitionsFrame;
using ro::net::Frame;
using ro::net::FrameOutcome;
using ro::net::kStoragePartitionsFirst;
using ro::net::RequestMoveToStoragePartition;
using ro::net::RequestStorageFavorite;
using ro::net::RequestStorageFavoriteImport;
using ro::net::RequestStoragePartition;
using ro::net::RequestStoragePartitionEdit;
using ro::net::StoragePartitionEdit;
using ro::net::StoragePartitionOp;
using ro::sim::InventoryItem;
using ro::sim::World;
using ro::test::Connect;
using ro::test::LoopbackServer;
using ro::test_support::PutU16;
using ro::test_support::PutU32;
using ro::test_support::ReadU16;

namespace {

struct Mark {
  std::uint16_t slot = 0;
  std::uint8_t partition = 0;
};

[[nodiscard]] Frame MarksFrame(std::uint8_t active, std::uint8_t flags,
                               const std::vector<Mark>& marks,
                               std::size_t announced = static_cast<std::size_t>(-1)) {
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, ro::proto::ZcMoonlightStoragePartitions::kOpcode);
  PutU16(bytes, 0);  // la longueur, réécrite plus bas
  bytes.push_back(active);
  bytes.push_back(flags);
  PutU16(bytes, static_cast<std::uint16_t>(announced == static_cast<std::size_t>(-1) ? marks.size()
                                                                                     : announced));
  for (const Mark& mark : marks) {
    PutU16(bytes, mark.slot);
    bytes.push_back(mark.partition);
  }
  bytes[2] = static_cast<std::uint8_t>(bytes.size() & 0xFF);
  bytes[3] = static_cast<std::uint8_t>(bytes.size() >> 8);
  return Frame{.opcode = ro::proto::ZcMoonlightStoragePartitions::kOpcode,
               .bytes = std::move(bytes)};
}

void Stock(World& world, std::uint16_t slot) {
  InventoryItem item;
  item.client_slot = slot;
  item.item_id = 501;
  item.amount = 1;
  world.storage().Put(item);
}

[[nodiscard]] int PartitionOf(const World& world, std::uint16_t slot) {
  const InventoryItem* const item = world.storage().Find(slot);
  return item == nullptr ? -1 : item->partition;
}

}  // namespace

TEST_CASE(
    "Partitions : la première trame repart de zéro, les suivantes ne changent que leurs cases",
    "[net][storage]") {
  World world;
  for (std::uint16_t slot = 1; slot <= 4; ++slot) {
    Stock(world, slot);
  }
  REQUIRE(ApplyStoragePartitionsFrame(
              MarksFrame(3, kStoragePartitionsFirst,
                         {Mark{.slot = 1, .partition = 3}, Mark{.slot = 2, .partition = 5}}),
              world) == FrameOutcome::kApplied);
  CHECK(PartitionOf(world, 1) == 3);
  CHECK(PartitionOf(world, 2) == 5);
  CHECK(PartitionOf(world, 3) == 0);
  CHECK(world.storage().active_partition() == 3);

  // Une trame qui suit : seule la case 3 change, la 1 et la 2 restent.
  REQUIRE(ApplyStoragePartitionsFrame(MarksFrame(3, 0, {Mark{.slot = 3, .partition = 7}}), world) ==
          FrameOutcome::kApplied);
  CHECK(PartitionOf(world, 1) == 3);
  CHECK(PartitionOf(world, 2) == 5);
  CHECK(PartitionOf(world, 3) == 7);

  // Une liste neuve efface ce qui n'y est pas.
  REQUIRE(ApplyStoragePartitionsFrame(
              MarksFrame(0, kStoragePartitionsFirst, {Mark{.slot = 4, .partition = 1}}), world) ==
          FrameOutcome::kApplied);
  CHECK(PartitionOf(world, 1) == 0);
  CHECK(PartitionOf(world, 2) == 0);
  CHECK(PartitionOf(world, 3) == 0);
  CHECK(PartitionOf(world, 4) == 1);
  CHECK(world.storage().active_partition() == 0);
}

TEST_CASE("Partitions : une trame sans entrée confirme la partition affichée", "[net][storage]") {
  World world;
  Stock(world, 1);
  REQUIRE(ApplyStoragePartitionsFrame(MarksFrame(4, 0, {}), world) == FrameOutcome::kApplied);
  CHECK(world.storage().active_partition() == 4);
  CHECK(PartitionOf(world, 1) == 0);
}

TEST_CASE("Partitions : une case inconnue s'ignore, un compte trop grand ne lit pas au-delà",
          "[net][storage]") {
  World world;
  Stock(world, 1);
  // La case 9 n'existe pas (retirée entre-temps) : ignorée, la trame passe.
  CHECK(ApplyStoragePartitionsFrame(
            MarksFrame(0, 0, {Mark{.slot = 9, .partition = 2}, Mark{.slot = 1, .partition = 2}}),
            world) == FrameOutcome::kApplied);
  CHECK(PartitionOf(world, 1) == 2);
  // Annonce dix entrées, n'en porte qu'une : on lit celle-là, pas plus.
  CHECK(ApplyStoragePartitionsFrame(MarksFrame(0, 0, {Mark{.slot = 1, .partition = 6}}, 10),
                                    world) == FrameOutcome::kApplied);
  CHECK(PartitionOf(world, 1) == 6);
}

TEST_CASE("Partitions : les deux demandes", "[net][storage]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);

  REQUIRE(RequestStoragePartition(link, 3).has_value());
  const std::vector<std::uint8_t> select =
      server.Receive(ro::proto::CzMoonlightStoragePartitionSelect::kWireSize);
  REQUIRE(select.size() == 5);
  CHECK(ReadU16(select, 0) == 0x0f72);
  CHECK(ReadU16(select, 2) == 5);  // la longueur, que le serveur lit
  CHECK(select[4] == 3);

  REQUIRE(RequestMoveToStoragePartition(link, 0x0102, 9).has_value());
  const std::vector<std::uint8_t> move =
      server.Receive(ro::proto::CzMoonlightStoragePartitionMove::kWireSize);
  REQUIRE(move.size() == 7);
  CHECK(ReadU16(move, 0) == 0x0f73);
  CHECK(ReadU16(move, 2) == 7);
  CHECK(ReadU16(move, 4) == 0x0102);
  CHECK(move[6] == 9);
}

namespace {

struct Def {
  std::uint8_t id = 0;
  std::uint8_t order = 0;
  std::uint16_t size = 0;
  std::uint32_t icon = 0;
  std::string name;
};

[[nodiscard]] Frame DefsFrame(std::uint8_t result, const std::vector<Def>& defs) {
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, ro::proto::ZcMoonlightStoragePartitionDefs::kOpcode);
  PutU16(bytes, 0);
  bytes.push_back(result);
  bytes.push_back(static_cast<std::uint8_t>(defs.size()));
  for (const Def& def : defs) {
    bytes.push_back(def.id);
    bytes.push_back(def.order);
    PutU16(bytes, def.size);
    PutU32(bytes, def.icon);
    for (std::size_t rank = 0; rank < ro::net::kStoragePartitionNameSize; ++rank) {
      bytes.push_back(rank < def.name.size() ? static_cast<std::uint8_t>(def.name[rank]) : 0);
    }
  }
  bytes[2] = static_cast<std::uint8_t>(bytes.size() & 0xFF);
  bytes[3] = static_cast<std::uint8_t>(bytes.size() >> 8);
  return Frame{.opcode = ro::proto::ZcMoonlightStoragePartitionDefs::kOpcode,
               .bytes = std::move(bytes)};
}

}  // namespace

TEST_CASE("Gestionnaire : les définitions arrivent triées par rang, avec le verdict",
          "[net][storage]") {
  World world;
  world.storage().SetCapacity(100);
  CHECK_FALSE(world.storage().partition_defs_known());
  REQUIRE(ApplyStoragePartitionDefsFrame(
              DefsFrame(0, {Def{.id = 3, .order = 1, .size = 20, .name = "Cartes"},
                            Def{.id = 1, .order = 0, .size = 30, .icon = 501, .name = "Potions"}}),
              world) == FrameOutcome::kApplied);
  REQUIRE(world.storage().partition_defs_known());
  REQUIRE(world.storage().partition_defs().size() == 2);
  CHECK(world.storage().partition_defs()[0].id == 1);
  CHECK(world.storage().partition_defs()[0].name == "Potions");
  CHECK(world.storage().partition_defs()[0].icon_item_id == 501);
  CHECK(world.storage().partition_defs()[1].id == 3);
  // Le raw prend le reste : 100 - 30 - 20.
  CHECK(world.storage().PartitionCapacity(0) == 50);
  CHECK(world.storage().PartitionCapacity(3) == 20);
  CHECK(world.storage().PartitionCapacity(7) == 0);

  // Un refus : le compteur de réponses avance, le verdict se lit.
  const std::uint32_t answers = world.storage().partition_answers();
  REQUIRE(ApplyStoragePartitionDefsFrame(DefsFrame(3, {}), world) == FrameOutcome::kApplied);
  CHECK(world.storage().partition_answers() == answers + 1);
  CHECK(world.storage().partition_result() == 3);
  CHECK(world.storage().partition_defs().empty());
}

TEST_CASE("Gestionnaire : une opération part avec son nom coupé à 23 octets", "[net][storage]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);

  REQUIRE(RequestStoragePartitionEdit(
              link, StoragePartitionEdit{.op = StoragePartitionOp::kCreate,
                                         .size = 0x0123,
                                         .icon_item_id = 0x01020304,
                                         .name = "Un nom bien trop long pour tenir"})
              .has_value());
  const std::vector<std::uint8_t> edit =
      server.Receive(ro::proto::CzMoonlightStoragePartitionEdit::kWireSize);
  REQUIRE(edit.size() == 37);
  CHECK(ReadU16(edit, 0) == 0x0f76);
  CHECK(ReadU16(edit, 2) == 37);
  CHECK(edit[4] == 1);  // créer
  CHECK(ReadU16(edit, 7) == 0x0123);
  CHECK((edit[9] | (edit[10] << 8) | (edit[11] << 16) | (edit[12] << 24)) == 0x01020304);
  // Le nom : 23 octets au plus, puis un zéro.
  CHECK(edit[13 + 23] == 0);
  CHECK(std::string(reinterpret_cast<const char*>(&edit[13]), 23) == "Un nom bien trop long p");
}

TEST_CASE("Favoris par pile : la trame du serveur pose l'étoile d'une case", "[net][storage]") {
  World world;
  Stock(world, 4);
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, ro::proto::ZcMoonlightStorageFavorite::kOpcode);
  PutU16(bytes, 7);
  PutU16(bytes, 4);
  bytes.push_back(1);
  const Frame on{.opcode = ro::proto::ZcMoonlightStorageFavorite::kOpcode, .bytes = bytes};
  REQUIRE(ApplyStorageFavoriteFrame(on, world) == FrameOutcome::kApplied);
  CHECK(world.storage().Find(4)->favorite);
  bytes[6] = 0;
  const Frame off{.opcode = ro::proto::ZcMoonlightStorageFavorite::kOpcode, .bytes = bytes};
  REQUIRE(ApplyStorageFavoriteFrame(off, world) == FrameOutcome::kApplied);
  CHECK_FALSE(world.storage().Find(4)->favorite);
}

TEST_CASE("Favoris par pile : la bascule et la reprise", "[net][storage]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);

  REQUIRE(RequestStorageFavorite(link, 0x0203, true).has_value());
  const std::vector<std::uint8_t> toggle =
      server.Receive(ro::proto::CzMoonlightStorageFavorite::kWireSize);
  REQUIRE(toggle.size() == 7);
  CHECK(ReadU16(toggle, 0) == 0x0f77);
  CHECK(ReadU16(toggle, 2) == 7);
  CHECK(ReadU16(toggle, 4) == 0x0203);
  CHECK(toggle[6] == 1);

  const std::vector<std::uint32_t> ids{501, 0x00012345};
  REQUIRE(RequestStorageFavoriteImport(link, ids).has_value());
  const std::vector<std::uint8_t> import = server.Receive(6 + 8);
  REQUIRE(import.size() == 14);
  CHECK(ReadU16(import, 0) == 0x0f79);
  CHECK(ReadU16(import, 2) == 14);  // la longueur, que le serveur lit
  CHECK(ReadU16(import, 4) == 2);
  CHECK(ReadU16(import, 6) == 501);
  CHECK(ReadU16(import, 10) == 0x2345);
  CHECK(ReadU16(import, 12) == 0x0001);
}

// ── R5 ──────────────────────────────────────────────────────────────────────

TEST_CASE("R5 : un dépôt sur une pile favorite garde son étoile et sa partition",
          "[net][storage]") {
  World world;
  world.storage().BeginFill("Storage");
  InventoryItem pile;
  pile.client_slot = 4;
  pile.item_id = 501;
  pile.amount = 10;
  pile.favorite = true;
  world.storage().Put(pile);
  world.storage().EndFill();
  REQUIRE(world.storage().SetPartition(4, 2));

  // Le dépôt (0x0B44) annonce un AJOUT, sans favori ni partition.
  ro::proto::ZcAddItemToStore added;
  added.index = 4;
  added.amount = 5;
  added.itemId = 501;
  REQUIRE(ro::net::ApplyInventoryFrame(ro::test_support::FrameOf(ro::proto::Encode(added)), world,
                                       0) == FrameOutcome::kApplied);
  const InventoryItem* const after = world.storage().Find(4);
  REQUIRE(after != nullptr);
  CHECK(after->amount == 15);
  CHECK(after->favorite);
  CHECK(after->partition == 2);
}

TEST_CASE("R5 : le coffre de guilde ignore les marques et les favoris du coffre de compte",
          "[net][storage]") {
  World world;
  world.storage().BeginFill("Guild Storage");
  Stock(world, 3);
  world.storage().EndFill();
  CHECK(ApplyStoragePartitionsFrame(MarksFrame(0, 0, {Mark{.slot = 3, .partition = 5}}), world) ==
        FrameOutcome::kIgnored);
  CHECK(world.storage().Find(3)->partition == 0);

  std::vector<std::uint8_t> bytes;
  PutU16(bytes, ro::proto::ZcMoonlightStorageFavorite::kOpcode);
  PutU16(bytes, 7);
  PutU16(bytes, 3);
  bytes.push_back(1);
  const Frame on{.opcode = ro::proto::ZcMoonlightStorageFavorite::kOpcode, .bytes = bytes};
  CHECK(ApplyStorageFavoriteFrame(on, world) == FrameOutcome::kIgnored);
  CHECK_FALSE(world.storage().Find(3)->favorite);
}

TEST_CASE("R5 : le vrac, un numéro hors plage ou en double ne font pas de partition",
          "[net][storage]") {
  World world;
  world.session().storage_partition_max = 10;
  REQUIRE(ApplyStoragePartitionDefsFrame(
              DefsFrame(0, {Def{.id = 0, .size = 5}, Def{.id = 2, .order = 0, .size = 6},
                            Def{.id = 2, .order = 1, .size = 7}, Def{.id = 11, .size = 8}}),
              world) == FrameOutcome::kApplied);
  REQUIRE(world.storage().partition_defs().size() == 1);
  CHECK(world.storage().partition_defs()[0].id == 2);
  CHECK(world.storage().partition_defs()[0].size == 6);
}

TEST_CASE("R5 : la partition affichée qui disparaît ramène au vrac", "[net][storage]") {
  World world;
  REQUIRE(ApplyStoragePartitionDefsFrame(DefsFrame(0, {Def{.id = 3, .size = 5}}), world) ==
          FrameOutcome::kApplied);
  world.storage().SetActivePartition(3);
  REQUIRE(ApplyStoragePartitionDefsFrame(DefsFrame(0, {}), world) == FrameOutcome::kApplied);
  CHECK(world.storage().active_partition() == 0);
}
