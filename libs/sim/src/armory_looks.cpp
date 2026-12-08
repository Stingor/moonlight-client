// La collection de looks. Voir l'en-tête pour ce qui la change.

#include "ro/sim/armory_looks.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace ro::sim {

bool ArmoryLookPlaceKnown(std::uint32_t value) noexcept {
  return std::ranges::any_of(kArmoryLookPlaces, [value](ArmoryLookPlace place) {
    return static_cast<std::uint32_t>(place) == value;
  });
}

bool ArmoryLookFits(const ArmoryLook& look, ArmoryLookPlace place) noexcept {
  if (look.sprite == 0) {
    return false;
  }
  switch (place) {
    case ArmoryLookPlace::kGarment:
      return look.garment;
    case ArmoryLookPlace::kTop:
      return !look.garment && look.at_top;
    case ArmoryLookPlace::kMid:
      return !look.garment && look.at_mid;
    case ArmoryLookPlace::kLow:
      return !look.garment && look.at_low;
  }
  return false;
}

void ArmoryLooks::Break() {
  looks_.clear();
  worn_.clear();
  worn_known_ = false;
  receiving_ = false;
  complete_ = false;
  broken_ = true;
  ++revision_;
}

void ArmoryLooks::ReceiveChunk(const ArmoryLookChunk& chunk) {
  if (chunk.first == 0) {
    looks_.clear();
    looks_.reserve(chunk.total);
    // L'état porté suit sa liste : la demande neuve le renvoie.
    worn_.clear();
    worn_known_ = false;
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

void ArmoryLooks::ReceiveWorn(std::vector<ArmoryWornPlace> worn) {
  if (!receiving_ && !complete_) {
    return;
  }
  std::ranges::sort(worn, {}, &ArmoryWornPlace::place);
  worn_ = std::move(worn);
  worn_known_ = true;
  ++revision_;
}

const ArmoryWornPlace* ArmoryLooks::WornAt(ArmoryLookPlace place) const {
  const auto at = std::ranges::find(worn_, place, &ArmoryWornPlace::place);
  return at != worn_.end() ? &*at : nullptr;
}

void ArmoryLooks::Forget() {
  looks_.clear();
  worn_.clear();
  worn_known_ = false;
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
