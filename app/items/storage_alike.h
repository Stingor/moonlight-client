#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "ro/sim/inventory.h"
#include "ro/ui/inventory_window.h"

namespace moonclient {

// ── LES OBJETS IDENTIQUES DU COFFRE, EN UNE LIGNE ──────────────────────────
//
// Un objet qui ne s'empile pas — arme, armure, œuf — prend une case du serveur
// par exemplaire. Réglage du joueur : ceux qui ne diffèrent en rien de ce que
// le client voit se montrent en une ligne « Knife x10 », et un geste sur cette
// ligne vise ses cases dans l'ordre, la plus petite d'abord.
//
// 🔴 L'AFFICHAGE SEUL : le serveur garde ses cases séparées, et chaque retrait
// ou rangement part case par case.

// Les trois champs d'une option aléatoire, à plat.
inline constexpr std::size_t kAlikeOptionFields = 3;

// CE QUI SÉPARE DEUX EXEMPLAIRES aux yeux du joueur. ⚠ L'IDENTIFIANT UNIQUE
// N'EN EST PAS : le client ne le reçoit pas, et c'est justement ce qu'on fond.
// L'armurerie s'en sert aussi, sans l'étoile ni la partition.
struct AlikeKey {
  std::uint32_t item_id = 0;
  bool identified = false;
  bool damaged = false;
  std::uint16_t bind_on_equip = 0;
  std::int32_t rental_until_unix_s = 0;
  std::uint8_t refine_level = 0;
  std::uint8_t grade = 0;
  std::array<std::uint32_t, ro::sim::kItemCardSlots> cards = {};
  std::array<std::int32_t, ro::sim::kItemOptionSlots * kAlikeOptionFields> options = {};
  bool favorite = false;
  std::uint8_t partition = 0;

  auto operator<=>(const AlikeKey&) const = default;
};

[[nodiscard]] AlikeKey AlikeKeyOf(const ro::sim::InventoryItem& item, bool favorite);

// LA PLACE LIBRE DES DESTINATIONS, en cases : un objet qui ne s'empile pas en
// prend une par exemplaire. Moins de zéro : capacité inconnue, rien ne borne.
struct AlikeRooms {
  int bag_free_cells = -1;
  int cart_free_cells = -1;
};

// LES CASES LIBRES DE `holder`, ou -1 tant que sa capacité n'est pas dite.
[[nodiscard]] int FreeCellsOf(const ro::sim::Inventory& holder) noexcept;

class StorageAlikeGroups {
 public:
  // FOND LES CASES IDENTIQUES de `cells` en une seule, qui garde l'ordre de la
  // première et prend la plus petite case du groupe ; sa quantité est le
  // nombre d'exemplaires.
  //
  // Identiques : même objet, identification, état, lien, location, raffinement,
  // grade, cartes, options, favori et partition. Une case que `storage` ne
  // connaît pas, ou un objet qui s'empile, reste seul.
  //
  // ⚠ LES NOMS NE BOUGENT PAS : une case gardée garde sa vue sur le nom qu'elle
  // portait, comme pour tout retrait de case.
  void Fold(std::vector<ro::ui::InventoryCellView>& cells, const ro::sim::Inventory& storage,
            AlikeRooms rooms);

  // Plus aucun groupe : les cases sont redevenues celles du serveur.
  void Clear() noexcept;

  // LES CASES QUE LA LIGNE `shown_slot` REGROUPE, la plus petite d'abord ;
  // vide quand elle ne regroupe rien.
  [[nodiscard]] std::span<const std::uint16_t> SlotsOf(std::uint16_t shown_slot) const;

 private:
  // Une entrée par ligne regroupée, triée par sa case montrée.
  struct Group {
    std::uint16_t shown_slot = 0;
    std::vector<std::uint16_t> slots;
  };
  std::vector<Group> groups_;
};

}  // namespace moonclient
