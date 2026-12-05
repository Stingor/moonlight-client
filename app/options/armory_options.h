#pragma once

#include <string>
#include <vector>

#include "ro/ui/options_window.h"

#include "game/settings_file.h"
#include "options/confirmation_options.h"

namespace moonclient {

// ── L'ARMURERIE, DANS LA PAGE « STORAGE » ──────────────────────────────────
//
// Le bouton qui l'ouvre, puis la case D9 : où vont les pièces qu'un set
// remplace. La fenêtre porte la même case ; celle-ci est sa valeur à chaque
// entrée en jeu.
//
// ⚠ À LA SUITE DES RANGÉES DU COFFRE, et non dans une page à elle : c'est un
// conteneur de plus, que le joueur cherche là où sont les autres.
inline constexpr int kArmoryRowBase = 9800;

enum class ArmoryRow : int {
  kOpen = 0,
  kStoreReplaced,
  kCount,
};

static_assert(kConfirmationRowBase + static_cast<int>(ConfirmationRow::kCount) <= kArmoryRowBase,
              "la plage de l'armurerie chevauche celle des confirmations");

[[nodiscard]] constexpr int ArmoryRowId(ArmoryRow row) {
  return kArmoryRowBase + static_cast<int>(row);
}

class ArmoryOptions {
 public:
  // ⚠ AVANT LA LECTURE DU FICHIER : la valeur présente ici est le défaut.
  void Declare(SettingsFile& into);

  // Le libellé de la touche qui l'ouvre, ou vide sans touche ; et si le serveur
  // la sert. ⚠ POSÉS PAR L'APPELANT avant la composition : cette page ne
  // connaît ni les raccourcis, ni le serveur.
  void NoteOpenKey(std::string label) { open_key_ = std::move(label); }
  void NoteServed(bool served, bool rules_received) noexcept {
    served_ = served;
    rules_received_ = rules_received;
  }

  // Ajoute ses lignes à celles du coffre, à chaque image où le panneau est
  // ouvert.
  void ComposeInto(std::vector<ro::ui::OptionRowView>& rows) const;
  // Rend vrai quand la ligne était l'une des siennes. ⚠ LE BOUTON « OUVRIR »
  // EN EST, mais ne change aucun réglage : c'est la partie qui l'ouvre.
  [[nodiscard]] bool Change(const ro::ui::OptionsWindowAction& asked);

  // D9 : LES PIÈCES QU'UN SET REMPLACE REPARTENT À L'ARMURERIE. Cochée d'usine.
  [[nodiscard]] bool store_replaced() const noexcept { return store_replaced_; }

 private:
  bool store_replaced_ = true;
  bool served_ = false;
  bool rules_received_ = false;
  std::string open_key_;
};

}  // namespace moonclient
