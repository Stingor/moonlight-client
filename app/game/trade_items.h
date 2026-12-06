#pragma once

#include <cstdint>
#include <string>

#include "ro/net/connection.h"
#include "ro/render/game_images.h"
#include "ro/render/item_icons.h"
#include "ro/sim/banned_words.h"
#include "ro/sim/command_settings.h"
#include "ro/sim/inventory.h"
#include "ro/sim/world_fwd.h"
#include "ro/ui/skin_art.h"
#include "ro/vfs/item_properties.h"
#include "ro/vfs/item_table.h"
#include "ro/vfs/item_words.h"
#include "ro/vfs/random_option_names.h"
#include "ro/vfs/server_db.h"

#include "items/creator_names.h"
#include "items/item_move_refusal.h"
#include "items/storage_favorites.h"

namespace moonclient {

// LES OBJETS DES COMMERCES, VUS DE L'ÉCRAN : leur icône et leur nom.
//
// Boutique de PNJ, échoppes, troc : chacun montre des objets qu'il ne possède
// pas toujours, et que le fil ne nomme jamais — un identifiant, un
// raffinement, des cartes. Le nom se COMPOSE avec les mots de l'installation,
// comme dans le sac ; ce petit atelier est ce qui garde les quatre fenêtres
// d'accord entre elles et avec le sac.
//
// Tout est facultatif : sans table, « #id » ; sans icônes, une case vide.
class TradeItems {
 public:
  void See(const ro::vfs::ItemTable* items, ro::render::ItemIcons* icons,
           const ro::vfs::ItemWords* words) noexcept;

  [[nodiscard]] ro::ui::SkinImage IconOf(std::uint32_t item_id) const;

  // Le nom d'un objet qu'on n'a pas en main : celui de la table, avec ses
  // emplacements de cartes, comme un catalogue le montre.
  [[nodiscard]] std::string NameOf(std::uint32_t item_id) const;

  // Le nom d'un objet TENU — le sien ou celui d'un autre joueur — : raffinement,
  // cartes, forge, grade compris. `creators` pose le nom du forgeron quand il
  // est connu.
  [[nodiscard]] std::string NameOf(const ro::sim::InventoryItem& item,
                                   const CreatorNames& creators) const;

  // Combien de cartes la pièce peut recevoir, d'après la table du client.
  [[nodiscard]] int CardSlotsOf(std::uint32_t item_id) const;

  // La table des objets du client, nulle sans installation.
  [[nodiscard]] const ro::vfs::ItemTable* table() const noexcept { return items_; }

 private:
  const ro::vfs::ItemTable* items_ = nullptr;
  ro::render::ItemIcons* icons_ = nullptr;
  const ro::vfs::ItemWords* words_ = nullptr;
};

// L'emblème du grade, pris dans l'habillage de l'installation ; vide sans
// grade, sans images, ou quand l'installation ne l'a pas.
[[nodiscard]] ro::ui::SkinImage GradeBadgeOf(std::uint8_t grade, ro::render::GameImages* images);

class ItemEnchantBook;
class ItemReformBook;
class LaphineBook;

// LES TABLES DES ATELIERS : ce que le Laphine accepte, ce que la réforme change et
// ce que l'enchantement pose. Chacune peut manquer.
struct ItemBooks {
  const LaphineBook* laphine = nullptr;
  const ItemReformBook* reform = nullptr;
  const ItemEnchantBook* enchant = nullptr;
};

// CE QU'UN ÉTAGE DE COMMERCE REÇOIT À CHAQUE IMAGE : le fil, le monde, les mots
// du jeu, les forgerons connus, l'atelier des noms, et le verrou de vente des
// favoris — un réglage du joueur, que le serveur ne connaît pas.
//
// ⚠ PASSÉ PAR RÉFÉRENCES, et ne vit que le temps de l'appel : l'étage ne
// retient rien de ce qu'il ne possède pas.
struct TradeContext {
  ro::net::Connection& link;
  ro::sim::World& world;
  const ro::vfs::ItemWords& words;
  const CreatorNames& creators;
  const TradeItems& items;
  bool sell_locked = false;
  std::uint32_t now_ms = 0;
  // Les réglages de commande du serveur (`@sellstuff`, `@sellitem`…), qui
  // décident de ce que la liste de vente d'un PNJ montre. Nul hors partie.
  const ro::sim::CommandSettings* commands = nullptr;
  // Les propriétés d'item du serveur. Nulles, ou inconnues faute de table : le
  // poids d'un achat et le drapeau de buying store ne se jugent pas, et le
  // serveur reste seul à les refuser.
  const ro::vfs::ItemProperties* item_properties = nullptr;
  // LA BASE DU SERVEUR, lue ou non : elle nomme le type d'un objet à vendre.
  // Nulle, ou pas encore lue : la famille que le client connaît en tient lieu.
  const ro::vfs::ServerDb* server_db = nullptr;
  // LES MOTS INTERDITS : le titre d'une échoppe qui en porte un ne part pas.
  // Nuls : rien n'est éprouvé.
  const ro::sim::BannedWords* banned = nullptr;
  // Les images d'interface de l'installation, que la recherche d'échoppes
  // pose sur les icônes. Nulles : aucune ne se pose.
  ro::render::GameImages* images = nullptr;
  // CE QUE LE LAPHINE ACCEPTE. Nul : ses fenêtres se referment aussitôt.
  const LaphineBook* laphine_book = nullptr;
  // Les libellés des options aléatoires. Nuls : une option s'écrit par son
  // numéro.
  const ro::vfs::RandomOptionNames* random_option_names = nullptr;
  // CE QUE LA RÉFORME CHANGE. Nul : ses fenêtres se referment aussitôt.
  const ItemReformBook* item_reform_book = nullptr;
  // CE QUE L'ENCHANTEMENT POSE. Nul : ses fenêtres se referment aussitôt.
  const ItemEnchantBook* item_enchant_book = nullptr;
  // LES ÉTOILES DU COFFRE, que la boutique d'un PNJ peut taire à la vente. Nulles :
  // rien ne se tait.
  const StorageFavorites* storage_favorites = nullptr;
  // LES GESTES QUE LE SERVEUR REFUSERA, dits d'avance. Nuls : il jugera seul.
  ItemMoveRefusals* move_refusals = nullptr;
};

// Les couleurs des lignes de conversation, celles des commerces : cyan pour ce
// qui a réussi, rouge pour ce qui a échoué ; l'orangé des mises en garde du
// client lui-même.
inline constexpr std::uint32_t kTradeSucceededColor = 0x00FFFF;
inline constexpr std::uint32_t kTradeFailedColor = 0xFF0000;
inline constexpr std::uint32_t kTradeWarningColor = 0xFFAA00;

// CE QU'UN COMMERCE DIT : une ligne du serveur dans la conversation, à l'heure
// de l'image et dans sa couleur. Un texte vide ne dit rien.
void Say(const TradeContext& context, std::string text, std::uint32_t color);

}  // namespace moonclient
