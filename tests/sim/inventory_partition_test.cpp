// LES PARTITIONS DU COFFRE dans le contenant : une marque par case, et la
// partition affichée.
//
// 🔴 CE BANC TIENT : la partition affichée SURVIT à une liste neuve (le serveur
// la garde d'une ouverture à l'autre), une case réécrite par un dépôt retombe à
// zéro (le serveur redit sa marque juste derrière), et une marque sur une case
// vide ne crée rien.

#include <cstdint>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/inventory.h"

using ro::sim::Inventory;
using ro::sim::InventoryItem;

namespace {

[[nodiscard]] InventoryItem Stack(std::uint16_t slot, std::int32_t amount) {
  InventoryItem item;
  item.client_slot = slot;
  item.item_id = 501;
  item.amount = amount;
  return item;
}

}  // namespace

TEST_CASE("Partitions : une marque par case, et seulement sur une case qui existe",
          "[sim][coffre]") {
  Inventory storage;
  storage.Put(Stack(1, 10));
  storage.Put(Stack(2, 20));

  const std::uint32_t before = storage.revision();
  CHECK(storage.SetPartition(1, 4));
  CHECK(storage.Find(1)->partition == 4);
  CHECK(storage.Find(2)->partition == 0);
  CHECK(storage.revision() != before);

  // ⚠ UNE CASE VIDE NE SE MARQUE PAS : rien n'est créé.
  CHECK_FALSE(storage.SetPartition(9, 4));
  CHECK(storage.Find(9) == nullptr);

  storage.ClearPartitions();
  CHECK(storage.Find(1)->partition == 0);
}

TEST_CASE("Partitions : la partition affichée survit à une liste neuve", "[sim][coffre]") {
  Inventory storage;
  storage.SetActivePartition(3);
  storage.BeginFill("Storage");
  storage.Put(Stack(1, 10));
  storage.EndFill();
  CHECK(storage.active_partition() == 3);
}

TEST_CASE("Partitions : un dépôt qui réécrit la case la remet à zéro", "[sim][coffre]") {
  Inventory storage;
  storage.Put(Stack(1, 10));
  REQUIRE(storage.SetPartition(1, 5));
  // Le dépôt réécrit la case (pile plus grosse) : la marque repart de zéro,
  // et le serveur la redit juste derrière.
  storage.Put(Stack(1, 15));
  CHECK(storage.Find(1)->amount == 15);
  CHECK(storage.Find(1)->partition == 0);
}

TEST_CASE("Gestionnaire : le remplissage d'une partition et la capacité du raw", "[sim][coffre]") {
  Inventory storage;
  storage.SetCapacity(10);
  storage.Put(Stack(1, 5));
  storage.Put(Stack(2, 5));
  storage.Put(Stack(3, 5));
  REQUIRE(storage.SetPartition(2, 4));
  storage.SetPartitionDefs({ro::sim::StoragePartitionDef{.id = 4, .size = 6}}, 0);
  CHECK(storage.PartitionUsed(0) == 2);
  CHECK(storage.PartitionUsed(4) == 1);
  CHECK(storage.PartitionCapacity(4) == 6);
  CHECK(storage.PartitionCapacity(0) == 4);
  // Des tailles au-delà du coffre ne rendent pas un raw négatif.
  storage.SetPartitionDefs({ro::sim::StoragePartitionDef{.id = 4, .size = 40}}, 0);
  CHECK(storage.PartitionCapacity(0) == 0);
}
