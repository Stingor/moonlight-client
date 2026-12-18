#include "ro/audio/sound_tap.h"

#include <algorithm>
#include <utility>

namespace ro::audio {

void SoundTap::SetFormat(int channels, int rate_hz) noexcept {
  channels_.store(channels);
  rate_hz_.store(rate_hz);
}

void SoundTap::Begin(int held_seconds) {
  const auto frames = static_cast<std::size_t>(std::max(0, rate_hz_.load())) *
                      static_cast<std::size_t>(std::max(0, held_seconds));
  const std::scoped_lock held(lock_);
  capacity_ = frames * static_cast<std::size_t>(std::max(1, channels_.load()));
  held_.clear();
  held_.reserve(capacity_);
  dropped_ = 0;
  listening_.store(true);
}

void SoundTap::Feed(std::span<const float> pcm, int channels, int rate_hz) noexcept {
  if (!listening_.load(std::memory_order_relaxed)) {
    return;
  }
  // ⚠ UN ESSAI ET NON UNE ATTENTE : le relevé tient la prise un instant, et ce
  // bloc-là se perd plutôt que de retarder le son.
  std::unique_lock held(lock_, std::try_to_lock);
  if (!held.owns_lock() || channels != channels_.load() || rate_hz != rate_hz_.load() ||
      held_.size() + pcm.size() > capacity_) {
    dropped_ += pcm.size();
    return;
  }
  held_.insert(held_.end(), pcm.begin(), pcm.end());
}

HeardSound SoundTap::Drain() {
  HeardSound heard;
  heard.channels = channels_.load();
  heard.rate_hz = rate_hz_.load();
  // Le tampon neuf est réservé HORS du verrou : le fil audio n'attend pas une
  // allocation.
  std::vector<float> fresh;
  fresh.reserve(capacity_);
  const std::scoped_lock held(lock_);
  heard.samples = std::exchange(held_, std::move(fresh));
  heard.dropped = std::exchange(dropped_, 0);
  return heard;
}

}  // namespace ro::audio
