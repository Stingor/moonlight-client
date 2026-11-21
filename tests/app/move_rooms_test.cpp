// LA PLACE QUI RESTE DANS CHAQUE DESTINATION : ce qu'un dépôt ou un retrait
// propose au plus, sous la plus grande pile du serveur.

#include "items/move_rooms.h"

#include <array>
#include <cstdint>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/inventory.h"
#include "ro/sim/world.h"
#include "ro/ui/inventory_window.h"

using ro::sim::InventoryItem;

namespace {

constexpr std::int32_t kMoonlightItemAmountMax = 99'999;
constexpr std::uint32_t kRedPotion = 501;

[[nodiscard]] InventoryItem Stack(std::uint16_t slot, std::uint32_t item_id, std::int32_t amount) {
  InventoryItem item;
  item.client_slot = slot;
  item.item_id = item_id;
  item.amount = amount;
  item.identified = true;
  return item;
}

}  // namespace

TEST_CASE("Place : la première pile du même objet borne ce qui y entre", "[app][rooms]") {
  ro::sim::Inventory bag;
  bag.Put(Stack(2, kRedPotion, 90'000));
  CHECK(moonclient::StackRoomIn(bag, Stack(9, kRedPotion, 1), kMoonlightItemAmountMax) == 9'999);
  // Un autre objet n'a pas de pile : la place entière.
  CHECK(moonclient::StackRoomIn(bag, Stack(9, 502, 1), kMoonlightItemAmountMax) ==
        kMoonlightItemAmountMax);
  // Un affinage différent ne s'empile pas avec elle.
  InventoryItem refined = Stack(9, kRedPotion, 1);
  refined.refine_level = 4;
  CHECK(moonclient::StackRoomIn(bag, refined, kMoonlightItemAmountMax) == kMoonlightItemAmountMax);
}

TEST_CASE("Place : un retrait du coffre se borne à la place du sac", "[app][rooms]") {
  ro::sim::World world;
  world.session().item_amount_max = kMoonlightItemAmountMax;
  world.inventory().Put(Stack(2, kRedPotion, 90'000));
  world.storage().Put(Stack(1, kRedPotion, 50'000));

  std::array<ro::ui::InventoryCellView, 1> cells{};
  cells[0].client_slot = 1;
  cells[0].amount = 50'000;
  moonclient::NoteMoveRooms(cells, world.storage(), world);
  CHECK(cells[0].room_in_bag == 9'999);
  CHECK(cells[0].room_in_cart == kMoonlightItemAmountMax);
  // Le coffre ne se borne pas lui-même.
  CHECK_FALSE(cells[0].room_in_storage.has_value());
}

TEST_CASE("Place : une pile qui diffère en ce que le serveur compare est une case neuve",
          "[app][rooms]") {
  ro::sim::Inventory bag;
  bag.Put(Stack(2, kRedPotion, 90'000));
  InventoryItem unidentified = Stack(9, kRedPotion, 1);
  unidentified.identified = false;
  CHECK(moonclient::StackRoomIn(bag, unidentified, kMoonlightItemAmountMax) ==
        kMoonlightItemAmountMax);
  InventoryItem optioned = Stack(9, kRedPotion, 1);
  optioned.options[0] = ro::sim::ItemOption{.id = 1, .value = 5, .param = 0};
  CHECK(moonclient::StackRoomIn(bag, optioned, kMoonlightItemAmountMax) == kMoonlightItemAmountMax);
  InventoryItem rented = Stack(9, kRedPotion, 1);
  rented.rental_until_unix_s = 1'800'000'000;
  CHECK(moonclient::StackRoomIn(bag, rented, kMoonlightItemAmountMax) == kMoonlightItemAmountMax);
  // Pleine : plus aucune place.
  bag.Put(Stack(3, 502, kMoonlightItemAmountMax));
  CHECK(moonclient::StackRoomIn(bag, Stack(9, 502, 1), kMoonlightItemAmountMax) == 0);
}
