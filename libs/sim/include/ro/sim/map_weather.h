#pragma once

#include <cstdint>
#include <optional>

#include "ro/sim/world.h"

namespace ro::sim {

// LA PLUIE QUE LE SERVEUR POSE sur une carte (`@rain`). Il l'annonce par un
// effet, au joueur et sur le joueur, quand elle commence et à chaque arrivée sur
// une carte où il pleut ; il la retire par le retrait du même effet.
//
// ⚠ CE N'EST PAS UN EFFET À JOUER : c'est le temps qu'il fait, et la scène le
// peint elle-même.
inline constexpr std::uint32_t kRainWeatherEffect = 161;

// Depuis quand il pleut pour le joueur, ou rien par temps sec.
[[nodiscard]] std::optional<std::uint32_t> RainSince(const World& world);

}  // namespace ro::sim
