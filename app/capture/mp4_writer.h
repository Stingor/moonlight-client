#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "ro/core/error.h"
#include "ro/formats/image.h"

namespace moonclient {

// ── UNE VIDÉO MP4, COMPRESSÉE AU FIL DE L'EAU ET BORNÉE EN TAILLE ───────────
//
// L'encodeur H.264 est celui du SYSTÈME : le client n'en livre aucun. Il n'existe
// donc que sous Windows, et manque aux éditions « N » sans leur pack
// multimédia — `VideoCaptureSupported` le dit avant qu'on ne propose le format.
//
// 🔴 LA TAILLE EST UN PLAFOND, PAS UNE CIBLE. Un salon refuse un fichier qui
// dépasse d'un octet : `Add` ferme la porte un peu AVANT, en comptant ce qui est
// écrit, ce que l'encodeur tient encore et l'index que le format pose à la fin.

// Le H.264 code la couleur par carrés de deux pixels : les deux côtés sont pairs.
struct Mp4Plan {
  int width = 0;
  int height = 0;
  int frames_per_second = 30;
  std::uint32_t bits_per_second = 0;
  std::size_t largest_bytes = 0;
  // LE SON, ou nul pour une vidéo muette : deux voies en seize bits, à 44 100
  // ou 48 000 trames par seconde, encodées en AAC à ce débit.
  int sound_rate_hz = 0;
  std::uint32_t sound_bits_per_second = 0;
};

[[nodiscard]] bool VideoCaptureSupported();

// Convertit le coin haut-gauche d'une image RGBA vers le NV12 que l'encodeur lit :
// la luminance, puis les deux couleurs entrelacées à demi-résolution. BT.709, en
// plage vidéo. `into` fait `Nv12Bytes(width, height)`.
[[nodiscard]] constexpr std::size_t Nv12Bytes(int width, int height) noexcept {
  return static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3U / 2U;
}
void WriteNv12(const ro::formats::Image& image, int width, int height,
               std::span<std::uint8_t> into);

// ⚠ OUVERT, NOURRI, FERMÉ ET DÉTRUIT SUR UN SEUL ET MÊME FIL : l'ouverture
// initialise COM pour le fil qui appelle, et la destruction le lui rend.
class Mp4Writer {
 public:
  [[nodiscard]] static ro::core::Result<Mp4Writer> Open(const Mp4Plan& plan);

  Mp4Writer(Mp4Writer&&) noexcept;
  Mp4Writer& operator=(Mp4Writer&&) noexcept;
  Mp4Writer(const Mp4Writer&) = delete;
  Mp4Writer& operator=(const Mp4Writer&) = delete;
  ~Mp4Writer();

  // Une image à son heure. Rend faux quand la vidéo est PLEINE : l'image donnée
  // y est, la suivante n'y tiendrait pas.
  [[nodiscard]] ro::core::Result<bool> Add(const ro::formats::Image& image, std::uint32_t at_ms);

  // Du son à la suite du précédent : des trames stéréo entrelacées. La première
  // tombe à l'heure de la première image.
  [[nodiscard]] ro::core::Result<void> AddSound(std::span<const std::int16_t> stereo);
  // Jusqu'où le son et les images sont arrivés, depuis la première image.
  [[nodiscard]] std::uint64_t sound_ms() const noexcept;
  [[nodiscard]] std::uint64_t video_ms() const noexcept;

  // Ce que le fichier pèserait si l'on s'arrêtait là, estimé par excès.
  [[nodiscard]] std::size_t spent_bytes() const noexcept;

  // Ferme la vidéo et rend le fichier entier.
  [[nodiscard]] ro::core::Result<std::vector<std::uint8_t>> Finish();

 private:
  struct Session;
  explicit Mp4Writer(std::unique_ptr<Session> session);
  std::unique_ptr<Session> session_;
};

}  // namespace moonclient
