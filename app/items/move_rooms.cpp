// La place qui reste dans chaque destination. Voir l'en-tête.

#include "items/move_rooms.h"

#include <algorithm>
#include <cstddef>

namespace moonclient {

using ro::sim::InventoryItem;

namespace {

// LA MÊME PILE, pour le serveur (`compare_item`) : objet, identification,
// attribut, lien, échéance, raffinement, grade, cartes et options. Seul
// l'identifiant unique échappe au client ; deux piles ordinaires le portent nul.
[[nodiscard]] bool SameStack(const InventoryItem& a, const InventoryItem& b) noexcept {
  if (a.item_id != b.item_id || a.identified != b.identified || a.damaged != b.damaged ||
      a.bind_on_equip != b.bind_on_equip || a.rental_until_unix_s != b.rental_until_unix_s ||
      a.refine_level != b.refine_level || a.grade != b.grade || a.cards != b.cards) {
    return false;
  }
  for (std::size_t rank = 0; rank < a.options.size(); ++rank) {
    if (a.options[rank].id != b.options[rank].id ||
        a.options[rank].value != b.options[rank].value ||
        a.options[rank].param != b.options[rank].param) {
      return false;
    }
  }
  return true;
}

}  // namespace

int StackRoomIn(const ro::sim::Inventory& into, const ro::sim::InventoryItem& item,
                std::int32_t most) {
  for (const InventoryItem& held : into.items()) {
    if (SameStack(held, item)) {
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
