#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "ro/sim/armory_looks.h"
#include "ro/ui/armory_look_model.h"

#include "items/armory_look_effects.h"
#include "items/armory_look_pieces.h"
#include "items/armory_look_vignettes.h"
#include "items/armory_piece_views.h"

namespace moonclient {

// LE SPRITE D'UN LOOK DE LA LISTE, tel que le cache des pantins le désigne. Un
// look sans sprite désigne le corps seul, qu'il soit coiffe ou cape.
[[nodiscard]] ArmoryLookSprite ArmoryLookSpriteOf(const ro::sim::ArmoryLook& look) noexcept;

// L'EFFET DE CHAPEAU QUE PORTE L'OBJET D'UN LOOK, zéro pour aucun.
[[nodiscard]] ro::sim::HatEffectId ArmoryLookEffectOf(std::uint32_t item_id,
                                                      const ArmoryTables& tables);

// LE SPRITE QU'UN OBJET DONNE PORTÉ : celui de la base du serveur, que le
// catalogue des looks compte ; à défaut, l'apparence de la table du client.
[[nodiscard]] ArmoryItemSprite ArmoryItemSpriteOf(const ArmoryTables& tables);

// LE NOM D'UN LOOK : celui de l'objet qui le représente, sans son préfixe
// « Costume », ou un repli qui dit au moins son identifiant.
[[nodiscard]] std::string ArmoryLookName(std::uint32_t item_id, const ArmoryTables& tables);

// LA PLACE DU FIL D'UNE PLACE DE LA GARDE-ROBE, et l'inverse.
[[nodiscard]] ro::sim::ArmoryLookPlace ArmoryLookPlaceOf(
    ro::ui::ArmoryWardrobePlace place) noexcept;
[[nodiscard]] ro::ui::ArmoryWardrobePlace ArmoryWardrobePlaceOf(
    ro::sim::ArmoryLookPlace place) noexcept;

// LES VUES DES LOOKS, composées depuis la collection de `sim`.
//
// ⚠ ELLES SE RECOMPOSENT QUAND LA LISTE CHANGE, pas à chaque image : près de
// trois mille noms à chercher. Les images, elles, se posent à chaque image.
class ArmoryLookViews {
 public:
  // Les icônes des looks sans sprite lues par image : une centaine en tout,
  // lues peu à peu plutôt que d'un coup.
  static constexpr std::size_t kIconsPerFrame = 8;

  // Recompose si la liste a changé, ou si la table des objets ou celle des
  // effets de chapeau est arrivée ou a changé.
  void Refresh(const ro::sim::ArmoryLooks& looks, const ArmoryTables& tables);

  // LES IMAGES DE L'IMAGE : le pantin de chaque look dessiné à l'image
  // précédente (`drawn`, par objet), tel que le cache le tient, et le rappel
  // de son effet de chapeau ; l'icône des looks sans sprite, qui ne se libère
  // jamais.
  //
  // 🔴 LE PANTIN D'UN LOOK QUI N'EST PLUS DESSINÉ S'EFFACE de sa vue : le cache
  // a pu libérer sa toile, et une vue qui garderait son image montrerait une
  // texture morte le jour où le look revient à l'écran.
  void Dress(const ArmoryLookVignettes& vignettes, const ArmoryLookEffects& effects,
             std::span<const std::uint32_t> drawn, const ArmoryIcons& icons);

  // LA PIÈCE QUI PORTE CHAQUE LOOK, après `Refresh` : refaite quand la liste
  // des looks ou celle des pièces (`pieces_revision`) change. Voir
  // `ArmoryLookPiecesOf`.
  void JoinPieces(const ro::sim::ArmoryLooks& looks,
                  std::span<const ro::ui::ArmoryPieceView> pieces, std::uint32_t pieces_revision,
                  const ArmoryItemSprite& sprite_of);

  void Forget();

  // Par objet croissant, comme la liste.
  [[nodiscard]] std::span<const ro::ui::ArmoryLookView> looks() const noexcept { return views_; }
  // CE QUE TIENT CHAQUE PLACE DE LA GARDE-ROBE, recomposé avec les vues.
  [[nodiscard]] const std::array<ro::ui::ArmoryWornView, ro::ui::kArmoryWardrobePlaceCount>& worn()
      const noexcept {
    return worn_;
  }
  // CHANGE À CHAQUE RECOMPOSITION, jamais quand une image se pose.
  [[nodiscard]] std::uint32_t revision() const noexcept { return revision_; }

 private:
  // Une génération d'icônes nouvelle efface celles qui sont posées.
  void FollowIcons(std::uint64_t icons_generation);
  // L'état porté, sur les vues et dans `worn_`.
  void ComposeWorn(const ro::sim::ArmoryLooks& looks, const ArmoryTables& tables);

  // Ce que tient chaque place, et les noms que ses vues désignent.
  std::array<ro::ui::ArmoryWornView, ro::ui::kArmoryWardrobePlaceCount> worn_{};
  std::array<std::string, ro::ui::kArmoryWardrobePlaceCount> worn_names_;
  std::array<std::string, ro::ui::kArmoryWardrobePlaceCount> transmog_names_;

  std::vector<ro::ui::ArmoryLookView> views_;
  // Les noms, que les vues désignent, et le sprite de chaque vue, au même rang.
  std::vector<std::string> names_;
  std::vector<ArmoryLookSprite> sprites_;
  // Les rangs dont le pantin est posé.
  std::vector<std::size_t> dressed_;
  // Les icônes déjà lues, reposées à chaque recomposition, et où en est la
  // lecture des autres.
  std::set<std::uint32_t> icons_read_;
  std::size_t icon_cursor_ = 0;
  std::uint64_t icons_generation_ = 0;

  // Le nom de la pièce de chaque look et celui de qui la porte, que les vues
  // désignent ; et ce que la dernière jointure a vu.
  std::vector<std::string> piece_names_;
  std::vector<std::string> piece_holders_;
  bool joined_ = false;
  std::uint32_t joined_revision_ = 0;
  std::uint32_t joined_pieces_revision_ = 0;

  bool composed_ = false;
  std::uint32_t seen_list_revision_ = 0;
  const ro::vfs::ItemTable* seen_items_ = nullptr;
  const ro::sim::HatEffectItems* seen_hat_effects_ = nullptr;
  std::uint32_t seen_hat_revision_ = 0;
  std::uint32_t revision_ = 0;
};

}  // namespace moonclient
