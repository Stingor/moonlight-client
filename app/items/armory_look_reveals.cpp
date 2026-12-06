#include "items/armory_look_reveals.h"

#include <algorithm>

namespace moonclient {

void ArmoryLookReveals::Receive(const ro::sim::ArmoryLookNews& news, std::uint32_t now_ms) {
  if (!news.by_storing()) {
    return;
  }
  // LES RANGS : la trame dit le compte des acquis APRÈS elle ; ses looks neufs
  // en sont les derniers, dans son ordre.
  int rank = news.acquired - static_cast<int>(news.item_ids.size());
  for (const std::uint32_t item_id : news.item_ids) {
    ++rank;
    if (std::ranges::find(revealed_, item_id, &ArmoryLookRevealed::item_id) != revealed_.end()) {
      continue;
    }
    revealed_.push_back(
        ArmoryLookRevealed{.item_id = item_id, .rank = rank, .revealed_ms = now_ms});
  }
}

std::span<const ArmoryLookRevealed> ArmoryLookReveals::shown() const noexcept {
  return std::span<const ArmoryLookRevealed>(revealed_).first(
      std::min(revealed_.size(), kArmoryRevealShown));
}

int ArmoryLookReveals::more() const noexcept {
  return static_cast<int>(revealed_.size() - shown().size());
}

float ArmoryLookReveals::ColourOf(const ArmoryLookRevealed& look, std::uint32_t now_ms) noexcept {
  // Compté sans débordement : une horloge qui reboucle reste juste.
  const auto elapsed_ms = static_cast<std::int32_t>(now_ms - look.revealed_ms);
  if (elapsed_ms <= 0) {
    return 0.0F;
  }
  return std::min(1.0F, static_cast<float>(elapsed_ms) / static_cast<float>(kArmoryRevealFadeMs));
}

}  // namespace moonclient
