#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "ro/core/error.h"
#include "ro/vfs/vfs.h"

namespace ro::vfs {

// ── CE QUE LE SERVEUR INTERDIT DE FAIRE D'UN OBJET ──────────────────────────
//
// Le champ `Trade` de l'item_db, lu dans la même table que la fenêtre « Base de
// données » (`kServerItemDbPath`), mais SEUL : ni script, ni prix, ni monstres.
// Le client s'en sert pour refuser un geste que le serveur refuserait, et pour
// dire POURQUOI là où le serveur ne dit que « non ».
//
// 🔴 LE SERVEUR RESTE JUGE. Une règle absente ou une table absente ne refuse
// rien : la demande part, et sa réponse fait foi.

// Le niveau de groupe à partir duquel un compte passe outre, sans `Override`
// écrit (`gm_lv_trade_override`).
inline constexpr std::uint8_t kTradeOverrideDefault = 100;

struct ItemTradeRules {
  std::uint32_t item_id = 0;
  // Un compte de ce niveau de groupe ou plus ignore toutes les interdictions.
  std::uint16_t override_group_level = kTradeOverrideDefault;
  bool no_drop = false;
  bool no_trade = false;
  // L'échange reste permis avec le conjoint.
  bool trade_partner = false;
  bool no_sell = false;
  bool no_cart = false;
  bool no_storage = false;
  bool no_guild_storage = false;
  bool no_mail = false;
  bool no_auction = false;

  // L'interdiction vaut-elle pour ce compte ?
  [[nodiscard]] bool Binds(std::uint8_t group_level) const noexcept {
    return group_level < override_group_level;
  }

  // 🔴 UN OBJET DE QUÊTE : rien ne le fait sortir du sac, sinon l'usage que la
  // quête en fait — ou la revente à un PNJ, quand elle n'est pas interdite
  // aussi. Le serveur ne le dit nulle part ; c'est la réunion des sept
  // interdictions qui le dit.
  [[nodiscard]] bool BoundToBag() const noexcept {
    return no_drop && no_trade && no_cart && no_storage && no_guild_storage && no_mail &&
           no_auction;
  }
};

// Les règles des objets qui en portent au moins une, rangées par identifiant.
class ItemTradeTable {
 public:
  ItemTradeTable() = default;
  explicit ItemTradeTable(std::vector<ItemTradeRules> rules);

  // Nul pour un objet sans interdiction, ou une table absente.
  [[nodiscard]] const ItemTradeRules* Find(std::uint32_t item_id) const;
  [[nodiscard]] std::size_t size() const noexcept { return rules_.size(); }

 private:
  std::vector<ItemTradeRules> rules_;
};

// Lit le texte de l'item_db. Un texte vide rend une table vide.
[[nodiscard]] core::Result<ItemTradeTable> ParseItemTradeRules(std::string_view item_db_text);

// Lit la table de l'installation. Absente, une table vide : rien n'est refusé.
[[nodiscard]] core::Result<ItemTradeTable> ReadItemTradeRules(Vfs& vfs);

}  // namespace ro::vfs
