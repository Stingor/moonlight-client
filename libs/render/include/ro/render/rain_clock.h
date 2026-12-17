#pragma once

#include <cstdint>
#include <optional>

#include <glm/glm.hpp>

namespace ro::render {

// LE TEMPS QU'IL FAIT, tel que la scène le peint : une averse monte, mouille le
// sol, puis cesse ; le sol sèche bien après elle.

// Ce que durent les passages de zéro à un, en millisecondes.
inline constexpr float kRainRiseMs = 8000.0F;
inline constexpr float kRainFallMs = 6000.0F;
inline constexpr float kWettingMs = 25000.0F;
inline constexpr float kDryingMs = 45000.0F;
// Les flaques montent après que le sol s'est mouillé, et lui survivent.
inline constexpr float kPuddleFillMs = 60000.0F;
inline constexpr float kPuddleDryMs = 75000.0F;

class RainClock {
 public:
  // Avance jusqu'à `now_ms`. Une horloge qui recule ne fait rien avancer.
  void Advance(bool raining, std::uint32_t now_ms);
  void Clear() { *this = RainClock(); }
  // Le même temps, lu désormais sur une horloge qui marque `now_ms`.
  void RestartAt(std::uint32_t now_ms) { last_ms_ = now_ms; }

  // De zéro à un : ce qui tombe, et ce que le sol en garde.
  [[nodiscard]] float strength() const noexcept { return strength_; }
  [[nodiscard]] float wetness() const noexcept { return wetness_; }
  // Ce que les flaques ont de leur profondeur.
  [[nodiscard]] float puddles() const noexcept { return puddles_; }
  [[nodiscard]] bool active() const noexcept {
    return strength_ > 0.0F || wetness_ > 0.0F || puddles_ > 0.0F;
  }

 private:
  float strength_ = 0.0F;
  float wetness_ = 0.0F;
  float puddles_ = 0.0F;
  std::optional<std::uint32_t> last_ms_;
};

// CE QU'UN CIEL D'AVERSE LAISSE DE LA LUMIÈRE, canal par canal : plus sombre, et
// plus froid.
[[nodiscard]] glm::vec3 RainSkyTint(float strength);

}  // namespace ro::render
