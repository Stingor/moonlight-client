// Les objets identiques du coffre, en une ligne. Voir l'en-tête.

#include "items/storage_alike.h"

#include <algorithm>
#include <array>
#include <compare>
#include <map>
#include <optional>
#include <utility>

#include "ro/sim/npc_shop_cart.h"

namespace moonclient {

using ro::sim::InventoryItem;

namespace {

// Les trois champs d'une option aléatoire, à plat.
constexpr std::size_t kOptionFields = 3;

// CE QUI SÉPARE DEUX EXEMPLAIRES aux yeux du joueur. ⚠ L'IDENTIFIANT UNIQUE
// N'EN EST PAS : le client ne le reçoit pas, et c'est justement ce qu'on fond.
struct AlikeKey {
  std::uint32_t item_id = 0;
  bool identified = false;
  bool damaged = false;
  std::uint16_t bind_on_equip = 0;
  std::int32_t rental_until_unix_s = 0;
  std::uint8_t refine_level = 0;
  std::uint8_t grade = 0;
  std::array<std::uint32_t, ro::sim::kItemCardSlots> cards = {};
  std::array<std::int32_t, ro::sim::kItemOptionSlots * kOptionFields> options = {};
  bool favorite = false;
  std::uint8_t partition = 0;

  auto operator<=>(const AlikeKey&) const = default;
};

[[nodiscard]] AlikeKey KeyOf(const InventoryItem& item, bool favorite) {
  AlikeKey key{.item_id = item.item_id,
               .identified = item.identified,
               .damaged = item.damaged,
               .bind_on_equip = item.bind_on_equip,
               .rental_until_unix_s = item.rental_until_unix_s,
               .refine_level = item.refine_level,
               .grade = item.grade,
               .cards = item.cards,
               .favorite = favorite,
               .partition = item.partition};
  for (std::size_t rank = 0; rank < item.options.size(); ++rank) {
    key.options[rank * kOptionFields] = item.options[rank].id;
    key.options[rank * kOptionFields + 1] = item.options[rank].value;
    key.options[rank * kOptionFields + 2] = item.options[rank].param;
  }
  return key;
}

// La place d'une ligne regroupée : celle de la case, bornée aux cases libres.
void BoundRoom(std::optional<int>& room, int free_cells) {
  if (free_cells < 0) {
    return;
  }
  room = room.has_value() ? std::min(*room, free_cells) : free_cells;
}

}  // namespace

int FreeCellsOf(const ro::sim::Inventory& holder) noexcept {
  if (holder.capacity() <= 0) {
    return -1;
  }
  // ⚠ LES CASES DU SAC ORDINAIRE : sa capacité ne compte pas le sac de quête.
  return std::max(holder.capacity() - static_cast<int>(holder.ordinary_size()), 0);
}

void StorageAlikeGroups::Fold(std::vector<ro::ui::InventoryCellView>& cells,
                              const ro::sim::Inventory& storage, AlikeRooms rooms) {
  groups_.clear();
  std::vector<ro::ui::InventoryCellView> kept;
  kept.reserve(cells.size());
  // Les cases de chaque ligne gardée, au même rang ; vide pour une ligne seule.
  std::vector<std::vector<std::uint16_t>> kept_slots;
  kept_slots.reserve(cells.size());
  std::map<AlikeKey, std::size_t> row_of;
  for (const ro::ui::InventoryCellView& cell : cells) {
    const InventoryItem* const item = storage.Find(cell.client_slot);
    if (item == nullptr || ro::sim::ItemTypeStacks(item->type)) {
      kept.push_back(cell);
      kept_slots.emplace_back();
      continue;
    }
    const auto [row, fresh] = row_of.try_emplace(KeyOf(*item, cell.favorite), kept.size());
    if (fresh) {
      kept.push_back(cell);
      kept_slots.push_back({cell.client_slot});
      continue;
    }
    kept_slots[row->second].push_back(cell.client_slot);
  }
  for (std::size_t rank = 0; rank < kept.size(); ++rank) {
    std::vector<std::uint16_t>& slots = kept_slots[rank];
    if (slots.size() <= 1) {
      continue;
    }
    std::ranges::sort(slots);
    ro::ui::InventoryCellView& row = kept[rank];
    row.client_slot = slots.front();
    row.amount = static_cast<int>(slots.size());
    BoundRoom(row.room_in_bag, rooms.bag_free_cells);
    BoundRoom(row.room_in_cart, rooms.cart_free_cells);
    groups_.push_back(Group{.shown_slot = slots.front(), .slots = std::move(slots)});
  }
  std::ranges::sort(groups_, {}, &Group::shown_slot);
  cells = std::move(kept);
}

void StorageAlikeGroups::Clear() noexcept { groups_.clear(); }

std::span<const std::uint16_t> StorageAlikeGroups::SlotsOf(std::uint16_t shown_slot) const {
  const auto place = std::ranges::lower_bound(groups_, shown_slot, {}, &Group::shown_slot);
  if (place == groups_.end() || place->shown_slot != shown_slot) {
    return {};
  }
  return place->slots;
}

}  // namespace moonclient
