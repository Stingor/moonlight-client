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

#include "items/armory_look_studio.h"
#include "items/armory_mannequins.h"

namespace moonclient {

// LES PANTINS DE LA COLLECTION DE LOOKS : le personnage connecté coiffé d'un
// look, une image par look à sprite, que l'onglet Looks montre en couleur ou en
// silhouette. Un look sans sprite n'a de pantin que s'il porte un effet de
// chapeau : le corps seul, que l'effet habille (`ArmoryLookEffects`) ; sinon
// l'onglet montre l'icône de son objet.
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

// LA DIRECTION D'UN PANTIN DE CAPE : de dos, trois quarts vers la gauche. Une
// cape se porte au dos — de face, un sac ou des ailes ne dépassent que d'un
// liseré —, et le trois-quarts garde la tête et le visage du personnage.
inline constexpr std::size_t kArmoryLookGarmentDirection = 3;

// La direction du pantin de ce look : de face, ou celle d'une cape. Le corps
// seul se montre de face : l'effet qui l'habille est fait pour être vu ainsi.
[[nodiscard]] std::size_t ArmoryLookDirection(const ArmoryLookSprite& look) noexcept;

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
// longtemps se libèrent ; celles de l'image en cours restent toujours.
//
// 🔴 LA GARDE-ROBE NON PLUS : les pantins peignent dans celle d'un atelier
// (`ArmoryLookStudio`), créé à la première peinture et RENOUVELÉ après
// `kPaintsPerStudio` peintures — la garde-robe garde chaque tenue qu'elle a
// composée. Chaque peinture se fait sur une toile NEUVE de l'atelier en cours :
// une toile d'un atelier détruit ne repeint jamais, elle montre.
//
// 🔴 L'ATELIER USÉ PART À UNE IMAGE SANS PEINTURE, et le suivant naît à
// l'image d'après : libérer une garde-robe pleine et en remplir une neuve ne
// pèsent jamais sur la même image.
//
// Un autre onglet garde tout : y revenir ne repeint rien. Tout se libère —
// toiles et atelier — quand la fenêtre se ferme (`Release`, par le bureau),
// ou sans personnage.
class ArmoryLookVignettes {
 public:
  // Une première peinture charge le sprite du costume et peut coûter des
  // dizaines de millisecondes : une seule par image borne le pire.
  static constexpr std::size_t kPaintsPerFrame = 1;
  // Une grille plein écran en montre plus d'une centaine : au-delà, défiler ne
  // repeint que ce qui revient de loin.
  static constexpr std::size_t kMostHeld = 160;
  // Les tenues qu'une garde-robe d'atelier compose avant d'être remplacée : la
  // mémoire des pantins reste bornée, et une nouvelle garde-robe ne relit le
  // corps qu'une fois par ce nombre de pantins.
  static constexpr std::size_t kPaintsPerStudio = 160;
  // LES PANTINS ANIMÉS QUI CHANGENT D'IMAGE dans une image de jeu, au plus :
  // ce sont les TÉLÉVERSEMENTS qu'il borne, pas les appels à `Animate`. Un
  // pantin dont l'image ne change pas à cet instant ne compte pas, et le tour
  // continue au suivant ; les autres attendent l'image suivante, à tour de
  // rôle. Mesuré en Release au banc (`roc-cli armory looks-banc`), un pantin
  // repeint coûte 0,17 ms, composition et téléversement compris : seize
  // bornent l'image à 3 ms.
  static constexpr std::size_t kAnimatedRepaintsPerFrame = 16;
  // LE DÉCALAGE DE L'HORLOGE D'UN PANTIN, par numéro de sprite : deux capes de
  // même cadence ne changent pas d'image ensemble, et la grille ne paie pas
  // toutes ses peintures sur la même image. L'horloge décalée se réduit en
  // ENTIER au tour de la toile, avant de devenir un `float` : la phase reste
  // juste après des jours de séance, et au rebouclage de l'horloge du jeu.
  static constexpr std::uint32_t kAnimationPhaseMsPerSprite = 97;

  void SeeStudioMaker(ArmoryLookStudioMaker make) { make_ = std::move(make); }

  // UNE IMAGE. `body` : le corps du personnage connecté, nul sans personnage.
  // `tab_drawn` : l'onglet s'est dessiné à l'image précédente ; sinon rien ne
  // se peint, et rien ne se libère. `drawn` : les looks dont le pantin s'est
  // posé, dans l'ordre du dessin ; un sprite nul est le corps seul, celui d'un
  // costume qui ne montre qu'un effet.
  //
  // 🔴 TOUS LES PANTINS POSÉS S'ANIMENT : à `now_ms`, une coiffe ou une cape
  // dont l'ACT court sur son horloge propre passe à l'image qu'elle montre à
  // cet instant, au plus `kAnimatedRepaintsPerFrame` par image. Rien ne
  // s'anime hors des pantins posés. Seule la toile d'un atelier vivant sait
  // repeindre : un pantin
  // animé dont l'atelier est parti se repeint dans le suivant, à son tour de
  // peinture, et reste figé jusque-là.
  void Refresh(const ro::render::ActorLook* body, bool tab_drawn,
               std::span<const ArmoryLookSprite> drawn, std::uint32_t now_ms = 0);

  // L'image du look, vide tant qu'il n'a pas été peint.
  [[nodiscard]] ro::ui::SkinImage ImageOf(const ArmoryLookSprite& look) const noexcept;
  // Le cadrage de son pantin, inutilisable tant qu'il n'a pas été peint : ce
  // que suit son effet de chapeau.
  [[nodiscard]] ro::render::VignetteFraming FramingOf(const ArmoryLookSprite& look) const noexcept;
  // Les pantins animés qui se sont repeints à la dernière image.
  [[nodiscard]] std::size_t animated_last_frame() const noexcept { return animated_; }

  // Les toiles d'abord, l'atelier ensuite.
  void Release() noexcept;

  // Les toiles tenues, les peintures faites depuis la naissance, les ateliers
  // créés depuis la naissance, et s'il y en a un en ce moment.
  [[nodiscard]] std::size_t held() const noexcept { return shelves_.size(); }
  [[nodiscard]] std::size_t paints() const noexcept { return paints_; }
  [[nodiscard]] std::size_t studios() const noexcept { return studios_; }
  [[nodiscard]] bool studio_open() const noexcept { return studio_ != nullptr; }

 private:
  struct Shelf {
    ArmoryLookSprite look;
    // Le corps qui le portait à la peinture.
    ro::render::ActorLook body;
    // Nulle quand rien ne savait dessiner : le look ne se repeint qu'à un
    // corps nouveau.
    std::unique_ptr<ArmoryMannequinCanvas> canvas;
    // L'atelier où la toile peint, par son rang de naissance : seule celle de
    // l'atelier vivant repeint.
    std::size_t studio_no = 0;
    ro::ui::SkinImage image;
    ro::render::VignetteFraming framing;
    // La dernière image où le pantin s'est posé.
    std::uint64_t seen_frame = 0;
  };

  [[nodiscard]] Shelf* Find(const ArmoryLookSprite& look) noexcept;
  [[nodiscard]] const Shelf* Find(const ArmoryLookSprite& look) const noexcept;
  Shelf& Place(const ArmoryLookSprite& look);
  // Sa toile peint-elle encore, dans l'atelier vivant ?
  [[nodiscard]] bool Alive(const Shelf& shelf) const noexcept;
  // Une toile neuve de l'atelier en cours, renouvelé s'il a assez peint.
  [[nodiscard]] std::unique_ptr<ArmoryMannequinCanvas> MakeCanvas(const ArmoryLookSprite& look);
  void Evict();

  ArmoryLookStudioMaker make_;
  std::unique_ptr<ArmoryLookStudio> studio_;
  std::size_t studio_paints_ = 0;
  // Peu nombreuses : on les parcourt.
  std::vector<Shelf> shelves_;
  std::uint64_t frame_ = 0;
  std::size_t paints_ = 0;
  std::size_t studios_ = 0;
  std::size_t animated_ = 0;
  // La toile par laquelle l'animation reprend à l'image suivante.
  std::size_t animation_turn_ = 0;
};

}  // namespace moonclient
