#include "ro/render/weather_fade.h"

#include <cmath>

#include <glm/glm.hpp>

namespace ro::render {

void WeatherFade::StartFrom(const WeatherShown& shown, std::uint32_t now_ms) {
  from_ = shown;
  started_ms_ = now_ms;
}

WeatherShown WeatherFade::At(const WeatherShown& live, std::uint32_t now_ms) {
  if (!started_ms_.has_value() || now_ms - *started_ms_ >= kWeatherFadeMs) {
    started_ms_.reset();
    return live;
  }
  const float share = glm::smoothstep(
      0.0F, 1.0F, static_cast<float>(now_ms - *started_ms_) / static_cast<float>(kWeatherFadeMs));
  return {.rain = std::lerp(from_.rain, live.rain, share),
          .wetness = std::lerp(from_.wetness, live.wetness, share),
          .puddles = std::lerp(from_.puddles, live.puddles, share),
          .snowfall = std::lerp(from_.snowfall, live.snowfall, share),
          .snow_cover = std::lerp(from_.snow_cover, live.snow_cover, share)};
}

}  // namespace ro::render
