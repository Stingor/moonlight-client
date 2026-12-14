#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "ro/ui/item_tab_order.h"
#include "ro/ui/options_window.h"

#include "game/settings_file.h"

namespace moonclient {

// ── L'ORDRE DES ONGLETS, DANS LES PAGES « INVENTORY », « CART » ET « STORAGE » ──
//
// Une liste qu'on réordonne en tirant ses lignes, et un bouton qui rend l'ordre
// du client. ⚠ UNE MÊME CLASSE POUR LES TROIS FENÊTRES, chacune sous sa clé et
// dans sa page : c'est le même geste, et trois copies divergeraient au premier
// retouche.
inline constexpr int kItemTabOrderRowBase = 10000;

enum class ItemTabOrderRow : int {
  kList = 0,
  kReset,
  kCount,
};

inline constexpr std::size_t kItemTabHostCount = 3;

[[nodiscard]] constexpr int ItemTabOrderRowId(ro::ui::ItemTabHost host, ItemTabOrderRow row) {
  return kItemTabOrderRowBase + static_cast<int>(host) * static_cast<int>(ItemTabOrderRow::kCount) +
         static_cast<int>(row);
}

class ItemTabOrderOptions {
 public:
  // ⚠ AVANT LA LECTURE DU FICHIER, et sous la page de la fenêtre : la valeur
  // présente ici — vide, l'ordre du client — est le défaut.
  void Declare(SettingsFile& into, ro::ui::ItemTabHost host);

  // Ajoute ses lignes à celles de la fenêtre. `shown` : la bande d'onglets
  // paraît-elle ? Sans elle, les lignes sont grisées.
  void ComposeInto(std::vector<ro::ui::OptionRowView>& rows, ro::ui::ItemTabHost host,
                   bool shown = true);

  // Rend vrai quand la ligne était l'une des siennes.
  [[nodiscard]] bool Change(const ro::ui::OptionsWindowAction& asked);

  // ⚠ RELU DU TEXTE À CHAQUE APPEL : le fichier peut porter n'importe quoi, et
  // c'est ici qu'il se trie. Vide : l'ordre du client.
  [[nodiscard]] ro::ui::ItemTabOrder order(ro::ui::ItemTabHost host) const;

  // LES ICÔNES DES ŒUFS ET DE QUÊTE, que la liste pose comme la fenêtre. ⚠ À
  // CHAQUE IMAGE : un habillage qui change détruit les textures d'icônes.
  void NoteTabIcons(const ro::ui::ItemTabIcons& icons) { icons_ = icons; }

 private:
  // TEL QUE LE FICHIER L'ÉCRIT, une chaîne par fenêtre. Voir `ItemTabOrderText`.
  std::array<std::string, kItemTabHostCount> saved_;
  ro::ui::ItemTabIcons icons_;
};

}  // namespace moonclient
