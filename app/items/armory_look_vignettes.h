#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "ro/render/sprite_catalog.h"
#include "ro/ui/armory_look_model.h"
#include "ro/ui/skin_art.h"

#include "items/armory_mannequins.h"

namespace moonclient {

// LES PANTINS DE LA COLLECTION DE LOOKS : le personnage connecté coiffé d'un
// look, une image par look à sprite, que l'onglet Looks montre en couleur ou en
// silhouette. Un look sans sprite n'a pas de pantin : l'onglet montre l'icône
// de son objet.
//
// Ils reprennent les briques des mannequins des sets : la même composition
// (`ArmoryMannequinLook`, appliquée à un set qui ne tient que ce costume), la
// même pose et la même toile. L'onglet assombrit lui-même le pantin d'un look
// manquant : UNE image sert les deux états.

// CE QUI DÉSIGNE UN LOOK À SPRITE, et suffit à le dessiner : coiffe ou cape,
// et le numéro de sprite que la table des objets donne au costume. Deux
// costumes du même sprite sont le même look, donc le même pantin.
struct ArmoryLookSprite {
  ro::ui::ArmoryLookSlot slot = ro::ui::ArmoryLookSlot::kHead;
  std::uint16_t sprite = 0;

  friend bool operator==(const ArmoryLookSprite&, const ArmoryLookSprite&) = default;
};

// L'APPARENCE DE `body` COIFFÉ DU LOOK : la règle des mannequins des sets,
// appliquée à un set dont l'étage Costume ne tient que lui. Une coiffe de
// costume tient les trois étages, elle se dessine donc au plus haut et vide
// les deux autres ; une cape remplace la cape. Un sprite nul laisse le corps
// tel quel.
[[nodiscard]] ro::render::ActorLook ArmoryLookAppearance(const ArmoryLookSprite& look,
                                                         ro::render::ActorLook body);

// LE CACHE DES PANTINS : une toile par look dessiné, repeinte quand le corps du
// personnage change.
//
// 🔴 SEULS LES LOOKS DESSINÉS À L'IMAGE PRÉCÉDENTE SE PEIGNENT, et au plus
// `kPaintsPerFrame` par image, dans l'ordre du dessin : une grille de quarante
// pantins se remplit en quarante images, sans geler la fenêtre. Une image
// périmée reste montrée jusqu'à son tour.
//
// 🔴 LE CACHE NE TIENT PAS LE CATALOGUE — des milliers de looks. Au-delà de
// `kMostHeld` toiles, celles qui n'ont pas été dessinées depuis le plus
// longtemps se libèrent ; celles de l'image en cours restent toujours. Tout se
// libère quand l'onglet ne se dessine plus — fenêtre fermée, autre onglet — ou
// sans personnage.
class ArmoryLookVignettes {
 public:
  // Une première peinture charge le sprite du costume et peut coûter des
  // dizaines de millisecondes : une seule par image borne le pire.
  static constexpr std::size_t kPaintsPerFrame = 1;
  // Une grille plein écran en montre plus d'une centaine : au-delà, défiler ne
  // repeint que ce qui revient de loin.
  static constexpr std::size_t kMostHeld = 160;

  void SeeCanvasMaker(ArmoryMannequinCanvasMaker make) { make_ = std::move(make); }

  // UNE IMAGE. `body` : le corps du personnage connecté, nul sans personnage.
  // `tab_drawn` : l'onglet s'est dessiné à l'image précédente. `drawn` : les
  // looks dont le pantin s'est posé, dans l'ordre du dessin ; un sprite nul
  // est sauté.
  void Refresh(const ro::render::ActorLook* body, bool tab_drawn,
               std::span<const ArmoryLookSprite> drawn);

  // L'image du look, vide tant qu'il n'a pas été peint.
  [[nodiscard]] ro::ui::SkinImage ImageOf(const ArmoryLookSprite& look) const noexcept;

  void Release() noexcept { shelves_.clear(); }

  // Les toiles tenues, et les peintures faites depuis la naissance.
  [[nodiscard]] std::size_t held() const noexcept { return shelves_.size(); }
  [[nodiscard]] std::size_t paints() const noexcept { return paints_; }

 private:
  struct Shelf {
    ArmoryLookSprite look;
    // Le corps qui le portait à la peinture.
    ro::render::ActorLook body;
    // Nulle quand rien ne savait dessiner : le look ne se repeint qu'à un
    // corps nouveau.
    std::unique_ptr<ArmoryMannequinCanvas> canvas;
    ro::ui::SkinImage image;
    // La dernière image où le pantin s'est posé.
    std::uint64_t seen_frame = 0;
  };

  [[nodiscard]] Shelf* Find(const ArmoryLookSprite& look) noexcept;
  [[nodiscard]] const Shelf* Find(const ArmoryLookSprite& look) const noexcept;
  Shelf& Place(const ArmoryLookSprite& look);
  void Evict();

  ArmoryMannequinCanvasMaker make_;
  // Peu nombreuses : on les parcourt.
  std::vector<Shelf> shelves_;
  std::uint64_t frame_ = 0;
  std::size_t paints_ = 0;
};

}  // namespace moonclient
