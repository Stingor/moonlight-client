#pragma once

// COMBIEN DE CELLULES TIENNENT sur une longueur, pour une grille dont la
// fenêtre se cale par cellule entière.
//
// En-tête PRIVÉ de `libs/ui/src`.
//
// 🔴 ImGui TRONQUE LA TAILLE D'UNE FENÊTRE À L'ENTIER, APRÈS le rappel de
// calage. Sous une échelle d'interface qui rend le pas non entier (125 %), la
// fenêtre calée sur N cellules n'en offre que « N moins une fraction de
// pixel », et un `floor` nu en perdrait une ENTIÈRE : la grille montre une
// colonne et une rangée de moins que la place qu'elle a fait réserver.
// La tolérance couvre ces arrondis, jamais une cellule réelle.

#include <algorithm>
#include <cmath>

namespace ro::ui {

// Pixels d'écran, et non de l'art d'origine : ce sont des troncatures, qui ne
// grandissent pas avec l'échelle.
inline constexpr float kGridFitSlackPixels = 2.0F;

// Le nombre de cellules de `cell` séparées de `gap` qui tiennent dans `room`,
// au moins `least`.
[[nodiscard]] inline int CellsThatFit(float room, float cell, float gap, int least) {
  const float step = cell + gap;
  if (step <= 0.0F) {
    return least;
  }
  return std::max(least, static_cast<int>(std::floor((room + gap + kGridFitSlackPixels) / step)));
}

}  // namespace ro::ui
