// LES OBJETS IDENTIQUES DU COFFRE, EN UNE LIGNE : ce qui se fond, ce qui reste
// seul, et les cases qu'une ligne fondue désigne.

#include "items/storage_alike.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/inventory.h"
#include "ro/sim/npc_shop_cart.h"
#include "ro/ui/inventory_window.h"

using moonclient::AlikeRooms;
using moonclient::StorageAlikeGroups;
using ro::sim::InventoryItem;
using ro::ui::InventoryCellView;

namespace {

constexpr std::uint32_t kKnife = 1201;
constexpr std::uint32_t kRedPotion = 501;
constexpr std::uint8_t kItemTypeHealing = 0;

[[nodiscard]] InventoryItem Knife(std::uint16_t slot) {
  InventoryItem item;
  item.client_slot = slot;
  item.item_id = kKnife;
  item.type = ro::sim::kItemTypeWeapon;
  item.amount = 1;
  item.identified = true;
  return item;
}

[[nodiscard]] InventoryItem Potions(std::uint16_t slot, std::int32_t amount) {
  InventoryItem item;
  item.client_slot = slot;
  item.item_id = kRedPotion;
  item.type = kItemTypeHealing;
  item.amount = amount;
  item.identified = true;
  return item;
}

// Les cases que la vue aurait composées, une par objet, dans l'ordre du coffre.
[[nodiscard]] std::vector<InventoryCellView> CellsOf(const ro::sim::Inventory& storage) {
  std::vector<InventoryCellView> cells;
  for (const InventoryItem& item : storage.items()) {
    InventoryCellView cell;
    cell.client_slot = item.client_slot;
    cell.item_id = item.item_id;
    cell.amount = item.amount;
    cell.favorite = item.favorite;
    cells.push_back(cell);
  }
  return cells;
}

}  // namespace

TEST_CASE("Coffre groupé : les exemplaires identiques font une ligne", "[app][coffre]") {
  ro::sim::Inventory storage;
  storage.Put(Knife(5));
  storage.Put(Knife(2));
  storage.Put(Potions(3, 40));
  storage.Put(Knife(9));
  InventoryItem refined = Knife(7);
  refined.refine_level = 4;
  storage.Put(refined);

  std::vector<InventoryCellView> cells = CellsOf(storage);
  StorageAlikeGroups groups;
  groups.Fold(cells, storage, AlikeRooms{});

  // Les trois couteaux, la potion, le couteau raffiné.
  REQUIRE(cells.size() == 3);
  const auto knives = std::ranges::find(cells, kKnife, &InventoryCellView::item_id);
  REQUIRE(knives != cells.end());
  // La ligne prend la plus petite case et compte ses exemplaires.
  CHECK(knives->client_slot == 2);
  CHECK(knives->amount == 3);
  const std::vector<std::uint16_t> slots(groups.SlotsOf(2).begin(), groups.SlotsOf(2).end());
  CHECK(slots == std::vector<std::uint16_t>{2, 5, 9});
  // Ce qui reste seul ne regroupe rien.
  CHECK(groups.SlotsOf(7).empty());
  CHECK(groups.SlotsOf(3).empty());
  // Une case cachée sous la ligne ne se désigne pas seule.
  CHECK(groups.SlotsOf(5).empty());
}

TEST_CASE("Coffre groupé : une différence visible sépare les exemplaires", "[app][coffre]") {
  ro::sim::Inventory storage;
  storage.Put(Knife(1));
  InventoryItem favorite = Knife(2);
  favorite.favorite = true;
  storage.Put(favorite);
  InventoryItem elsewhere = Knife(3);
  elsewhere.partition = 2;
  storage.Put(elsewhere);
  InventoryItem optioned = Knife(4);
  optioned.options[0] = ro::sim::ItemOption{.id = 1, .value = 5, .param = 0};
  storage.Put(optioned);
  InventoryItem carded = Knife(5);
  carded.cards[0] = 4001;
  storage.Put(carded);

  std::vector<InventoryCellView> cells = CellsOf(storage);
  StorageAlikeGroups groups;
  groups.Fold(cells, storage, AlikeRooms{});
  CHECK(cells.size() == 5);
}

TEST_CASE("Coffre groupé : deux piles d'un objet qui s'empile restent deux", "[app][coffre]") {
  ro::sim::Inventory storage;
  storage.Put(Potions(1, 30'000));
  storage.Put(Potions(2, 30'000));

  std::vector<InventoryCellView> cells = CellsOf(storage);
  StorageAlikeGroups groups;
  groups.Fold(cells, storage, AlikeRooms{});
  CHECK(cells.size() == 2);
  CHECK(groups.SlotsOf(1).empty());
}

TEST_CASE("Coffre groupé : le retrait se borne aux cases libres", "[app][coffre]") {
  ro::sim::Inventory storage;
  for (std::uint16_t slot = 1; slot <= 4; ++slot) {
    storage.Put(Knife(slot));
  }
  std::vector<InventoryCellView> cells = CellsOf(storage);
  cells[0].room_in_bag = 99'999;
  StorageAlikeGroups groups;
  groups.Fold(cells, storage, AlikeRooms{.bag_free_cells = 2, .cart_free_cells = -1});
  REQUIRE(cells.size() == 1);
  CHECK(cells[0].room_in_bag == 2);
  // Capacité inconnue : rien ne borne.
  CHECK_FALSE(cells[0].room_in_cart.has_value());

  // Le réglage éteint : plus aucun groupe.
  groups.Clear();
  CHECK(groups.SlotsOf(1).empty());
}

TEST_CASE("Coffre groupé : la place libre d'un contenant", "[app][coffre]") {
  ro::sim::Inventory bag;
  CHECK(moonclient::FreeCellsOf(bag) == -1);
  bag.SetCapacity(3);
  bag.Put(Potions(2, 1));
  CHECK(moonclient::FreeCellsOf(bag) == 2);
}
