#include "ro/render/rain_clock.h"

#include <algorithm>

namespace ro::render {
namespace {

// Ce qu'une pleine averse laisse de la lumière du jour.
constexpr glm::vec3 kStormLight{0.74F, 0.79F, 0.86F};

}  // namespace

void RainClock::Advance(bool raining, std::uint32_t now_ms) {
  const std::uint32_t before_ms = last_ms_.value_or(now_ms);
  last_ms_ = now_ms;
  if (now_ms <= before_ms) {
    return;
  }
  const auto elapsed_ms = static_cast<float>(now_ms - before_ms);
  strength_ = raining ? std::min(strength_ + elapsed_ms / kRainRiseMs, 1.0F)
                      : std::max(strength_ - elapsed_ms / kRainFallMs, 0.0F);
  // Le sol ne sèche que sous un ciel qui ne verse plus rien.
  wetness_ = strength_ > 0.0F ? std::min(wetness_ + strength_ * elapsed_ms / kWettingMs, 1.0F)
                              : std::max(wetness_ - elapsed_ms / kDryingMs, 0.0F);
  puddles_ = strength_ > 0.0F
                 ? std::min(puddles_ + strength_ * wetness_ * elapsed_ms / kPuddleFillMs, 1.0F)
                 : std::max(puddles_ - elapsed_ms / kPuddleDryMs, 0.0F);
}

void RainClock::SettleInRain(std::uint32_t now_ms) {
  strength_ = 1.0F;
  wetness_ = 1.0F;
  puddles_ = 1.0F;
  last_ms_ = now_ms;
}

glm::vec3 RainSkyTint(float strength) {
  return glm::mix(glm::vec3(1.0F), kStormLight, std::clamp(strength, 0.0F, 1.0F));
}

}  // namespace ro::render
