#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace ro::sim {

// CE QUE LE SERVEUR RETIENT DU SOL D'UNE CARTE, pour qui n'était pas là : depuis quand
// il neige ou pleut, les pas et les sorts des dernières secondes.

enum class RememberedMarkKind : std::uint8_t { kStep = 0, kAimedSkill = 1, kStruckSkill = 2 };

struct RememberedMark {
  std::int16_t cell_x = 0;
  std::int16_t cell_y = 0;
  // Sur l'horloge du client ; négatif : avant qu'elle ne parte.
  std::int64_t born_ms = 0;
  RememberedMarkKind kind = RememberedMarkKind::kStep;
  // La direction d'un pas, de zéro (le nord) à sept, en tournant vers l'ouest.
  std::uint8_t direction = 0;
  // Le corps qui a fait le pas, ou la compétence du sort.
  std::uint16_t subject = 0;
};

// Depuis combien de temps ; zéro : il ne le fait pas.
struct WeatherAges {
  std::uint32_t snow_ms = 0;
  std::uint32_t rain_ms = 0;
};

struct GroundMemory {
  std::optional<WeatherAges> weather;
  std::vector<RememberedMark> marks;
};

}  // namespace ro::sim
