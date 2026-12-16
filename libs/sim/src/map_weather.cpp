#include "ro/sim/map_weather.h"

#include <algorithm>

namespace ro::sim {

std::optional<std::uint32_t> RainSince(const World& world) {
  const Actor* player = world.player();
  if (player == nullptr) {
    return std::nullopt;
  }
  const auto rain = std::ranges::find(player->effects, kRainWeatherEffect, &PlayedEffect::id);
  return rain != player->effects.end() ? std::optional(rain->since_ms) : std::nullopt;
}

}  // namespace ro::sim
