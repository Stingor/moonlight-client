#pragma once

#include <cstdint>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ro/net/connection.h"
#include "ro/render/item_icons.h"
#include "ro/sim/world_fwd.h"
#include "ro/ui/storage_window.h"
#include "ro/vfs/item_table.h"
#include "ro/vfs/item_words.h"
#include "ro/vfs/server_db.h"

#include "items/creator_names.h"
#include "items/item_subcategory.h"
#include "items/storage_alike.h"
#include "items/storage_cells_cache.h"
#include "items/storage_favorites.h"
#include "items/storage_tab_names.h"

namespace moonclient {

// CE QU'UNE IMAGE VOIT DU COFFRE : la session est-elle ouverte, et sur lequel.
struct StorageGlance {
  bool open = false;
  std::uint8_t shelf = ro::ui::kNoShelfOpen;
};

// LE FILTRE SE VIDE-T-IL ? Seulement quand le joueur ne le garde pas, et qu'un
// AUTRE coffre vient de s'ouvrir : une session qui commence, ou un coffre qui en
// remplace un autre sous la même session.
//
// ⚠ `before` EST L'IMAGE PRÉCÉDENTE, que la fenêtre porte encore au moment où
// l'on compose la suivante.
[[nodiscard]] constexpr bool StorageFilterResets(bool kept, StorageGlance before,
                                                 StorageGlance now) noexcept {
  if (kept || !now.open) {
    return false;
  }
  return !before.open || before.shelf != now.shelf;
}

// « TOUTES LES PARTITIONS » : aucune case n'est écartée pour sa partition.
inline constexpr int kEveryPartition = -1;

// L'ŒUF QUE L'ONGLET DES ŒUFS MONTRE : celui du Poring, le premier de la table
// et le plus reconnaissable.
inline constexpr std::uint32_t kPetEggTabIconItemId = 9001;

// LA PARTITION DONT LES CASES SE MONTRENT, ou `kEveryPartition`.
//
// 🔴 L'ONGLET DES FAVORIS MONTRE TOUT LE COFFRE (R5) : sa pastille compte tout
// le coffre, et un favori rangé ailleurs doit s'y voir.
//
// 🔴 UN FILTRE GARDÉ CHERCHE DANS TOUT LE COFFRE. Le joueur qui le garde d'un
// coffre à l'autre cherche un objet, pas un rangement : le borner à la partition
// active lui cacherait celui qu'il a rangé ailleurs. Le serveur rend une case
// par son numéro, quelle que soit la partition active.
[[nodiscard]] constexpr int ShownStoragePartition(bool partition_shelves, ro::ui::ItemTab tab,
                                                  bool filter_kept, std::string_view filter,
                                                  std::uint8_t active_partition) noexcept {
  if (!partition_shelves || tab == ro::ui::ItemTab::kFavorite) {
    return kEveryPartition;
  }
  if (filter_kept && !filter.empty()) {
    return kEveryPartition;
  }
  return static_cast<int>(active_partition);
}

// LE COFFRE DE L'IMAGE PRÉCÉDENTE, que chaque image compare au sien.
//
// 🔴 LE NUMÉRO DU COFFRE, JAMAIS L'ONGLET MONTRÉ. Quand les onglets sont les
// partitions, la fenêtre montre la partition active alors que le serveur
// annonce toujours le même coffre : comparer l'une à l'autre verrait un autre
// coffre s'ouvrir à chaque image, et viderait le filtre sous les doigts du
// joueur. Changer de partition ne change pas de coffre.
struct StorageFilterWatch {
  StorageGlance seen;

  [[nodiscard]] constexpr bool Resets(bool kept, StorageGlance now) noexcept {
    const bool resets = StorageFilterResets(kept, seen, now);
    seen = now;
    return resets;
  }
};

// LE COFFRE, VU DE LA PARTIE.
//
// ⚠ IL CROISE LES MÊMES QUATRE SOURCES QUE SES DEUX SŒURS, et de la même façon :
// c'est `BuildItemCells` qui le fait pour les trois. Ce qui lui est propre tient
// à ce qu'il est une SESSION — son ouverture, son nom et sa fermeture viennent
// du serveur, et rien ici ne les décide.
class StorageView {
 public:
  // LES NOMS DES FORGERONS, confiés une fois la description ouverte.
  void SeeCreators(CreatorNames creators) noexcept {
    creators_ = creators;
    cells_cache_.Forget();
  }

  StorageView(const ro::vfs::ItemTable* items, const ro::vfs::ItemWords* words,
              ro::render::ItemIcons* icons);

  // LA BASE DU SERVEUR, lue ou non : c'est elle qui dit les objets de quête
  // que le coffre tient encore. Son adresse ne bouge pas de la partie.
  void SeeServerDb(const ro::vfs::ServerDb* db) noexcept {
    server_db_ = db;
    cells_cache_.Forget();
  }

  // ⚠ `favorites` EST LA LISTE DU JOUEUR, et elle vit dans les réglages : c'est
  // là qu'on sait l'écrire. La vue ne fait que la LIRE — un onglet qui rangerait
  // lui-même aurait deux vérités à tenir d'accord avec le fichier.
  // ⚠ `sub_category` VIENT DE LA FENÊTRE, qui l'a écrit à l'image précédente :
  // c'est elle qui porte le combo, comme elle porte l'onglet.
  void Refresh(const ro::sim::World& world, ro::ui::ItemTab tab, std::string_view filter,
               const StorageFavorites* favorites, int sub_category,
               const StorageTabNames* tab_names);

  // LES OBJETS IDENTIQUES SE FONDENT-ILS en une ligne ? Réglage du joueur, lu
  // avant chaque `Refresh`. Voir `StorageAlikeGroups`.
  void GroupAlike(bool on) noexcept { group_alike_ = on; }

  // LE FILTRE SE VIDE-T-IL À CETTE IMAGE ? Voir `StorageFilterWatch`. Appelé
  // une fois par image, AVANT `Refresh`.
  //
  // ⚠ LE RÉGLAGE EST RETENU POUR `Refresh` : gardé, le filtre cherche dans
  // toutes les partitions. Voir `ShownStoragePartition`.
  [[nodiscard]] bool FilterResets(bool kept, StorageGlance now) noexcept {
    filter_kept_ = kept;
    return filter_watch_.Resets(kept, now);
  }

  // LES CASES DU SERVEUR QUE LA LIGNE `shown_slot` REGROUPE, la plus petite
  // d'abord ; vide quand elle n'en regroupe pas.
  [[nodiscard]] std::span<const std::uint16_t> AlikeSlots(std::uint16_t shown_slot) const {
    return alike_.SlotsOf(shown_slot);
  }

  [[nodiscard]] std::span<const ro::ui::InventoryCellView> cells() const noexcept { return cells_; }
  // LES COFFRES QU'ON PEUT OUVRIR, traduits pour la fenêtre. ⚠ REFAITS À CHAQUE
  // IMAGE : ce sont des vues sur ce que le monde porte, et la liste du monde
  // change à chaque ouverture.
  [[nodiscard]] std::span<const ro::ui::StorageShelfView> shelves() const noexcept {
    return shelves_;
  }
  // L'ONGLET OUVERT : le coffre du serveur, ou la partition affichée quand les
  // onglets sont des partitions.
  [[nodiscard]] std::uint8_t open_shelf() const noexcept { return open_shelf_; }
  // LES ONGLETS SONT-ILS LES PARTITIONS DU COFFRE ? Vrai quand le serveur les
  // sert (règle `kStoragePartitionMax`) et n'annonce plus qu'un coffre — le
  // sien, pas celui de la guilde. ⚠ Le coffre de guilde n'en a pas.
  [[nodiscard]] bool partition_shelves() const noexcept { return partition_shelves_; }
  // LA TABLE MONTRE-T-ELLE PLUSIEURS PARTITIONS ? Voir
  // `ro::ui::StorageWindowView::partition_column`.
  [[nodiscard]] bool partition_column() const noexcept { return partition_column_; }
  // LE BANC : le raw puis les partitions, avec ce qu'elles portent ; vide quand
  // le serveur ne sert pas le gestionnaire. Et son dernier refus, traduit.
  [[nodiscard]] std::span<const ro::ui::StoragePartitionRow> bench_rows() const noexcept {
    return bench_rows_;
  }
  [[nodiscard]] std::string_view bench_refusal() const noexcept { return bench_refusal_; }
  // LA PASTILLE DE L'ONGLET DES FAVORIS : une pile vient de devenir favorite et
  // l'onglet n'a pas été ouvert depuis.
  [[nodiscard]] bool favorite_badge() const noexcept { return favorite_badge_; }
  // LA REPRISE DES FAVORIS LOCAUX : vrai la première fois seulement, une fois par
  // partie, pour que `app` l'envoie dès que le serveur dit les garder (lot 5, F1).
  [[nodiscard]] bool TakeFavoriteImportTurn() noexcept {
    return !std::exchange(favorite_import_done_, true);
  }
  // LES OBJETS DONT UNE PILE EST FAVORITE, quand le serveur les garde : la vente
  // au PNJ s'en sert pour ne pas vendre ce qu'on garde.
  [[nodiscard]] const std::set<std::uint32_t>& served_favorite_ids() const noexcept {
    return served_favorite_ids_;
  }
  [[nodiscard]] ro::ui::StorageTally tally() const noexcept { return tally_; }
  // L'icône de l'onglet des œufs, vide quand l'installation ne l'a pas, et la
  // même éteinte pour l'onglet au repos.
  [[nodiscard]] ro::ui::SkinImage pet_egg_tab_icon() const noexcept { return pet_egg_tab_icon_; }
  [[nodiscard]] ro::ui::SkinImage pet_egg_tab_icon_idle() const noexcept {
    return pet_egg_tab_icon_idle_;
  }
  // L'ONGLET « QUÊTE » : vrai tant que le coffre tient un objet que la base du
  // serveur marque, et faux tant qu'elle n'est pas lue. Ses deux icônes, vides
  // sans lui.
  [[nodiscard]] bool quest_tab() const noexcept { return quest_tab_; }
  [[nodiscard]] ro::ui::SkinImage quest_tab_icon() const noexcept { return quest_tab_icon_; }
  [[nodiscard]] ro::ui::SkinImage quest_tab_icon_idle() const noexcept {
    return quest_tab_icon_idle_;
  }
  // LES SOUS-TYPES PRÉSENTS sous l'onglet courant, triés par clé. ⚠ REFAITS À
  // CHAQUE CHANGEMENT DE LANGUE : leurs libellés sont traduits, et un texte
  // traduit ne survit pas au catalogue qui l'a donné.
  [[nodiscard]] std::span<const ro::ui::StorageSubCategoryView> sub_categories() const noexcept {
    return sub_views_;
  }
  [[nodiscard]] std::string_view name() const noexcept { return name_; }
  // Ce que la fenêtre a demandé de basculer, zéro si rien : `app` bascule et
  // écrit, parce que c'est lui qui possède le fichier.

  // ⚠ ÉMET ET S'ARRÊTE LÀ, comme les deux autres. Et la fermeture en fait
  // partie : c'est un verbe du serveur, pas un geste d'affichage.
  void Apply(const ro::ui::StorageWindowAction& asked, ro::net::Connection& link,
             const ro::sim::World& world);

  // OUVRIR OU REFERMER LA SESSION, selon celle en cours.
  //
  // 🔴 DEUX CHEMINS D'OUVERTURE, ET LE SECOND EST UN REPLI. rAthena n'expose
  // l'ouverture d'un coffre par AUCUN paquet — un script de PNJ, ou « @storage »
  // tapé dans la conversation —, et le client d'origine ne sait pas l'ouvrir
  // non plus : il attend qu'on le lui ouvre. Moonlight a ajouté `CZ 0x0F1D`, et
  // c'est par lui qu'on passe DÈS QUE LE SERVEUR A DIT SES COFFRES : il
  // BASCULE, là où les commandes referment quand un coffre est déjà ouvert.
  //
  // ⚠ LA COMMANDE RESTE POUR QUI NE LES A PAS DITS — un serveur sans cette
  // extension, ou une liste qui n'est pas encore arrivée. La fermeture, elle,
  // a son paquet depuis toujours.
  void ToggleSession(ro::net::Connection& link, const ro::sim::World& world);

 private:
  // Les cases, leurs sous-types, leurs valeurs et le compte : tout ce que la
  // porte `cells_cache_` garde d'une image à l'autre.
  void ComposeCells(const ro::sim::World& world, ro::ui::ItemTab tab, std::string_view filter,
                    int sub_category, int partition);
  // Les onglets quand ce sont des partitions : 0 (« non classé ») jusqu'au
  // plafond du serveur, avec les noms et icônes du joueur par numéro.
  void ShelvePartitions(const ro::sim::World& world, const StorageTabNames* tab_names);
  // La pastille des favoris et la liste des objets favoris servis.
  void NoteFavorites(const ro::sim::World& world, ro::ui::ItemTab tab);

  // ⚠ UN POINTEUR ET NON UNE COPIE : la liste est écrite ailleurs — au clic
  // suivant — et une copie montrerait l'étoile d'avant jusqu'au prochain
  // rafraîchissement.
  const StorageFavorites* favorites_ = nullptr;
  std::vector<ro::ui::StorageSubCategoryView> sub_views_;
  const ro::vfs::ItemTable* items_;
  const ro::vfs::ItemWords* words_;
  CreatorNames creators_;
  ro::render::ItemIcons* icons_;

  // 🔴 LES CASES, LEURS NOMS, LES SOUS-TYPES ET LE COMPTE NE SE REFONT QUE
  // QUAND CE QU'ILS LISENT A CHANGÉ : un coffre de milliers d'objets coûterait
  // sinon des millisecondes par image. `cells_cache_` en tient la porte.
  StorageCellsCache cells_cache_;
  bool group_alike_ = false;
  StorageFilterWatch filter_watch_;
  bool filter_kept_ = false;
  StorageAlikeGroups alike_;
  // Les forgerons que la dernière composition n'a pas su nommer : leur demande
  // se répète à chaque image, comme quand tout se recomposait.
  std::vector<std::uint32_t> creators_pending_;
  std::vector<std::string> names_;
  std::vector<ro::ui::StorageShelfView> shelves_;
  // Les noms par défaut des partitions — « Non classé », « Partition 3 » —, que
  // les onglets regardent : `StorageShelfView::name` n'est qu'une vue.
  std::vector<std::string> partition_names_;
  std::uint8_t open_shelf_ = ro::ui::kNoShelfOpen;
  bool partition_shelves_ = false;
  bool partition_column_ = false;
  std::vector<ro::ui::StoragePartitionRow> bench_rows_;
  // La pastille : le nombre de piles favorites à l'image d'avant, et si le coffre
  // était ouvert. ⚠ UNE OUVERTURE NE L'ALLUME PAS, seul un ajout le fait.
  int favorite_piles_seen_ = 0;
  bool favorite_watch_armed_ = false;
  bool favorite_badge_ = false;
  bool favorite_import_done_ = false;
  std::set<std::uint32_t> served_favorite_ids_;
  std::string bench_refusal_;
  // Le compte de réponses du gestionnaire déjà lu : un refus se dit une fois.
  std::uint32_t bench_answers_seen_ = 0;
  std::vector<ro::ui::InventoryCellView> cells_;
  ro::ui::StorageTally tally_;
  ro::ui::SkinImage pet_egg_tab_icon_;
  ro::ui::SkinImage pet_egg_tab_icon_idle_;
  const ro::vfs::ServerDb* server_db_ = nullptr;
  bool quest_tab_ = false;
  ro::ui::SkinImage quest_tab_icon_;
  ro::ui::SkinImage quest_tab_icon_idle_;
  std::string name_;
};

}  // namespace moonclient
