// La collection de looks. Voir l'en-tête pour ce qui la change.

#include "ro/sim/armory_looks.h"

#include <algorithm>
#include <cstddef>

namespace ro::sim {

void ArmoryLooks::Break() {
  looks_.clear();
  receiving_ = false;
  complete_ = false;
  broken_ = true;
  ++revision_;
}

void ArmoryLooks::ReceiveChunk(const ArmoryLookChunk& chunk) {
  if (chunk.first == 0) {
    looks_.clear();
    looks_.reserve(chunk.total);
    total_ = chunk.total;
    receiving_ = true;
    complete_ = false;
    broken_ = false;
  } else if (!receiving_ || chunk.first != looks_.size() || chunk.total != total_) {
    Break();
    return;
  }
  const std::size_t reached = std::size_t{chunk.first} + chunk.looks.size();
  if (reached > std::size_t{chunk.total}) {
    Break();
    return;
  }
  for (const ArmoryLook& look : chunk.looks) {
    if (!looks_.empty() && look.item_id <= looks_.back().item_id) {
      Break();
      return;
    }
    looks_.push_back(look);
  }
  acquired_ = chunk.acquired;
  if (reached == std::size_t{chunk.total}) {
    receiving_ = false;
    complete_ = true;
  }
  ++revision_;
}

void ArmoryLooks::ReceiveOpened(const ArmoryLooksOpened& opened) {
  if (!receiving_ && !complete_) {
    return;
  }
  for (const std::uint32_t item_id : opened.item_ids) {
    const auto at = std::ranges::lower_bound(looks_, item_id, {}, &ArmoryLook::item_id);
    if (at != looks_.end() && at->item_id == item_id) {
      at->acquired = true;
    }
  }
  acquired_ = opened.acquired;
  ++revision_;
}

void ArmoryLooks::ReceiveVerdict(bool done) {
  if (done && receiving_) {
    Break();
  }
}

void ArmoryLooks::Forget() {
  looks_.clear();
  total_ = 0;
  acquired_ = 0;
  receiving_ = false;
  complete_ = false;
  broken_ = false;
  ++revision_;
}

const ArmoryLook* ArmoryLooks::Find(std::uint32_t item_id) const {
  const auto at = std::ranges::lower_bound(looks_, item_id, {}, &ArmoryLook::item_id);
  return at != looks_.end() && at->item_id == item_id ? &*at : nullptr;
}

}  // namespace ro::sim
