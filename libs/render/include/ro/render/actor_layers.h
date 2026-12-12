#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

#include "ro/formats/imf.h"

namespace ro::render {

// Un acteur RO se regarde sous huit directions.
//
// Cette constante vit ici plutôt qu'avec les images d'animation : c'est une
// propriété de l'ACTEUR, dont dépendent aussi bien l'index d'action que
// l'ordre de dessin.
inline constexpr std::size_t kDirectionCount = 8;

// Les neuf parties d'un acteur, dans la numérotation du client.
//
// Ces valeurs ne sont pas arbitraires : le jeu s'en sert comme index dans ses
// tables d'ordre de dessin, et les renuméroter romprait la correspondance avec
// la référence.
enum class ActorPart : std::uint8_t {
  kBody = 0,
  kHead = 1,
  kHeadgearLow = 2,
  kHeadgearMiddle = 3,
  kHeadgearTop = 4,
  kWeapon = 5,
  kWeaponTrail = 6,
  kShield = 7,
  kGarment = 8,
};

inline constexpr std::size_t kActorPartCount = 9;

// UN ENSEMBLE DE PARTIES, un bit par partie : ce qu'un effet fait à certains
// calques et pas aux autres.
using ActorPartSet = std::uint16_t;

[[nodiscard]] constexpr ActorPartSet PartBit(ActorPart part) noexcept {
  return static_cast<ActorPartSet>(1U << static_cast<unsigned>(part));
}

inline constexpr ActorPartSet kAllActorParts =
    static_cast<ActorPartSet>((1U << kActorPartCount) - 1U);

// Vrai si la direction montre le DOS de l'acteur.
//
// C'est le seul discriminant de l'ordre de dessin : le jeu n'a que deux tables,
// une de face et une de dos.
[[nodiscard]] bool IsBackView(std::size_t direction) noexcept;

// De quel côté du corps la cape passe, image par image.
//
// Le jeu la dessine dans une passe à part, avant ou après le reste de
// l'acteur, et demande à ses tables de couches laquelle : par métier et par
// action, la liste des images où elle passe DERRIÈRE. Tout ce que les tables
// ne listent pas se dessine devant.
struct GarmentPlacement {
  // Par index d'action, les images où la cape passe derrière le corps.
  std::map<std::size_t, std::vector<std::size_t>> behind_frames;

  [[nodiscard]] bool DrawsBehind(std::size_t action_index, std::size_t frame_index) const;
};

// VRAI SI LA TÊTE PASSE DERRIÈRE LE CORPS sur cette image, d'après le .imf du
// métier : le jeu tire d'abord le calque de rang un, et c'est d'ordinaire le
// corps. Quand c'est la tête, elle se dessine la première.
//
// Une image que le fichier ne porte pas, pour le corps ou pour la tête, garde
// l'ordre ordinaire.
[[nodiscard]] bool HeadDrawsBehind(const formats::Imf& imf, std::size_t action_index,
                                   std::size_t frame_index);

// LA PRIORITÉ DE DESSIN d'une coiffe ou d'une cape, direction par direction
// (headgear_layers.yml) : plus grande, la pièce se dessine plus devant. Les
// pièces SANS priorité — corps, tête, ce que tiennent les mains, la cape
// ordinaire — se suivent dans leur ordre d'émission aux clés 1, 2, 3… : une
// priorité positive les dépasse toutes, une négative passe sous elles.
struct LayerPriority {
  std::array<int, kDirectionCount> by_direction{};

  [[nodiscard]] static constexpr LayerPriority Uniform(int priority) noexcept {
    LayerPriority uniform;
    uniform.by_direction.fill(priority);
    return uniform;
  }
  [[nodiscard]] int For(std::size_t direction) const noexcept {
    return by_direction[direction % kDirectionCount];
  }
  friend bool operator==(const LayerPriority&, const LayerPriority&) = default;
};

// Les priorités d'une coiffe que la table ne range pas, par emplacement : le
// milieu sous la haute, la haute sous la basse. Ce sont les défauts du client,
// que headgear_layers.yml redit.
inline constexpr int kDefaultMiddlePriority = 100;
inline constexpr int kDefaultTopPriority = 200;
inline constexpr int kDefaultLowPriority = 300;
// Celle d'une cape-coiffe que la table ne range pas.
inline constexpr int kDefaultHelmRobePriority = 400;
// UNE CAPE DU DESSUS dessinée devant le corps, toujours à ce rang : au-dessus
// des coiffes ordinaires, sous celles que la table met plus haut (403, 404).
inline constexpr int kTopLayerGarmentPriority = 400;
// UNE PRIORITÉ DE -1 NE SE DESSINE PAS : c'est la réponse du client pour un
// calque qu'il ne sait pas ranger, et une table peut la donner.
inline constexpr int kUndrawnPriority = -1;

// L'ordre de dessin des parties présentes, de l'ARRIÈRE vers l'avant.
//
// Le jeu procède en deux temps, et les deux comptent :
//
//   1. un ordre d'ÉMISSION qui dépend du groupe de direction —
//        de face : corps, cape, tête, coiffes bas/milieu/haut, arme, traînée,
//                  bouclier
//        de dos  : bouclier d'abord, puis la même suite
//      ⚠ Le BOUCLIER est la seule pièce qui change de camp : de dos il passe
//      derrière le corps lui-même, le personnage le portant de l'autre côté.
//      ⚠ Le CORPS précède la TÊTE, donc passe DERRIÈRE elle. L'inverse ferait
//      recouvrir le bas du visage par la base du cou — sauf sur les images où
//      `head_behind` le demande (voir `HeadDrawsBehind`) : la tête prend alors
//      la place du corps, et le corps la sienne.
//      ⚠ La CAPE suit toujours le corps, où qu'il soit : sans priorité, elle
//      passe sous la tête et sous les coiffes.
//
//   2. un RETRI par clé : chaque pièce sans priorité prend son rang
//      d'émission, 1, 2, 3… ; une pièce à qui `priorities` en donne une prend
//      celle de la direction (`priorities[i]` vaut pour `present[i]`). Une
//      coiffe que `priorities` ne range pas prend le défaut de son emplacement
//      (`kDefaultLowPriority`…). Deux pièces de même clé gardent leur ordre
//      d'émission, et une clé `kUndrawnPriority` retire sa pièce de l'ordre.
//
// La cape fait exception quand ses tables la mettent DERRIÈRE pour l'image en
// cours (garment_behind) : elle se dessine alors avant tout ce qui n'a pas de
// priorité négative, bouclier compris, comme dans la passe que le jeu lui
// consacre.
//
//   3. DE FACE SEULEMENT, ce que les mains tiennent remonte au-dessus de toute
//      priorité : l'arme, puis la seconde arme d'un ambidextre (la traînée
//      quand `off_hand_weapon` dit qu'elle en porte une), puis le bouclier. Le
//      client d'origine laisse l'arme sous les coiffes, et un grand chapeau la
//      couvre ; ce client la met devant. De dos, rien ne change.
[[nodiscard]] std::vector<ActorPart> PartDrawOrder(
    std::span<const ActorPart> present, std::size_t direction, bool garment_behind,
    bool off_hand_weapon = false, std::span<const std::optional<LayerPriority>> priorities = {},
    bool head_behind = false);

}  // namespace ro::render
