#pragma once

#include <vector>

#include "ro/ui/options_window.h"
#include "ro/ui/storage_window.h"

#include "game/settings_file.h"

namespace moonclient {

// ── L'ALLURE DES ONGLETS DE STORAGE, DANS LA PAGE « STORAGE » ──────────────
//
// La teinte de l'onglet ouvert, celle des onglets fermés, et leur taille.
//
// ⚠ EN RETRAIT SOUS « ONGLETS DE STORAGE », et grisée quand la rangée est
// masquée : régler l'allure d'onglets qu'on ne montre pas ne se verrait nulle
// part.
inline constexpr int kStorageShelfRowBase = 9900;

enum class StorageShelfRow : int {
  kOpenTint = 0,
  kShutTint,
  kSizePercent,
  kCount,
};

[[nodiscard]] constexpr int StorageShelfRowId(StorageShelfRow row) {
  return kStorageShelfRowBase + static_cast<int>(row);
}

class StorageShelfOptions {
 public:
  // ⚠ AVANT LA LECTURE DU FICHIER : la valeur présente ici est le défaut.
  void Declare(SettingsFile& into);

  // Ajoute ses lignes à celles du storage. `shown` : la rangée d'onglets
  // paraît-elle ? Sans elle, les lignes sont grisées.
  void ComposeInto(std::vector<ro::ui::OptionRowView>& rows, bool shown) const;

  // Rend vrai quand la ligne était l'une des siennes.
  [[nodiscard]] bool Change(const ro::ui::OptionsWindowAction& asked);

  // ⚠ LA TAILLE EST BORNÉE ICI : le fichier peut porter n'importe quoi.
  [[nodiscard]] ro::ui::StorageShelfLook look() const noexcept;

 private:
  ro::ui::StorageShelfLook look_;
};

}  // namespace moonclient
