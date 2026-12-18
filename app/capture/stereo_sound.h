#pragma once

#include <cstdint>
#include <vector>

#include "ro/audio/sound_tap.h"

namespace moonclient {

// L'encodeur AAC du système ne prend que ces deux fréquences.
[[nodiscard]] constexpr int AacRateFor(int rate_hz) noexcept {
  constexpr int kCompactDiscRate = 44100;
  constexpr int kVideoRate = 48000;
  return rate_hz == kCompactDiscRate ? kCompactDiscRate : kVideoRate;
}

// LE MÉLANGE DU JEU, RAMENÉ À CE QUE L'ENCODEUR AAC ACCEPTE : deux voies en
// entiers de seize bits, à `AacRateFor` de la fréquence d'origine.
//
// Un mélange à plus de deux voies garde l'avant, centre compris ; l'arrière et
// le caisson se perdent, comme sur un casque. Une autre fréquence se
// rééchantillonne en linéaire, ce qu'un clip partagé supporte sans peine.
class StereoSound {
 public:
  StereoSound(int from_rate_hz, int to_rate_hz) noexcept;

  // Ajoute à `out` les trames stéréo que `heard` donne. ⚠ LE RÉÉCHANTILLONNAGE
  // GARDE UNE TRAME D'UN APPEL À L'AUTRE : la suite des appels fait un son
  // continu, sans clic à la jointure.
  void Convert(const ro::audio::HeardSound& heard, std::vector<std::int16_t>& out);

 private:
  struct Frame {
    float left = 0.0F;
    float right = 0.0F;
  };
  [[nodiscard]] static Frame FrontOf(const float* frame, int channels) noexcept;
  static void Push(Frame frame, std::vector<std::int16_t>& out);

  bool same_rate_ = true;
  double step_ = 1.0;
  // La position de la prochaine trame à produire, comptée depuis `previous_`.
  double position_ = 0.0;
  Frame previous_;
  bool has_previous_ = false;
};

}  // namespace moonclient
