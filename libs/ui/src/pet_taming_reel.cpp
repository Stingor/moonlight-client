// Voir l'en-tête.

#include "ro/ui/pet_taming_reel.h"

#include <algorithm>

namespace ro::ui {
namespace {

// La bobine à pleine vitesse : une image par pas.
constexpr int kStartDelay = 1;
// Avant la réponse, la bobine peut ralentir presque sans fin.
constexpr int kOpenMostDelay = 10000;
// La réponse la fait tourner à ce pas, et ne la laisse plus ralentir au-delà.
constexpr int kSettledDelay = 7;
constexpr int kNoStopFrame = -1;

}  // namespace

void PetTamingReel::Open(std::uint32_t target_id) noexcept {
  // ⚠ UNE MACHINE DÉJÀ OUVERTE GARDE SA BOBINE : seule la cible change.
  if (!open_) {
    open_ = true;
    delay_ = kStartDelay;
    action_ = kTamingIdleAction;
    tick_ = 0;
    stop_frame_ = kNoStopFrame;
    most_delay_ = kOpenMostDelay;
    stopped_since_ms_.reset();
    pulled_ = false;
  }
  target_id_ = target_id;
}

bool PetTamingReel::Pull() noexcept {
  if (!open_ || pulled_) {
    return false;
  }
  action_ = kTamingPulledAction;
  stop_frame_ = static_cast<int>(kTamingSuccessFrame);
  pulled_ = true;
  return true;
}

void PetTamingReel::Settle(bool caught) noexcept {
  if (!open_) {
    return;
  }
  stop_frame_ = static_cast<int>(caught ? kTamingSuccessFrame : kTamingFailureFrame);
  delay_ = kSettledDelay;
  most_delay_ = kSettledDelay;
}

std::optional<TamingReelShown> PetTamingReel::Step(std::uint32_t now_ms,
                                                   std::span<const std::size_t> frame_counts) {
  if (!open_) {
    return std::nullopt;
  }
  const int shown = tick_ / delay_;
  const bool resting = stop_frame_ == shown && delay_ <= most_delay_;
  // LA FERMETURE D'ABORD : l'arrêt se date au premier pas où la bobine tient son
  // image, et la machine se ferme deux secondes plus tard.
  if (!stopped_since_ms_.has_value()) {
    if (resting) {
      stopped_since_ms_ = now_ms;
    }
  } else if (resting && now_ms - *stopped_since_ms_ >= kTamingLingerMs) {
    open_ = false;
    return std::nullopt;
  }
  // PUIS LE DESSIN. Une action vide compte une image ; une image au-delà de la
  // dernière montre la première.
  const std::size_t count =
      std::max<std::size_t>(action_ < frame_counts.size() ? frame_counts[action_] : 0, 1);
  const auto rank = static_cast<std::size_t>(shown);
  const TamingReelShown drawn{.action = action_, .frame = rank < count ? rank : 0};
  if (stop_frame_ != shown || delay_ > most_delay_) {
    ++tick_;
  }
  if (rank >= count) {
    tick_ = 0;
    if (stop_frame_ != kNoStopFrame) {
      ++delay_;
    }
  }
  return drawn;
}

}  // namespace ro::ui
