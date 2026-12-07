#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "ro/render/item_icons.h"
#include "ro/render/title_table.h"
#include "ro/sim/armory.h"
#include "ro/sim/character_ledger.h"
#include "ro/sim/hat_effect_items.h"
#include "ro/sim/inventory.h"
#include "ro/ui/armory_window.h"
#include "ro/ui/skin_art.h"
#include "ro/vfs/achievement_catalog.h"
#include "ro/vfs/item_table.h"
#include "ro/vfs/item_trade_rules.h"
#include "ro/vfs/item_words.h"
#include "ro/vfs/job_names.h"
#include "ro/vfs/random_option_names.h"
#include "ro/vfs/server_db.h"

namespace moonclient {

// LES PIÈCES DE L'ARMURERIE, TELLES QUE LA FENÊTRE LES MONTRE : composées
// depuis l'état de `sim` et le sac du personnage connecté.

// Ce que la composition lit de l'installation. ⚠ DES POINTEURS : chacun peut
// manquer, et la pièce se montre alors avec moins — un nom de repli, sans
// icône, des options par leur numéro.
struct ArmoryTables {
  const ro::vfs::ItemTable* items = nullptr;
  const ro::vfs::ItemWords* words = nullptr;
  ro::render::ItemIcons* icons = nullptr;
  const ro::vfs::RandomOptionNames* option_names = nullptr;
  // Le job pour lequel un set est fait.
  const ro::vfs::JobNames* jobs = nullptr;
  // LA BASE DU SERVEUR, lue ou non : c'est elle qui dit qu'une arme prend les
  // deux mains.
  const ro::vfs::ServerDb* server_db = nullptr;
  // LES PALIERS DE LA COLLECTION DE LOOKS : la base des succès, les titres qui
  // les nomment, et les succès du groupe des looks (`kArmoryLookAchievementIds`
  // dans le jeu). Voir `items/armory_look_tiers.h`.
  const ro::vfs::AchievementCatalog* achievements = nullptr;
  const ro::render::TitleTable* titles = nullptr;
  std::span<const std::uint32_t> look_achievements;
  // LES INTERDICTIONS DE L'ITEM_DB, par objet, et le niveau de groupe du
  // compte, qui y passe outre : un objet que le storage refuse, l'armurerie le
  // refuse aussi. Vide : rien ne se refuse d'avance.
  std::function<const ro::vfs::ItemTradeRules*(std::uint32_t item_id)> trade_rules;
  std::uint8_t group_level = 0;
  // LE JEU D'ÉQUIPEMENT DE RECHANGE du personnage : l'armurerie refuse ce qui
  // y est inscrit.
  std::span<const ro::sim::EquipSwitchPiece> equip_switch;
  // LES OBJETS QUI SE MONTRENT PAR UN EFFET DE CHAPEAU, tels que le serveur les
  // donne : le pantin d'un look les porte. Vide : aucun look n'a d'effet.
  const ro::sim::HatEffectItems* hat_effects = nullptr;
};

// LES ICÔNES QUE LES VUES POSENT : la génération du cache qui les tient, et
// la lecture d'une icône.
//
// 🔴 UN SKIN QUI CHANGE DÉTRUIT LES TEXTURES (`ItemIcons::Clear`) : une vue
// qui garderait son image montrerait une texture morte. Une génération
// nouvelle efface donc les icônes posées, qui se relisent à mesure qu'on les
// voit.
struct ArmoryIcons {
  std::uint64_t generation = 0;
  // Vide : aucune icône ne se lit, mais une génération nouvelle efface
  // quand même les anciennes.
  std::function<ro::ui::SkinImage(std::uint32_t item_id)> read;
};

// Celles du cache du jeu ; aucune sans lui.
[[nodiscard]] ArmoryIcons ArmoryIconsOf(ro::render::ItemIcons* icons);

// LE NOM COMPOSÉ D'UNE PIÈCE — raffinement, grade, emplacements —, ou un
// repli qui dit au moins son identifiant.
[[nodiscard]] std::string ArmoryPieceName(const ro::sim::InventoryItem& item,
                                          const ArmoryTables& tables);

// LA FAMILLE D'UNE PIÈCE, d'après où elle se porte. Un costume est un costume
// quel que soit l'étage qu'il coiffe ; une arme à deux mains est une arme.
[[nodiscard]] ro::ui::ArmoryFamily ArmoryFamilyOf(std::uint32_t wearable_at) noexcept;

// L'OBJET PREND-IL LES DEUX MAINS ? Sa fiche de la base du serveur le dit,
// par l'emplacement des deux mains, pour tout porteur. ⚠ PAS LE MASQUE QUE LE SERVEUR ENVOIE : il
// le compose selon le personnage, et la dague d'un métier à deux armes y
// déclare les deux mains. Faux tant que la base n'est pas lue, et pour un
// objet qu'elle ignore : la fenêtre ne prétend rien qu'elle ne sait.
[[nodiscard]] bool ArmoryTwoHanded(const ro::vfs::ServerDb* db, std::uint32_t item_id);

// LES PLACES D'UN SET QU'UNE PIÈCE PEUT TENIR, un bit au rang de chaque place.
struct ArmorySetPlaces {
  std::uint16_t general = 0;
  std::uint16_t costume = 0;
};

// LES PLACES QUE LA FENÊTRE OFFRE : à l'étage Général, une place par
// emplacement de l'objet, le rang d'une place étant celui de son bit ; à
// l'étage Costume, les trois coiffes et la cape costume. Une arme tient la
// main droite, et la gauche si elle n'est pas à deux mains — d'après
// `two_handed`, jamais d'après la main gauche du masque, qu'un métier à deux
// armes déclare pour une dague.
//
// ⚠ PLUS PRUDENT QUE LE SERVEUR POUR L'ARME À DEUX MAINS : sa fiche porte les
// deux mains, et il l'accepte aussi à la place du bouclier. Mais il enfile
// les pièces d'un set une à une, sans rien refuser : avec une autre arme à
// la place de l'arme, la seconde enfilée retirerait la première. Posée à la
// place de l'arme, l'arme à deux mains tient déjà celle du bouclier.
[[nodiscard]] ArmorySetPlaces ArmorySetPlacesOf(std::uint32_t wearable_at,
                                                bool two_handed) noexcept;

// LES PIÈCES « SUR MOI », RETROUVÉES DANS LE SAC : une entrée par pièce, au
// même rang, nulle pour une pièce qui n'est pas sur moi ou que le sac n'a plus.
//
// ⚠ LA PLACE QUE TIENT `sim::Armory` EST UNE PHOTO prise à l'envoi : le sac a pu
// bouger depuis. Elle sert si l'objet qui s'y trouve est bien le même —
// identifiant, raffinement, grade, cards et options ; sinon on cherche ailleurs
// dans le sac un objet identique.
//
// 🔴 UN OBJET DU SAC NE RÉPOND QUE D'UNE PIÈCE. Deux exemplaires identiques ne
// se distinguent pas, mais ils se comptent : chaque pièce prend d'abord sa
// photo, puis un objet identique que nulle autre n'a pris. Sans quoi la pièce
// jetée se dirait « Équipée » par l'exemplaire que porte sa jumelle.
[[nodiscard]] std::vector<const ro::sim::InventoryItem*> ArmoryPiecesInBag(
    std::span<const ro::sim::ArmoryPiece> pieces, const ro::sim::Inventory& bag);

// LE MÊME EXEMPLAIRE, à ce que le client en voit : identifiant, raffinement,
// grade, cards et options.
[[nodiscard]] bool ArmorySameItem(const ro::sim::InventoryItem& left,
                                  const ro::sim::InventoryItem& right) noexcept;

// L'ARMURERIE PRENDRAIT-ELLE CET OBJET DU SAC ? Ce que le client sait juger de
// la règle du serveur : une pièce d'équipement, seule, non louée, hors de
// l'équipement d'ombre et des munitions — portée ou non, favorite ou non. Le
// serveur juge le reste : une pièce liée, ce que le storage refuse.
[[nodiscard]] bool ArmoryTakes(const ro::sim::InventoryItem& item) noexcept;

// ET DANS « RANGER L'ÉQUIPEMENT NON PORTÉ » ? La même, ni portée ni favorite :
// le serveur laisse les favorites au sac, qui se rangent à la main.
[[nodiscard]] bool ArmoryTakesUnworn(const ro::sim::InventoryItem& item) noexcept;

class ArmoryPieceViews {
 public:
  // Recompose les vues quand l'une de leurs sources a changé : les pièces,
  // les commandes en vol, le sac, la langue ou les tables. Vrai si elles ont
  // été refaites.
  //
  // ⚠ ELLE NE LIT AUCUNE ICÔNE DE PIÈCE : une pièce ne reprend que celle déjà lue pour
  // son objet. Lire celles de trois mille pièces à l'ouverture gèlerait le jeu
  // plusieurs centaines de millisecondes ; `LoadIcons` lit celles qu'on voit.
  // Les objets du sac, une centaine au plus, lisent la leur.
  bool Refresh(const ro::sim::Armory& armory, const ro::sim::Inventory& bag,
               const ArmoryTables& tables);

  // LES ICÔNES DES PIÈCES DESSINÉES, lues si elles ne l'ont pas été. `drawn` :
  // `ArmoryWindowState::pieces_drawn`. Une pièce qui paraît montre la sienne à
  // l'image suivante.
  void LoadIcons(std::span<const std::uint32_t> drawn, const ArmoryIcons& icons);

  // ⚠ DES VUES SUR CETTE COMPOSITION : elles valent jusqu'au prochain
  // `Refresh` qui recompose.
  [[nodiscard]] std::span<const ro::ui::ArmoryPieceView> pieces() const noexcept { return views_; }
  // LES OBJETS DU SAC QUI NE SONT PAS ENCORE DES PIÈCES, que l'armurerie
  // pourrait prendre, location comprise : voir `ArmoryView::bag_items`.
  [[nodiscard]] std::span<const ro::ui::ArmoryPieceView> bag_items() const noexcept {
    return bag_views_;
  }
  // LES PLACES DU SAC DONT L'OBJET, SANS LIGNE, BUTERAIT SUR LE PLAFOND DE SON
  // ÉTAGÈRE, par ordre croissant : voir `ArmoryView::shelf_full_slots`.
  [[nodiscard]] std::span<const std::uint16_t> shelf_full_slots() const noexcept {
    return shelf_full_slots_;
  }
  // CE QUE « RANGER L'ÉQUIPEMENT NON PORTÉ » RANGERAIT : les pièces sur moi qui
  // reviennent, puis, sur chaque étagère, les objets neufs tant qu'il reste de
  // la place.
  [[nodiscard]] int unworn_count() const noexcept { return unworn_count_; }
  // LES COSTUMES DE CE LOT, par place du sac croissante : voir
  // `ArmoryView::unworn_costume_slots`.
  [[nodiscard]] std::span<const std::uint16_t> unworn_costume_slots() const noexcept {
    return unworn_costume_slots_;
  }
  // CE QUE LE PLAFOND DE CHAQUE ÉTAGÈRE LAISSERAIT AU SAC : les objets neufs,
  // ni portés ni favoris, au-delà de sa place.
  [[nodiscard]] const std::array<int, ro::sim::kArmoryShelfCount>& unworn_left() const noexcept {
    return unworn_left_;
  }
  // CHANGE À CHAQUE RECOMPOSITION : c'est ce qui refait les filtres et les tris
  // de la fenêtre.
  [[nodiscard]] std::uint32_t revision() const noexcept { return revision_; }

  // Oublie tout : la prochaine composition se fera.
  void Forget() noexcept { composed_ = false; }

 private:
  // Une génération d'icônes nouvelle efface celles qui sont posées.
  void FollowIcons(std::uint64_t icons_generation);
  // Les places refusées faute de place, et le compte du non porté. `in_bag` :
  // les pièces sur moi retrouvées dans le sac, au rang de `pieces` ; `loose` :
  // les objets sans ligne ; `room` : la place de chaque étagère.
  void JudgeShelves(std::span<const ro::sim::ArmoryPiece> pieces,
                    std::span<const ro::sim::InventoryItem* const> in_bag,
                    std::span<const ro::sim::InventoryItem* const> loose,
                    const std::array<int, ro::sim::kArmoryShelfCount>& room);
  // La vue d'un objet du sac, ses textes mis à part.
  static void ComposeBagItem(const ro::sim::InventoryItem& item, const ro::sim::Armory& armory,
                             const ArmoryTables& tables, ro::ui::ArmoryPieceView& view);

  // Ce qui a produit la dernière composition.
  struct Sources {
    std::uint32_t pieces = 0;
    std::uint32_t orders = 0;
    std::uint32_t bag = 0;
    std::size_t language = 0;
    const ro::vfs::ItemTable* items = nullptr;
    const ro::vfs::RandomOptionNames* option_names = nullptr;
    // La base du serveur lue : les deux mains s'y lisent.
    bool server_db_known = false;
    // Les interdictions de l'item_db, et le niveau qui y passe outre.
    bool trade_rules_known = false;
    std::uint8_t group_level = 0;
    // Les places du sac inscrites au jeu de rechange.
    std::vector<std::uint16_t> equip_switch_slots;
    // LA GÉNÉRATION DES ICÔNES : les objets du sac relisent la leur.
    std::uint64_t icons_generation = 0;
    bool operator==(const Sources&) const = default;
  };

  std::vector<ro::ui::ArmoryPieceView> views_;
  std::vector<ro::ui::ArmoryPieceView> bag_views_;
  std::vector<std::uint16_t> shelf_full_slots_;
  // LES OBJETS SANS LIGNE QUI SONT PEUT-ÊTRE UNE PIÈCE SORTIE, modifiée hors de
  // l'armurerie : la sorte d'une pièce sur moi que le sac ne retrouve plus. Le
  // serveur les reconnaîtra ; aucun plafond ne les retient ici. Triées.
  std::vector<std::uint16_t> returning_slots_;
  int unworn_count_ = 0;
  std::vector<std::uint16_t> unworn_costume_slots_;
  std::array<int, ro::sim::kArmoryShelfCount> unworn_left_{};
  // LES TEXTES QUE LES VUES REGARDENT. ⚠ ÉCRITS EN ENTIER AVANT QU'AUCUNE VUE
  // NE S'Y POSE : une chaîne courte vit dans son objet, et un vecteur qui
  // s'agrandit la déplacerait sous la vue.
  std::vector<std::string> names_;
  std::vector<std::string> card_texts_;
  std::vector<std::string> option_texts_;
  std::vector<std::string_view> card_views_;
  std::vector<std::string_view> option_views_;
  // LES SETS QUI CITENT CHAQUE PIÈCE, par numéro de pièce puis de set.
  std::vector<std::uint16_t> set_nos_;
  // LES OBJETS DONT L'ICÔNE A ÉTÉ LUE : une composition les reprend sans rien
  // relire.
  std::unordered_set<std::uint32_t> icons_read_;
  std::uint64_t icons_generation_ = 0;
  Sources sources_;
  bool composed_ = false;
  std::uint32_t revision_ = 0;
};

}  // namespace moonclient
