#pragma once

#include <atomic>
#include <cstddef>
#include <mutex>
#include <span>
#include <vector>

namespace ro::audio {

// Ce que la prise a recueilli depuis la dernière fois : des échantillons
// flottants entrelacés, `channels` voies par trame, à `rate_hz` trames par
// seconde.
struct HeardSound {
  std::vector<float> samples;
  int channels = 0;
  int rate_hz = 0;
  // Les échantillons perdus faute d'avoir été relevés à temps.
  std::size_t dropped = 0;
};

// LA PRISE DE SON : une copie du mélange final, tel que le joueur l'entend.
//
// 🔴 LE FIL AUDIO N'ATTEND JAMAIS LA PRISE. Il ne copie qu'en écoute, dans un
// tampon réservé d'avance ; plein, il jette et le compte. Un fil audio qui
// attendrait ou allouerait se ferait entendre en craquements.
//
// ⚠ LE CHAT VOCAL N'Y PASSE PAS : il sort par un autre chemin, et la voix des
// autres joueurs n'a rien à faire dans un clip qu'on poste.
class SoundTap {
 public:
  // Le format du mélange, connu à l'ouverture du périphérique.
  void SetFormat(int channels, int rate_hz) noexcept;
  [[nodiscard]] int channels() const noexcept { return channels_.load(); }
  [[nodiscard]] int rate_hz() const noexcept { return rate_hz_.load(); }

  // Commence à écouter, tampon vidé et réservé pour `held_seconds`.
  void Begin(int held_seconds);
  void End() noexcept { listening_.store(false); }
  [[nodiscard]] bool listening() const noexcept { return listening_.load(); }

  // Le fil audio, sur le mélange qui part.
  void Feed(std::span<const float> pcm, int channels, int rate_hz) noexcept;

  // Ce qui est arrivé depuis le dernier relevé.
  [[nodiscard]] HeardSound Drain();

 private:
  std::atomic<bool> listening_{false};
  std::atomic<int> channels_{0};
  std::atomic<int> rate_hz_{0};
  std::mutex lock_;
  std::vector<float> held_;
  std::size_t capacity_ = 0;
  std::size_t dropped_ = 0;
};

}  // namespace ro::audio
