// La place qui reste dans chaque destination. Voir l'en-tête.

#include "items/move_rooms.h"

#include <algorithm>

namespace moonclient {

using ro::sim::InventoryItem;

int StackRoomIn(const ro::sim::Inventory& into, const ro::sim::InventoryItem& item,
                std::int32_t most) {
  for (const InventoryItem& held : into.items()) {
    if (held.item_id == item.item_id && held.refine_level == item.refine_level &&
        held.cards == item.cards) {
      return std::max(most - held.amount, 0);
    }
  }
  return most;
}

void NoteMoveRooms(std::span<ro::ui::InventoryCellView> cells, const ro::sim::Inventory& from,
                   const ro::sim::World& world) {
  const std::int32_t most = world.session().item_amount_max;
  for (ro::ui::InventoryCellView& cell : cells) {
    const InventoryItem* item = from.Find(cell.client_slot);
    if (item == nullptr) {
      continue;
    }
    if (&from != &world.inventory()) {
      cell.room_in_bag = StackRoomIn(world.inventory(), *item, most);
    }
    if (&from != &world.cart()) {
      cell.room_in_cart = StackRoomIn(world.cart(), *item, most);
    }
    if (&from != &world.storage()) {
      cell.room_in_storage = StackRoomIn(world.storage(), *item, most);
    }
  }
}

}  // namespace moonclient
