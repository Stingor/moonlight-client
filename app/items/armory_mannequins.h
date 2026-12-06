#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "ro/render/actor_sprite.h"
#include "ro/render/sprite_catalog.h"
#include "ro/render/sprite_vignette.h"
#include "ro/sim/armory.h"
#include "ro/sim/hat_effect_items.h"
#include "ro/ui/skin_art.h"

#include "items/armory_look_effects.h"

namespace moonclient {

// LES MANNEQUINS DES SETS : le personnage connecté habillé de chaque set, une
// image par set, que la carte et la fiche montrent.
//
// `app` compose l'apparence — des données pures — depuis `sim::Armory` et le
// corps du personnage ; une TOILE la dessine hors écran et tient sa texture ;
// la fenêtre ne reçoit qu'une image.

// L'APPARENCE D'UN SET PORTÉ PAR `body` : le corps du personnage connecté, déjà
// réduit à lui-même et à ses couleurs, et ce que les pièces du set montrent.
//
// Se voient les coiffes des trois étages, la cape, l'arme et ce que tient la
// main gauche. L'étage Costume passe par-dessus l'étage Général, place par
// place, quand sa pièce donne une apparence. Une place libre, une pièce que la
// liste ne connaît pas ou une pièce non identifiée — le serveur ne l'habille
// jamais — laissent le corps tel qu'il est à cette place.
//
// 🔴 UNE COIFFE QUI TIENT PLUSIEURS ÉTAGES SE DESSINE AU PLUS HAUT et vide les
// autres, quelle que soit la place du set qui la cite : le serveur range une
// telle pièce à la PREMIÈRE de ses places, la coiffe basse pour une coiffe qui
// tient les trois. Ce sont ses bits d'emplacement qui disent ce qu'elle tient.
[[nodiscard]] ro::render::ActorLook ArmoryMannequinLook(const ro::sim::ArmorySet& set,
                                                        const ro::sim::Armory& armory,
                                                        ro::render::ActorLook body);

// LES EFFETS DE CHAPEAU QUE LE SET ALLUME : ceux de toutes ses pièces, de tous
// ses étages. 🔴 UNE PIÈCE PORTÉE ALLUME SON EFFET MÊME COUVERTE : l'effet
// vient de ce qu'elle est portée, pas de son apparence — un costume qui n'a
// qu'un effet n'a d'ailleurs aucune apparence. Une pièce disparue ou non
// identifiée, que le serveur n'habille jamais, n'en allume pas ; rien sans
// la table des effets.
[[nodiscard]] ArmoryWornEffects ArmorySetEffects(const ro::sim::ArmorySet& set,
                                                 const ro::sim::Armory& armory,
                                                 const ro::sim::HatEffectItems* hat_effects);

// LES MANNEQUINS À EFFET POSÉS À L'IMAGE PRÉCÉDENTE.
struct ArmorySetEffectsDrawn {
  // Ceux qui sont peints, à faire vivre : leur effet suit leur cadrage.
  std::vector<ArmoryLookEffects::Drawn> drawn;
  // Tous ceux dont les pièces allument un effet, peints ou non, triés et sans
  // doublon : leur mannequin se réduit pour lui faire place.
  std::vector<std::uint16_t> with_effects;
};

// DEUX APPARENCES ÉGALES, champ à champ.
[[nodiscard]] bool SameArmoryMannequinLook(const ro::render::ActorLook& left,
                                           const ro::render::ActorLook& right) noexcept;

// LE PLUS LONG TOUR qu'une toile tient, en millisecondes : 2^24, le dernier
// entier qu'un `float` compte sans en sauter.
inline constexpr std::uint32_t kLongestArmoryMannequinLoopMs = std::uint32_t{1} << 24U;

// LE TOUR DES HORLOGES PROPRES d'un pantin, en millisecondes : le plus petit
// commun multiple de leurs tours. Au bout de lui, chaque coiffe et la cape
// montrent à nouveau leur première image, ensemble. Une horloge sans tour —
// cadence ou multiple nuls — ne compte pas.
//
// ⚠ AU-DELÀ DE `kLongestArmoryMannequinLoopMs`, le tour est le plus grand
// multiple du plus long des tours qui y tienne : seules les autres horloges
// sautent alors d'une image, une fois par tour. Un tour plus long à lui seul
// que cette borne est aberrant, et rend zéro : le pantin ne bouge plus.
[[nodiscard]] std::uint32_t ArmoryMannequinLoopMs(
    std::span<const ro::render::AlternateClock> clocks) noexcept;

// LA TOILE D'UN MANNEQUIN : elle dessine une apparence et garde la texture
// tant qu'elle vit. Celle du jeu est `MakeVignetteMannequinCanvas`.
class ArmoryMannequinCanvas {
 public:
  ArmoryMannequinCanvas() = default;
  virtual ~ArmoryMannequinCanvas() = default;
  ArmoryMannequinCanvas(const ArmoryMannequinCanvas&) = delete;
  ArmoryMannequinCanvas& operator=(const ArmoryMannequinCanvas&) = delete;
  ArmoryMannequinCanvas(ArmoryMannequinCanvas&&) = delete;
  ArmoryMannequinCanvas& operator=(ArmoryMannequinCanvas&&) = delete;

  // L'image de cette apparence, vide quand rien ne s'est dessiné.
  [[nodiscard]] virtual ro::ui::SkinImage Paint(const ro::render::ActorLook& look) = 0;

  // L'APPARENCE PEINTE EN DERNIER, à `elapsed_ms` de l'horloge propre de ce
  // qu'elle porte : une coiffe ou une cape animée passe à son image suivante,
  // le corps garde la sienne. La même image tant que rien ne bouge. Vide quand
  // la toile n'anime pas, ou n'a rien peint : l'image d'avant reste juste.
  // ⚠ `elapsed_ms` SE TIENT DANS `[0, loop_ms())` : un `float` ne compte plus
  // la milliseconde au-delà de quelques heures.
  [[nodiscard]] virtual ro::ui::SkinImage Animate(float elapsed_ms) {
    static_cast<void>(elapsed_ms);
    return {};
  }

  // Ce qu'elle a peint en dernier porte-t-il une animation propre ?
  [[nodiscard]] virtual bool animated() const noexcept { return false; }

  // Le tour de ses horloges propres, en millisecondes — voir
  // `ArmoryMannequinLoopMs` ; zéro quand elle n'anime pas.
  [[nodiscard]] virtual std::uint32_t loop_ms() const noexcept { return 0; }

  // OÙ LES PIEDS DU DERNIER PANTIN SONT TOMBÉS DANS SA BOÎTE, et de combien il
  // a grandi : ce qu'un effet de chapeau suit pour se poser sur lui. Inutilisable
  // avant la première peinture.
  [[nodiscard]] virtual ro::render::VignetteFraming framing() const noexcept { return {}; }
};

// Fabrique une toile ; nulle quand rien ne sait dessiner — pas de garde-robe.
using ArmoryMannequinCanvasMaker = std::function<std::unique_ptr<ArmoryMannequinCanvas>()>;

// LES PANTINS ANIMÉS QUI CHANGENT D'IMAGE dans une image de jeu, au plus,
// mannequins des sets comme pantins de l'album : ce sont les TÉLÉVERSEMENTS
// qu'il borne, pas les appels à `Animate`. Un pantin dont l'image ne change
// pas à cet instant ne compte pas, et le tour continue au suivant ; les
// autres attendent l'image suivante, à tour de rôle. Mesuré en Release au banc
// (`roc-cli armory looks-banc`), un pantin repeint coûte 0,17 ms, composition
// et téléversement compris : seize bornent l'image à 3 ms.
inline constexpr std::size_t kArmoryAnimatedRepaintsPerFrame = 16;
// LE DÉCALAGE DE L'HORLOGE D'UN PANTIN, par rang — son numéro de sprite dans
// l'album, de set sur l'onglet des sets : deux capes de même cadence ne
// changent pas d'image ensemble, et la grille ne paie pas toutes ses peintures
// sur la même image.
inline constexpr std::uint32_t kArmoryAnimationPhaseMsPerRank = 97;

// L'IMAGE DE CET INSTANT d'une toile animée, l'horloge `now_ms` décalée selon
// `rank` ; vide quand elle n'anime pas. 🔴 L'HORLOGE DÉCALÉE SE RÉDUIT EN
// ENTIER au tour de la toile, sur 64 bits, avant de devenir un `float` : la
// phase reste juste après des jours de séance, et au rebouclage de l'horloge
// du jeu.
[[nodiscard]] ro::ui::SkinImage AnimateArmoryCanvas(ArmoryMannequinCanvas& canvas,
                                                    std::uint32_t now_ms, std::uint32_t rank);

// LE CACHE DES MANNEQUINS : une toile par set, repeinte seulement quand
// l'apparence du set change.
//
// 🔴 SEULS LES SETS DESSINÉS À L'IMAGE PRÉCÉDENTE SE PEIGNENT, et au plus
// `kPaintsPerFrame` par image : soixante sets ne gèlent pas la fenêtre à
// l'ouverture, ils arrivent quelques-uns à chaque image, dans l'ordre où la
// fenêtre les a dessinés. Une image périmée reste montrée jusqu'à son tour.
//
// L'apparence est la clé, comparée champ à champ : elle change avec les pièces
// du set qui se voient, leur apparence et le corps du personnage — job, sexe,
// coiffure, couleurs. Elle ne change pas quand une pièce change d'endroit, que
// le set change de nom ou de rang, ou qu'une pièce qui ne se voit pas change.
//
// 🔴 LES MANNEQUINS POSÉS S'ANIMENT comme les pantins de l'album : une coiffe
// ou une cape dont l'ACT court sur son horloge propre passe à l'image de cet
// instant, le corps tenant son image zéro — voir `ArmoryMannequinPose` et
// `AnimateArmoryCanvas` —, au plus `kArmoryAnimatedRepaintsPerFrame` par
// image et à tour de rôle.
//
// ⚠ LES TOILES SE LIBÈRENT quand leur set disparaît, et toutes ensemble par
// `Release` quand la fenêtre se ferme.
class ArmoryMannequins {
 public:
  // LE BUDGET D'UNE IMAGE : une première peinture charge les sprites des
  // pièces, et peut coûter des dizaines de millisecondes ; une fois chargés,
  // moins d'une. Une seule par image borne le pire à une peinture.
  static constexpr std::size_t kPaintsPerFrame = 1;

  void SeeCanvasMaker(ArmoryMannequinCanvasMaker make) { make_ = std::move(make); }

  // UNE IMAGE. `body` : le corps du personnage connecté, nul sans personnage —
  // tout se libère alors. `drawn` : les sets dont la fenêtre a dessiné le
  // mannequin à l'image précédente, dans l'ordre du dessin ; ceux-là seuls
  // s'animent, à `now_ms`.
  void Refresh(const ro::sim::Armory& armory, const ro::render::ActorLook* body,
               std::span<const std::uint16_t> drawn, std::uint32_t now_ms = 0);

  // L'image du set, vide tant qu'il n'a pas été peint.
  [[nodiscard]] ro::ui::SkinImage ImageOf(std::uint16_t set_no) const noexcept;
  // Le cadrage de son mannequin, inutilisable tant qu'il n'a pas été peint :
  // ce que suivent ses effets de chapeau.
  [[nodiscard]] ro::render::VignetteFraming FramingOf(std::uint16_t set_no) const noexcept;

  // Libère toutes les toiles.
  void Release() noexcept { shelves_.clear(); }

  // Les toiles tenues, et les peintures faites depuis la naissance.
  [[nodiscard]] std::size_t held() const noexcept { return shelves_.size(); }
  [[nodiscard]] std::size_t paints() const noexcept { return paints_; }
  // Les mannequins animés qui ont changé d'image à la dernière image.
  [[nodiscard]] std::size_t animated_last_frame() const noexcept { return animated_; }

 private:
  struct Shelf {
    std::uint16_t set_no = 0;
    // La dernière image où son mannequin s'est posé.
    std::uint64_t seen_frame = 0;
    // L'apparence peinte.
    ro::render::ActorLook look;
    // Nulle quand rien ne savait dessiner : le set ne se repeint qu'à une
    // apparence nouvelle.
    std::unique_ptr<ArmoryMannequinCanvas> canvas;
    ro::ui::SkinImage image;
  };

  [[nodiscard]] Shelf* Find(std::uint16_t set_no) noexcept;
  void Paint(std::uint16_t set_no, const ro::render::ActorLook& look);

  ArmoryMannequinCanvasMaker make_;
  // Par numéro de set.
  std::vector<Shelf> shelves_;
  std::size_t paints_ = 0;
  std::uint64_t frame_ = 0;
  // Où le tour de l'animation reprend, et ce qu'elle a changé à la dernière
  // image.
  std::size_t animation_turn_ = 0;
  std::size_t animated_ = 0;
};

// LES EFFETS DES MANNEQUINS POSÉS, dans `into`, refait sans allouer d'une
// image à l'autre. `drawn` : `ArmoryWindowState::mannequins_drawn` — un set
// posé deux fois, sa carte et sa fiche, n'y compte qu'une fois. Chaque effet
// se pose sur le mannequin de face, à la marge de l'album.
void ComposeArmorySetEffects(const ro::sim::Armory& armory, const ArmoryMannequins& mannequins,
                             const ro::sim::HatEffectItems* hat_effects,
                             std::span<const std::uint16_t> drawn, ArmorySetEffectsDrawn& into);

}  // namespace moonclient
