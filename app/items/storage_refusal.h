#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "ro/sim/inventory.h"
#include "ro/sim/world_fwd.h"
#include "ro/vfs/item_table.h"
#include "ro/vfs/item_trade_rules.h"
#include "ro/vfs/vfs.h"

namespace moonclient {

// ── LE STORAGE REFUSE CET OBJET, ET LE CLIENT DIT POURQUOI ──────────────────
//
// Le serveur refuse le dépôt d'un objet `NoStorage` d'un « This item cannot be
// stored. » qui ne dit pas quoi en faire. Pour un objet de quête — les sept
// interdictions réunies —, le joueur croit à un bug : la phrase lui dit donc la
// seule façon de s'en séparer, et la raison.
//
// 🔴 LE REFUS NE SE DIT QUE S'IL EST SÛR. Le client ne sait pas si le coffre
// ouvert est celui du compte ou celui de la guilde : il ne refuse que l'objet
// interdit dans LES DEUX. Les autres partent, et le serveur répond.

// Le texte du refus, ou rien quand le serveur accepterait — ou que rien n'en
// est connu.
[[nodiscard]] std::optional<std::string> StorageRefusalOf(const ro::vfs::ItemTradeRules* rules,
                                                          std::uint8_t group_level,
                                                          std::string_view item_name);

class StorageRefusals {
 public:
  // Les tables, confiées au début de chaque session. La table des interdictions
  // ne se lit qu'au premier dépôt, et une seule fois.
  void SeeTables(ro::vfs::Vfs* vfs, const ro::vfs::ItemTable* items) noexcept {
    vfs_ = vfs;
    items_ = items;
  }
  // L'heure de l'image, pour dater la ligne de conversation.
  void SeeTime(std::uint32_t now_ms) noexcept { now_ms_ = now_ms; }

  // Rend vrai quand le storage refusera cet objet, et c'est lui qui le dit au
  // joueur.
  [[nodiscard]] bool Refuses(const ro::sim::InventoryItem& item, ro::sim::World& world);

 private:
  [[nodiscard]] const ro::vfs::ItemTradeTable& Table();

  ro::vfs::Vfs* vfs_ = nullptr;
  const ro::vfs::ItemTable* items_ = nullptr;
  std::optional<ro::vfs::ItemTradeTable> table_;
  std::uint32_t now_ms_ = 0;
};

}  // namespace moonclient
