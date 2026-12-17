#pragma once

#include <cstdint>

#include "ro/render/rain_clock.h"
#include "ro/render/snow_clock.h"

namespace ro::render {

// LE TEMPS QU'IL A FAIT AVANT L'ARRIVÉE, rejoué d'un coup : il pleut depuis `rain_ms`,
// il neige depuis `snow_ms`. Zéro, il ne le fait pas : cette horloge-là garde ce
// qu'elle a, des flaques qui sèchent ou une neige qui fond. L'autre est REMISE à ce
// qu'elle serait pour qui a tout vu — deux annonces du même temps donnent le
// même sol — et continuent à `now_ms`.
void ReplayWeather(std::uint32_t rain_ms, std::uint32_t snow_ms, std::uint32_t now_ms,
                   RainClock& rain, SnowClock& snow);

}  // namespace ro::render
