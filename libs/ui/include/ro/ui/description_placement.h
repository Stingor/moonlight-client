#pragma once

#include <cstddef>
#include <cstdint>

namespace ro::ui {

// ── OÙ S'OUVRE UNE DESCRIPTION ──────────────────────────────────────────────
//
// L'ancre dit dans quelle DIRECTION la fenêtre s'étend depuis le curseur :
// « bas-droite » la fait descendre à droite de lui, son coin haut-gauche posé
// dessus. ⚠ L'ORDRE EST CELUI DU RÉGLAGE, et le fichier l'écrit en nombre.
enum class DescriptionAnchor : std::uint8_t {
  kTopLeft,
  kTopRight,
  kBottomLeft,
  kBottomRight,
  kCenter,
};
inline constexpr std::size_t kDescriptionAnchorCount = 5;
// L'écart d'origine entre le curseur et la fenêtre, sur chaque axe.
inline constexpr int kDescriptionCursorGapPixels = 12;

struct DescriptionPlacement {
  // Faux : la fenêtre rouvre là où on l'a laissée.
  bool at_cursor = true;
  DescriptionAnchor anchor = DescriptionAnchor::kBottomRight;
  float offset_x = static_cast<float>(kDescriptionCursorGapPixels);
  float offset_y = static_cast<float>(kDescriptionCursorGapPixels);
};

}  // namespace ro::ui
