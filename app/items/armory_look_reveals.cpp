#include "items/armory_look_reveals.h"

#include <algorithm>

namespace moonclient {

void ArmoryLookReveals::Receive(const ro::sim::ArmoryLookNews& news,
                                std::span<const std::string> names,
                                std::span<const std::uint32_t> stored_looks, std::uint32_t now_ms) {
  // LES RANGS : la trame dit le compte des acquis APRÈS elle ; ses looks neufs
  // en sont les derniers, dans son ordre.
  int rank = news.acquired - static_cast<int>(news.item_ids.size());
  for (std::size_t index = 0; index < news.item_ids.size(); ++index) {
    const std::uint32_t item_id = news.item_ids[index];
    ++rank;
    if (std::ranges::find(stored_looks, item_id) == stored_looks.end()) {
      continue;
    }
    if (std::ranges::find(revealed_, item_id, &ArmoryLookRevealed::item_id) != revealed_.end()) {
      continue;
    }
    ++revision_;
    // ⚠ UN LOOK COMPTÉ ne se reconnaît plus : le serveur n'annonce un look
    // neuf qu'une fois, et un doublon au-delà du plafond ne fait que gonfler
    // le compte.
    if (revealed_.size() >= kArmoryRevealHeld) {
      ++untold_;
      continue;
    }
    revealed_.push_back(
        ArmoryLookRevealed{.item_id = item_id,
                           .rank = rank,
                           .revealed_ms = now_ms,
                           .name = index < names.size() ? names[index] : std::string()});
  }
}

void ArmoryLookReveals::Close() noexcept {
  if (revealed_.empty() && untold_ == 0) {
    return;
  }
  revealed_.clear();
  untold_ = 0;
  ++revision_;
}

std::span<const ArmoryLookRevealed> ArmoryLookReveals::shown() const noexcept {
  return std::span<const ArmoryLookRevealed>(revealed_).first(
      std::min(revealed_.size(), kArmoryRevealShown));
}

int ArmoryLookReveals::more() const noexcept {
  return static_cast<int>(revealed_.size() - shown().size() + untold_);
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
