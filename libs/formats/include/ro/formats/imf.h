#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "ro/core/error.h"

namespace ro::formats {

// Une image d'un calque, telle que le .imf l'écrit.
struct ImfFrame {
  // Le rang de dessin du calque sur cette image. Le jeu tire d'abord le calque
  // de rang un, puis celui de rang zéro.
  std::int32_t priority = 0;
  // Un décalage en pixels, que seules quelques fenêtres appliquent.
  std::int32_t offset_x = 0;
  std::int32_t offset_y = 0;
};

// L'ORDRE DES CALQUES D'UN CORPS DE JOUEUR, image par image : un fichier
// `data\imf\<métier>_<sexe>.imf`. Le calque zéro est le corps, le un la tête.
//
// Le fichier : la version (flottant, au moins 1.01), un mot que rien ne lit,
// le DERNIER index de calque, puis pour chaque calque le nombre de ses
// actions, et pour chaque action le nombre de ses images suivi de trois
// entiers par image : rang, x, y.
struct Imf {
  // Par calque, par action, par image.
  std::vector<std::vector<std::vector<ImfFrame>>> layers;

  // L'image demandée, ou rien si le fichier ne la porte pas.
  [[nodiscard]] std::optional<ImfFrame> Frame(std::size_t layer, std::size_t action,
                                              std::size_t frame) const;
};

// Décode un .imf. Refuse une version antérieure à 1.01, comme le jeu, un compte
// négatif, et un fichier tronqué.
[[nodiscard]] core::Result<Imf> ParseImf(std::span<const std::uint8_t> data);

}  // namespace ro::formats
