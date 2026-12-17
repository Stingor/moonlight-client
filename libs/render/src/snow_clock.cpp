#include "ro/render/snow_clock.h"

#include <algorithm>

namespace ro::render {
namespace {

constexpr glm::vec3 kSnowLight{0.88F, 0.92F, 0.98F};

}  // namespace

void SnowClock::Advance(bool snowing, float rain, std::uint32_t now_ms) {
  const std::uint32_t before_ms = last_ms_.value_or(now_ms);
  last_ms_ = now_ms;
  if (now_ms <= before_ms) {
    return;
  }
  const auto elapsed_ms = static_cast<float>(now_ms - before_ms);
  strength_ = snowing ? std::min(strength_ + elapsed_ms / kSnowRiseMs, 1.0F)
                      : std::max(strength_ - elapsed_ms / kSnowFallMs, 0.0F);
  const float melting = snowing ? 0.0F : 1.0F - strength_;
  const float change = strength_ * elapsed_ms / kSnowSettleMs -
                       (melting + rain * kRainMeltFactor) * elapsed_ms / kSnowMeltMs;
  cover_ = std::clamp(cover_ + change, 0.0F, 1.0F);
}

void SnowClock::SettleInSnow(std::uint32_t now_ms) {
  strength_ = 1.0F;
  cover_ = 1.0F;
  last_ms_ = now_ms;
}

glm::vec3 SnowSkyTint(float strength) {
  return glm::mix(glm::vec3(1.0F), kSnowLight, std::clamp(strength, 0.0F, 1.0F));
}

}  // namespace ro::render
