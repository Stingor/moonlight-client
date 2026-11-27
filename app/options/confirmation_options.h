#pragma once

#include <vector>

#include "ro/ui/options_window.h"

#include "game/settings_file.h"

namespace moonclient {

// ── LES QUESTIONS AVANT UN GESTE SANS RETOUR, DANS « INTERFACE » ────────────
//
// Une case par question qu'une boîte « Ne plus afficher ce message » peut
// faire taire : la boîte la décoche, et c'est ici seulement qu'elle se rallume.
inline constexpr int kConfirmationRowBase = 9700;

enum class ConfirmationRow : int {
  kMemorialDestroy = 0,
  kCount,
};

[[nodiscard]] constexpr int ConfirmationRowId(ConfirmationRow row) {
  return kConfirmationRowBase + static_cast<int>(row);
}

class ConfirmationOptions {
 public:
  // ⚠ AVANT LA LECTURE DU FICHIER : la valeur présente ici est le défaut.
  void Declare(SettingsFile& into);
  // Ajoute ses lignes à celles d'Interface, à chaque image où le panneau est
  // ouvert.
  void ComposeInto(std::vector<ro::ui::OptionRowView>& rows) const;
  // Rend vrai quand la ligne était la sienne.
  [[nodiscard]] bool Change(const ro::ui::OptionsWindowAction& asked);
  [[nodiscard]] bool memorial_destroy_asked() const noexcept { return memorial_destroy_asked_; }

 private:
  bool memorial_destroy_asked_ = true;
};

}  // namespace moonclient
