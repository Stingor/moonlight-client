#pragma once

#include <cstdint>
#include <optional>

#include "ro/sim/world.h"

namespace ro::sim {

// LE TEMPS QUE LE SERVEUR POSE sur une carte (`@rain`, `@snow`). Il l'annonce par
// un effet, au joueur et sur le joueur, quand il commence et à chaque arrivée sur
// la carte ; il le retire par le retrait du même effet.
//
// ⚠ CE N'EST PAS UN EFFET À JOUER : c'est le temps qu'il fait, et la scène le
// peint elle-même.
inline constexpr std::uint32_t kRainWeatherEffect = 161;
inline constexpr std::uint32_t kSnowWeatherEffect = 162;

[[nodiscard]] constexpr bool IsWeatherEffect(std::uint32_t effect_id) noexcept {
  return effect_id == kRainWeatherEffect || effect_id == kSnowWeatherEffect;
}

// Depuis quand ce temps dure pour le joueur, ou rien.
[[nodiscard]] std::optional<std::uint32_t> WeatherSince(const World& world,
                                                        std::uint32_t weather_effect);

}  // namespace ro::sim
