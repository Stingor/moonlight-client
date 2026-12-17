#include "ro/render/weather_replay.h"

#include <algorithm>

namespace ro::render {
namespace {

constexpr std::uint32_t kReplayStepMs = 500;
// Au-delà, le sol ne change plus.
constexpr std::uint32_t kLongestReplayMs = 400000;

}  // namespace

void ReplayWeather(std::uint32_t rain_ms, std::uint32_t snow_ms, std::uint32_t now_ms,
                   RainClock& rain, SnowClock& snow) {
  RainClock replayed_rain;
  SnowClock replayed_snow;
  const std::uint32_t whole_ms = std::min(std::max(rain_ms, snow_ms), kLongestReplayMs);
  // `left_ms` : ce qu'il reste jusqu'à maintenant, à la fin de ce pas.
  for (std::uint32_t done_ms = 0; done_ms <= whole_ms; done_ms += kReplayStepMs) {
    const std::uint32_t left_ms = whole_ms - done_ms;
    replayed_rain.Advance(rain_ms > left_ms, done_ms);
    replayed_snow.Advance(snow_ms > left_ms, replayed_rain.strength(), done_ms);
  }
  if (rain_ms > 0) {
    rain = replayed_rain;
    rain.RestartAt(now_ms);
  }
  if (snow_ms > 0) {
    snow = replayed_snow;
    snow.RestartAt(now_ms);
  }
}

}  // namespace ro::render
