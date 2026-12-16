#pragma once

#include <cstdint>
#include <vector>

namespace ro::audio {

// LE BRUIT DE LA PLUIE, calculé : le jeu n'en a pas qui dure. Un souffle filtré
// et des gouttes semées, en un fichier WAV d'un canal.
//
// IL SE RELANCE AVANT SA FIN : son début monte et sa fin descend sur
// `kRainSoundFadeMs`, si bien que deux exemplaires qui se croisent là gardent la
// même force, sans couture.
inline constexpr std::uint32_t kRainSoundMs = 9000;
inline constexpr std::uint32_t kRainSoundFadeMs = 1500;
// L'écart entre deux départs.
inline constexpr std::uint32_t kRainSoundPeriodMs = kRainSoundMs - kRainSoundFadeMs;

[[nodiscard]] std::vector<std::uint8_t> RainSoundWav();

}  // namespace ro::audio
