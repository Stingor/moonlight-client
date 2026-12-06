#include "items/armory_place_deposits.h"

#include <algorithm>
#include <utility>

namespace moonclient {

void ArmoryPlaceDeposits::Start(ArmoryPlaceDeposit deposit) {
  Drop(deposit.bag_slot);
  DropPlace(deposit.set_no, deposit.layer, deposit.place);
  waiting_.push_back(std::move(deposit));
}

void ArmoryPlaceDeposits::DropPlace(std::uint16_t set_no, ro::ui::ArmoryLayer layer,
                                    std::uint8_t place) {
  std::erase_if(waiting_, [&](const ArmoryPlaceDeposit& deposit) {
    return deposit.set_no == set_no && deposit.layer == layer && deposit.place == place;
  });
}

void ArmoryPlaceDeposits::DropSet(std::uint16_t set_no) {
  std::erase_if(waiting_,
                [set_no](const ArmoryPlaceDeposit& deposit) { return deposit.set_no == set_no; });
}

void ArmoryPlaceDeposits::AppendAwaitedSets(std::vector<std::uint16_t>& into) const {
  for (const ArmoryPlaceDeposit& deposit : waiting_) {
    into.push_back(deposit.set_no);
  }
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
