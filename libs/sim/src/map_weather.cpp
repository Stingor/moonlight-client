#include "ro/sim/map_weather.h"

#include <algorithm>

namespace ro::sim {

std::optional<std::uint32_t> WeatherSince(const World& world, std::uint32_t weather_effect) {
  const Actor* player = world.player();
  if (player == nullptr) {
    return std::nullopt;
  }
  const auto played = std::ranges::find(player->effects, weather_effect, &PlayedEffect::id);
  return played != player->effects.end() ? std::optional(played->since_ms) : std::nullopt;
}

}  // namespace ro::sim
