#include "items/armory_look_pieces.h"

#include <algorithm>
#include <map>
#include <unordered_map>
#include <utility>

#include "ro/sim/equip_location.h"

namespace moonclient {
namespace {

using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;

// La place d'une pièce, de la mieux à la moins bien placée.
[[nodiscard]] int PlaceRank(ArmoryPlace place) noexcept {
  switch (place) {
    case ArmoryPlace::kStored:
      return 0;
    case ArmoryPlace::kOnMe:
      return 1;
    case ArmoryPlace::kElsewhere:
      return 2;
  }
  return 2;
}

// Le genre d'un costume : une cape, ou une coiffe. Vide : pas un costume.
[[nodiscard]] std::optional<bool> CostumeGarment(const ArmoryPieceView& piece) noexcept {
  if (piece.costume_places == 0) {
    return std::nullopt;
  }
  return (piece.costume_places & (1U << ro::ui::kArmoryGarmentPlace)) != 0;
}

}  // namespace

std::vector<std::optional<std::size_t>> ArmoryLookPiecesOf(
    std::span<const ro::sim::ArmoryLook> looks, std::span<const ArmoryPieceView> pieces,
    const ArmoryItemSprite& sprite_of) {
  std::unordered_map<std::uint32_t, std::size_t> by_item;
  std::map<std::pair<bool, std::uint32_t>, std::size_t> by_sprite;
  for (std::size_t rank = 0; rank < looks.size(); ++rank) {
    const ro::sim::ArmoryLook& look = looks[rank];
    by_item.emplace(look.item_id, rank);
    if (look.sprite != 0) {
      by_sprite.emplace(std::pair(look.garment, std::uint32_t{look.sprite}), rank);
    }
  }

  std::vector<std::optional<std::size_t>> found(looks.size());
  for (std::size_t rank = 0; rank < pieces.size(); ++rank) {
    const ArmoryPieceView& piece = pieces[rank];
    const std::optional<bool> garment = CostumeGarment(piece);
    if (piece.lost || !garment.has_value()) {
      continue;
    }
    std::optional<std::size_t> look;
    if (const auto item = by_item.find(piece.item_id); item != by_item.end()) {
      look = item->second;
    } else if (const std::uint32_t sprite = sprite_of ? sprite_of(piece.item_id) : 0; sprite != 0) {
      if (const auto same = by_sprite.find(std::pair(*garment, sprite)); same != by_sprite.end()) {
        look = same->second;
      }
    }
    if (!look.has_value()) {
      continue;
    }
    std::optional<std::size_t>& best = found[*look];
    if (!best.has_value() || PlaceRank(piece.place) < PlaceRank(pieces[*best].place)) {
      best = rank;
    }
  }
  return found;
}

std::vector<std::uint32_t> ArmoryLooksStoredBy(const ro::sim::ArmoryLookNews& news,
                                               const ro::sim::ArmoryLooks& looks,
                                               const ArmoryItemSprite& sprite_of) {
  std::vector<std::uint32_t> stored_looks;
  for (const std::uint32_t item_id : news.item_ids) {
    const ro::sim::ArmoryLook* const look = looks.Find(item_id);
    const auto carries = [item_id, look, &sprite_of](const ro::sim::InventoryItem& item) {
      if (item.item_id == item_id) {
        return true;
      }
      if (look == nullptr || look->sprite == 0 || !sprite_of ||
          !ro::sim::IsCostumeLocation(item.wearable_at)) {
        return false;
      }
      const bool garment = (item.wearable_at & ro::sim::kEquipCostumeGarment) != 0;
      return garment == look->garment && sprite_of(item.item_id) == look->sprite;
    };
    if (std::ranges::any_of(news.stored, carries)) {
      stored_looks.push_back(item_id);
    }
  }
  return stored_looks;
}

}  // namespace moonclient
