#pragma once

#include <cstdint>
#include <optional>

#include <glm/glm.hpp>

namespace ro::render {

// LA NEIGE QUI TOMBE, ET CELLE QUI TIENT : les flocons viennent vite, le voile
// blanc s'épaissit en minutes, et fond par plaques dès que le ciel s'arrête.

// Ce que durent les passages de zéro à un, en millisecondes.
inline constexpr float kSnowRiseMs = 10000.0F;
inline constexpr float kSnowFallMs = 8000.0F;
inline constexpr float kSnowSettleMs = 150000.0F;
inline constexpr float kSnowMeltMs = 45000.0F;
// LA PLUIE CHASSE LA NEIGE, tant de fois plus vite que le temps sec.
inline constexpr float kRainMeltFactor = 3.0F;

class SnowClock {
 public:
  // Avance jusqu'à `now_ms`. `rain`, de zéro à un, est l'averse du moment.
  void Advance(bool snowing, float rain, std::uint32_t now_ms);
  // IL Y NEIGE DEPUIS TOUJOURS : le voile est posé.
  void SettleInSnow(std::uint32_t now_ms);
  void Clear() { *this = SnowClock(); }
  // Le même temps, lu désormais sur une horloge qui marque `now_ms`.
  void RestartAt(std::uint32_t now_ms) { last_ms_ = now_ms; }

  [[nodiscard]] float strength() const noexcept { return strength_; }
  // L'épaisseur du voile, de zéro à un.
  [[nodiscard]] float cover() const noexcept { return cover_; }
  [[nodiscard]] bool active() const noexcept { return strength_ > 0.0F || cover_ > 0.0F; }

 private:
  float strength_ = 0.0F;
  float cover_ = 0.0F;
  std::optional<std::uint32_t> last_ms_;
};

// Ce qu'un ciel de neige laisse de la lumière : un peu moins, et plus froid.
[[nodiscard]] glm::vec3 SnowSkyTint(float strength);

}  // namespace ro::render
