#include "capture/stereo_sound.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace moonclient {
namespace {

// Le centre, réparti sur les deux voies sans monter le volume.
constexpr float kCenterShare = 0.70710678F;
// Le centre se trouve en troisième voie à partir de six voies (5.1 et 7.1) ;
// en deçà, la troisième est le caisson ou l'arrière.
constexpr int kLeastChannelsWithCenter = 6;
constexpr int kCenterChannel = 2;

}  // namespace

StereoSound::StereoSound(int from_rate_hz, int to_rate_hz) noexcept
    : same_rate_(from_rate_hz == to_rate_hz || from_rate_hz <= 0 || to_rate_hz <= 0),
      step_(same_rate_ ? 1.0
                       : static_cast<double>(from_rate_hz) / static_cast<double>(to_rate_hz)) {}

StereoSound::Frame StereoSound::FrontOf(const float* frame, int channels) noexcept {
  if (channels == 1) {
    return Frame{.left = frame[0], .right = frame[0]};
  }
  Frame front{.left = frame[0], .right = frame[1]};
  if (channels >= kLeastChannelsWithCenter) {
    front.left += frame[kCenterChannel] * kCenterShare;
    front.right += frame[kCenterChannel] * kCenterShare;
  }
  return front;
}

void StereoSound::Push(Frame frame, std::vector<std::int16_t>& out) {
  constexpr float kLoudest = std::numeric_limits<std::int16_t>::max();
  const auto quantized = [](float sample) {
    return static_cast<std::int16_t>(std::lround(std::clamp(sample, -1.0F, 1.0F) * kLoudest));
  };
  out.push_back(quantized(frame.left));
  out.push_back(quantized(frame.right));
}

void StereoSound::Convert(const ro::audio::HeardSound& heard, std::vector<std::int16_t>& out) {
  if (heard.channels <= 0) {
    return;
  }
  const auto channels = static_cast<std::size_t>(heard.channels);
  const std::size_t frames = heard.samples.size() / channels;
  const auto frame_at = [&](std::size_t index) {
    return FrontOf(heard.samples.data() + index * channels, heard.channels);
  };
  if (same_rate_) {
    for (std::size_t index = 0; index < frames; ++index) {
      Push(frame_at(index), out);
    }
    return;
  }
  // La suite lue est `previous_` (s'il existe), puis les trames neuves.
  const std::size_t offset = has_previous_ ? 1 : 0;
  const std::size_t length = frames + offset;
  const auto source = [&](std::size_t index) {
    return index < offset ? previous_ : frame_at(index - offset);
  };
  while (length > 0 && position_ + 1.0 < static_cast<double>(length)) {
    const auto below = static_cast<std::size_t>(position_);
    const auto share = static_cast<float>(position_ - static_cast<double>(below));
    const Frame from = source(below);
    const Frame to = source(below + 1);
    Push(Frame{.left = from.left + (to.left - from.left) * share,
               .right = from.right + (to.right - from.right) * share},
         out);
    position_ += step_;
  }
  if (length > 0) {
    position_ -= static_cast<double>(length - 1);
    previous_ = source(length - 1);
    has_previous_ = true;
  }
}

}  // namespace moonclient
