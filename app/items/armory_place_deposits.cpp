#include "items/armory_place_deposits.h"

#include <algorithm>
#include <utility>

namespace moonclient {

void ArmoryPlaceDeposits::Start(ArmoryPlaceDeposit deposit) {
  Drop(deposit.bag_slot);
  waiting_.push_back(std::move(deposit));
}

std::optional<ArmoryPlaceDue> ArmoryPlaceDeposits::Resolve(const ro::sim::ArmoryVerdict& verdict) {
  if (verdict.command != ro::sim::ArmoryCommand::kDeposit) {
    return std::nullopt;
  }
  const auto found = std::ranges::find_if(waiting_, [&verdict](const ArmoryPlaceDeposit& deposit) {
    return deposit.bag_slot == verdict.arg;
  });
  if (found == waiting_.end()) {
    return std::nullopt;
  }
  ArmoryPlaceDeposit deposit = std::move(*found);
  waiting_.erase(found);
  if (verdict.result != ro::sim::ArmoryResult::kOk || verdict.piece_no == 0) {
    return std::nullopt;
  }
  return ArmoryPlaceDue{.deposit = std::move(deposit), .piece_no = verdict.piece_no};
}

void ArmoryPlaceDeposits::Drop(std::uint16_t bag_slot) {
  std::erase_if(waiting_, [bag_slot](const ArmoryPlaceDeposit& deposit) {
    return deposit.bag_slot == bag_slot;
  });
}

}  // namespace moonclient
