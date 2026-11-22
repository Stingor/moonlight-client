#pragma once

#include "ro/ui/skin_art.h"

namespace ro::ui {

// ── LA FENÊTRE DE LA MACHINE À SOUS ────────────────────────────────────────
//
// Sans cadre ni fond : l'image de la machine, centrée dans l'écran, et c'est
// tout. Un clic n'importe où sur elle tire le levier. Voir `PetTamingReel`.

// La taille de la fenêtre, en pixels d'interface. L'image composée la remplit.
inline constexpr int kTamingWindowWidthPixels = 196;
inline constexpr int kTamingWindowHeightPixels = 256;

struct PetTamingWindowView {
  bool open = false;
  // L'image de la bobine à ce pas ; vide tant que la machine n'a pas pu se lire.
  SkinImage image;
};

struct PetTamingWindowAction {
  // Le clic qui tire le levier.
  bool pulled = false;
};

[[nodiscard]] PetTamingWindowAction DrawPetTamingWindow(const PetTamingWindowView& view);

}  // namespace ro::ui
