#include "items/armory_wear_chain.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

#include "character/equip_slot_map.h"
#include "items/armory_piece_views.h"

namespace moonclient {

namespace {

// Un instant atteint, malgré le tour de `std::uint32_t` (près de 50 jours).
[[nodiscard]] bool Reached(std::uint32_t now_ms, std::uint32_t due_ms) noexcept {
  return static_cast<std::int32_t>(now_ms - due_ms) >= 0;
}

// SA LIGNE EST PARTIE : l'exemplaire identique, non porté, qu'aucune pièce sur
// moi ne tient. Aucun tant que le sac n'en a pas.
[[nodiscard]] const ro::sim::InventoryItem* Unclaimed(
    const ro::sim::InventoryItem& item, const ro::sim::Inventory& bag,
    std::span<const ro::sim::InventoryItem* const> in_bag) {
  for (const ro::sim::InventoryItem& candidate : bag.items()) {
    if (!candidate.equipped() && ArmorySameItem(candidate, item) &&
        std::ranges::find(in_bag, &candidate) == in_bag.end()) {
      return &candidate;
    }
  }
  return nullptr;
}

}  // namespace

void ArmoryWearChain::Start(std::uint32_t piece_no, const ro::sim::InventoryItem& item,
                            ArmoryWearAim aim) {
  Drop(piece_no);
  waiting_.push_back(Waiting{.piece_no = piece_no, .item = item, .aim = aim});
}

void ArmoryWearChain::Resolve(const ro::sim::ArmoryVerdict& verdict, std::uint32_t now_ms) {
  if (verdict.command != ro::sim::ArmoryCommand::kWithdraw) {
    return;
  }
  const auto found = std::ranges::find_if(waiting_, [&verdict](const Waiting& waiting) {
    return waiting.piece_no == verdict.arg && !waiting.withdrawn_ms.has_value();
  });
  if (found == waiting_.end()) {
    return;
  }
  // REFUSÉ, OU FAIT SANS RIEN SORTIR : il n'y a rien à porter. Le refus se dit
  // par le verdict lui-même, comme pour « Prendre ».
  if (verdict.result != ro::sim::ArmoryResult::kOk || verdict.count == 0) {
    waiting_.erase(found);
    return;
  }
  found->withdrawn_ms = now_ms;
}

void ArmoryWearChain::Drop(std::uint32_t piece_no) {
  std::erase_if(waiting_,
                [piece_no](const Waiting& waiting) { return waiting.piece_no == piece_no; });
}

std::optional<ArmoryWearDue> ArmoryWearChain::TakeDue(const ro::sim::Armory& armory,
                                                      const ro::sim::Inventory& bag,
                                                      std::uint32_t now_ms) {
  if (std::ranges::none_of(
          waiting_, [](const Waiting& waiting) { return waiting.withdrawn_ms.has_value(); })) {
    return std::nullopt;
  }
  const std::span<const ro::sim::ArmoryPiece> pieces = armory.pieces();
  const std::vector<const ro::sim::InventoryItem*> in_bag = ArmoryPiecesInBag(pieces, bag);
  std::optional<ArmoryWearDue> due;
  std::erase_if(waiting_, [&](const Waiting& waiting) {
    if (due.has_value() || !waiting.withdrawn_ms.has_value()) {
      return false;
    }
    // LE DÉLAI PRIME, même la pièce au sac : ce second temps ne se juge qu'à
    // l'image, et une interface cachée en saute ; l'équipement ne part pas
    // bien après le geste.
    if (Reached(now_ms, *waiting.withdrawn_ms + kArmoryWearArrivalMs)) {
      return true;
    }
    const auto piece = std::ranges::find(pieces, waiting.piece_no, &ro::sim::ArmoryPiece::piece_no);
    const ro::sim::InventoryItem* const held =
        piece != pieces.end() ? in_bag[static_cast<std::size_t>(piece - pieces.begin())]
                              : Unclaimed(waiting.item, bag, in_bag);
    if (held != nullptr) {
      // DÉJÀ PORTÉE — par un autre geste entre les deux temps —, il n'y a plus
      // rien à demander.
      if (!held->equipped()) {
        due = ArmoryWearDue{
            .bag_slot = held->client_slot,
            .wear_at = WearAimedAt(held->wearable_at, waiting.aim.alternate, waiting.aim.aimed_at)};
      }
      return true;
    }
    return false;
  });
  return due;
}

}  // namespace moonclient
