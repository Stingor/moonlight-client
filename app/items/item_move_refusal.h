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

// ── LE SERVEUR REFUSERA CE GESTE, ET LE CLIENT DIT POURQUOI ─────────────────
//
// Le serveur refuse un objet interdit (`Trade` de l'item_db) d'une phrase
// brève — « This item cannot be stored. » — ou sans un mot, et ne dit pas quoi
// en faire. Pour un objet de quête — les sept interdictions réunies —, le
// joueur croit à un bug : la phrase dit donc la seule façon de s'en séparer, et
// la raison.
//
// 🔴 LE REFUS NE SE DIT QUE S'IL EST SÛR. Le client ne sait pas si le coffre
// ouvert est celui du compte ou celui de la guilde : il ne refuse au storage que
// l'objet interdit dans LES DEUX. Ni à qui l'on propose un échange : un objet
// échangeable avec le conjoint (`TradePartner`) n'est pas retenu.

// Où l'objet devait partir.
enum class ItemMove : std::uint8_t {
  kStorage,
  kCart,
  kDrop,
  kTrade,
  kMail,
};

// Le texte du refus, ou rien quand le serveur accepterait — ou que rien n'en
// est connu.
[[nodiscard]] std::optional<std::string> ItemMoveRefusalOf(const ro::vfs::ItemTradeRules* rules,
                                                           ItemMove move, std::uint8_t group_level,
                                                           std::string_view item_name);

// ── CE QUE LA FICHE D'UN OBJET DIT DE SES INTERDICTIONS ─────────────────────
//
// Le texte du jeu ne dit nulle part qu'un objet ne s'échange pas : on le
// découvre au refus. La fiche le dit donc d'avance, d'une ligne rouge dont le
// survol détaille chaque geste, permis ou interdit.
//
// ⚠ ON N'ANNONCE QUE LE NÉGATIF. Un objet sans interdiction n'a pas de ligne :
// des milliers d'objets qui diraient « échangeable » ne diraient rien.
struct ItemTradeNotice {
  // « Non échangeable », ou la restriction qui en tient lieu.
  std::string label;
  // Un geste par ligne, puis ce qui vaut pour l'objet de quête ou le compte.
  std::string details;
};

// Rien pour un objet sans interdiction, ou dont rien n'est connu.
[[nodiscard]] std::optional<ItemTradeNotice> ItemTradeNoticeOf(const ro::vfs::ItemTradeRules* rules,
                                                               std::uint8_t group_level);

class ItemMoveRefusals {
 public:
  // Les tables, confiées au début de chaque session. La table des interdictions
  // ne se lit qu'au premier geste jugé, et une seule fois.
  void SeeTables(ro::vfs::Vfs* vfs, const ro::vfs::ItemTable* items) noexcept {
    vfs_ = vfs;
    items_ = items;
  }
  // L'heure de l'image, pour dater la ligne de conversation.
  void SeeTime(std::uint32_t now_ms) noexcept { now_ms_ = now_ms; }

  // Rend vrai quand le serveur refusera ce geste, et c'est lui qui le dit au
  // joueur.
  [[nodiscard]] bool Refuses(const ro::sim::InventoryItem& item, ItemMove move,
                             ro::sim::World& world);

  // Les interdictions de cet objet, nulles s'il n'en porte pas. ⚠ NULLES AUSSI
  // AVANT `SeeTables` : la table ne se lit qu'une fois, et pas encore vide.
  [[nodiscard]] const ro::vfs::ItemTradeRules* RulesOf(std::uint32_t item_id);

 private:
  [[nodiscard]] const ro::vfs::ItemTradeTable& Table();

  ro::vfs::Vfs* vfs_ = nullptr;
  const ro::vfs::ItemTable* items_ = nullptr;
  std::optional<ro::vfs::ItemTradeTable> table_;
  std::uint32_t now_ms_ = 0;
};

}  // namespace moonclient
