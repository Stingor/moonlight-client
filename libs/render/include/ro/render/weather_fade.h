#pragma once

#include <cstdint>
#include <optional>

namespace ro::render {

// CE QUI SE MONTRE DU TEMPS QU'IL FAIT, tout de zéro à un.
struct WeatherShown {
  float rain = 0.0F;
  float wetness = 0.0F;
  float puddles = 0.0F;
  float snowfall = 0.0F;
  float snow_cover = 0.0F;
};

// Le temps d'un fondu.
inline constexpr std::uint32_t kWeatherFadeMs = 1200;

// LE FONDU D'UN TEMPS APPRIS APRÈS COUP : la carte est déjà à l'écran quand le serveur
// dit qu'il y neige depuis une heure. Le sol blanchit alors en une seconde, au lieu de
// blanchir d'une image à l'autre.
class WeatherFade {
 public:
  // Part de ce qui se montrait.
  void StartFrom(const WeatherShown& shown, std::uint32_t now_ms);
  void Clear() { started_ms_.reset(); }
  // Ce qui se montre quand le temps en est à `live`.
  [[nodiscard]] WeatherShown At(const WeatherShown& live, std::uint32_t now_ms);

 private:
  WeatherShown from_;
  std::optional<std::uint32_t> started_ms_;
};

}  // namespace ro::render
