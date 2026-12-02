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

int StorageRoomIn(const ro::sim::Inventory& storage, const ro::sim::InventoryItem& item,
                  std::int32_t most, int partition) {
  // Une case libre reçoit une pile neuve, entière. 🔴 SI SA PARTITION A LA PLACE
  // (R5) : le serveur refuse une case neuve dans une partition pleine, même
  // quand le coffre ne l'est pas.
  const bool free_cell =
      storage.capacity() > 0 && storage.size() < static_cast<std::size_t>(storage.capacity());
  const bool partition_room = partition < 0 || !storage.partition_defs_known() ||
                              storage.PartitionUsed(static_cast<std::uint8_t>(partition)) <
                                  storage.PartitionCapacity(static_cast<std::uint8_t>(partition));
  if (free_cell && partition_room) {
    return most;
  }
  int room = 0;
  for (const InventoryItem& held : storage.items()) {
    // ⚠ LE SERVEUR N'EMPILE QUE DANS LA PARTITION AFFICHÉE : une pile rangée
    // ailleurs n'offre aucune place à ce dépôt.
    if (partition >= 0 && held.partition != partition) {
      continue;
    }
    if (SameStack(held, item)) {
      room = std::max(room, most - held.amount);
    }
  }
  return room;
}

bool IsGuildStorage(const ro::sim::Inventory& storage) noexcept {
  return storage.name() == kGuildStorageName;
}

void NoteMoveRooms(std::span<ro::ui::InventoryCellView> cells, const ro::sim::Inventory& from,
                   const ro::sim::World& world) {
  const std::int32_t most = world.session().item_amount_max;
  const std::int32_t storage_most =
      IsGuildStorage(world.storage()) ? most : world.session().StorageAmountMax();
  // La partition où ira le dépôt, quand le serveur en sert ; -1 sinon. ⚠ PAS
  // QUAND IL ANNONCE ENCORE PLUSIEURS COFFRES : un coffre alternatif reçoit tout
  // en partition 0, et le filtre se tromperait (R5).
  const int partition =
      world.session().storage_partition_max > 0 && world.storage_shelves().size() <= 1
          ? static_cast<int>(world.storage().active_partition())
          : -1;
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
      // Le coffre de guilde garde le comportement d'origine : la première pile
      // du même objet, et rien d'autre.
      cell.room_in_storage = IsGuildStorage(world.storage())
                                 ? StackRoomIn(world.storage(), *item, most)
                                 : StorageRoomIn(world.storage(), *item, storage_most, partition);
    }
  }
}

}  // namespace moonclient
