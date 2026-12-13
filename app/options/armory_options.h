#pragma once

#include <string>
#include <vector>

#include "ro/ui/armory_window.h"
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

// Le rang retenu d'un choix vide : aucune famille, aucun en-tête, tous les
// emplacements.
inline constexpr int kArmoryNoRank = -1;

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

  // LA FENÊTRE RETROUVÉE D'UNE SÉANCE À L'AUTRE : l'onglet ouvert, le tri de
  // chaque onglet et ses filtres — la famille et les cases de l'onglet
  // Pièces, celle de l'onglet Sets, la légende du pied, l'acquisition et l'emplacement de l'onglet
  // Costumes. Pas la recherche. Une valeur du fichier qui ne nomme plus rien retombe sur le défaut
  // de la fenêtre, sans un mot.
  //
  // `Recall` la pose une fois par partie, avant la première image ; la fenêtre
  // la tient ensuite. `NoteWindow` rend vrai quand elle a changé l'une de ces
  // valeurs : il faut alors toucher le fichier.
  void Recall(ro::ui::ArmoryWindowState& state) const;
  [[nodiscard]] bool NoteWindow(const ro::ui::ArmoryWindowState& state);

 private:
  // CE QUI EST RETENU, sous la forme du fichier : le rang d'une énumération,
  // `kArmoryNoRank` pour « aucun ».
  struct Remembered {
    int tab = 0;
    int family = 0;
    bool equipment_only = false;
    bool wearable_only = false;
    bool outside_sets_only = false;
    bool favorites_only = false;
    bool group_alike = false;
    bool pieces_grid = false;
    bool pieces_detailed = true;
    bool sets_wearable_only = true;
    bool legend_shown = true;
    int pieces_sort = 0;
    bool pieces_descending = false;
    int on_me_sort = 0;
    bool on_me_descending = false;
    int looks_ownership = 0;
    int looks_slot = 0;
    int looks_sort = 0;

    bool operator==(const Remembered&) const = default;
  };
  [[nodiscard]] static Remembered Snapshot(const ro::ui::ArmoryWindowState& state);

  bool store_replaced_ = true;
  // Les défauts sont ceux d'une fenêtre neuve.
  Remembered remembered_ = Snapshot(ro::ui::ArmoryWindowState{});
  bool served_ = false;
  bool rules_received_ = false;
  std::string open_key_;
};

}  // namespace moonclient
