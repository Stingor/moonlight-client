#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include "ro/sim/armory.h"
#include "ro/ui/armory_window.h"

namespace moonclient {

// CE QUE L'ARMURERIE DIT AU JOUEUR, dans sa langue.
//
// 🔴 AUCUN GESTE NE RESTE MUET : le serveur juge chaque commande, et chaque
// jugement se dit — le succès comme le refus. Un refus que le client prononce
// lui-même, sans rien envoyer, se dit de la même façon.

// UNE PHRASE ET SON TON.
struct ArmoryNotice {
  std::string text;
  ro::ui::ArmoryTone tone = ro::ui::ArmoryTone::kDone;
};

// POURQUOI LE SERVEUR A REFUSÉ. Une valeur que ce client ne connaît pas, d'un
// serveur plus neuf, se dit par un refus générique qui porte son code.
[[nodiscard]] std::string ArmoryRefusalText(ro::sim::ArmoryResult result);

// CE QUE LA COMMANDE DÉSIGNAIT AU DÉPART, par son nom : le verdict ne rend
// qu'un numéro, et la pièce ou le set a pu disparaître entre-temps. Vide quand
// il n'est pas connu.
struct ArmorySubject {
  std::string piece_name;
  std::string set_name;
  // La copie d'un set : le nom qu'elle portera.
  std::string copy_name;
  // LA PLACE SUIT LE DÉPÔT D'UN OBJET DU SAC : refusée, elle le dit rangé
  // quand même, pour que le joueur sache où il est.
  bool after_deposit = false;
  // LE DÉPÔT D'UN OBJET QU'UNE PLACE DU SET `set_name` A REFUSÉ : fait, il
  // dit l'objet rangé mais pas posé, et cette raison. Vide sinon.
  std::string unplaced_reason;
  // LA GARDE-ROBE : le look porté ou retiré, et sa place, en mots.
  std::string look_name;
  std::string place_name;
};

// CE QUE DIT LE VERDICT D'UNE COMMANDE. Vide quand le verdict n'a rien à
// dire : une ouverture réussie se voit à la liste qui arrive.
//
// ⚠ LE LOT « Ranger l'équipement non porté » SE DIT À PART : voir
// `ArmoryUnwornText`.
[[nodiscard]] ArmoryNotice ArmoryVerdictNotice(const ro::sim::ArmoryVerdict& verdict,
                                               const ArmorySubject& subject);

// UN OBJET DU SAC RANGÉ, MAIS QUI N'A PAS PRIS SA PLACE DE SET, et pourquoi :
// le refus du serveur, ou celui que le client prononce sans rien envoyer.
[[nodiscard]] ArmoryNotice ArmoryPlaceAfterDepositNotice(std::string_view piece_name,
                                                         std::string_view set_name,
                                                         std::string_view reason);

// CE QUE DIT L'ENCHAÎNEMENT DES LOTS. `stored` : les pièces rangées depuis son
// départ ; `running` : il continue.
[[nodiscard]] ArmoryNotice ArmoryUnwornText(int stored, bool running);

// LE GESTE GROUPÉ : sa marche tant qu'il court, puis son bilan — les pièces
// faites sur les demandées, le premier refus et la pièce qu'il vise
// (`refused_name`, vide sans nom) puis, s'il en diffère, le refus qui a arrêté
// le groupe ; ou, arrêté sans refus du serveur, ce qui l'a arrêté
// (`stop_reason`).
[[nodiscard]] ArmoryNotice ArmoryGroupNotice(const ro::sim::ArmoryBatchTally& tally, bool running,
                                             std::string_view refused_name,
                                             std::string_view stop_reason);

// L'ARRÊT D'UN GESTE GROUPÉ RESTÉ SANS RÉPONSE : la commande en vol a pu se
// faire quand même, et le bilan compte peut-être trop bas. La liste, elle,
// suit les pièces qui arrivent.
[[nodiscard]] std::string ArmoryGroupUnansweredText();

// LE BILAN D'UN ENCHAÎNEMENT ARRÊTÉ, par étagère : ce qui est entré, et ce que
// le plafond de chaque étagère a laissé dans l'Inventory. Rien de l'un ni de
// l'autre : il n'y avait rien à ranger.
struct ArmoryUnwornTally {
  std::array<int, ro::sim::kArmoryShelfCount> stored{};
  std::array<int, ro::sim::kArmoryShelfCount> left{};
};
[[nodiscard]] ArmoryNotice ArmoryUnwornSummary(const ArmoryUnwornTally& tally);

// DES LOOKS QUI VIENNENT DE S'OUVRIR, par leurs noms, en une ligne : « Look
// ouvert : X. Le costume est rangé dans l'armurerie (onglet Pièces). » Au-delà
// de `kArmoryLookNamesShown`, les suivants se comptent ; `untold` : ceux qui
// n'ont plus de nom, comptés en plus.
inline constexpr std::size_t kArmoryLookNamesShown = 3;
[[nodiscard]] ArmoryNotice ArmoryLooksOpenedNotice(std::span<const std::string> names,
                                                   std::size_t untold = 0);

// LE NOM D'UN SET NEUF, que le joueur renomme ensuite : « Set 3 ». `rank` : le
// numéro proposé.
[[nodiscard]] std::string ArmoryNewSetName(int rank);

// LES REFUS QUE LE CLIENT PRONONCE SANS RIEN ENVOYER.
enum class ArmoryLocalRefusal : std::uint8_t {
  // Le serveur a dit ses règles, sans celle de l'armurerie.
  kNotServed,
  // Les règles du serveur ne sont pas encore arrivées.
  kRulesPending,
  // La même commande, sur la même pièce ou le même set, attend déjà sa réponse.
  kAlreadyAsked,
  // Le rangement par lots court déjà.
  kUnwornRunning,
  // La connexion n'a pas pris la demande.
  kNotSent,
  // Un nom de set vide, ou fait de blancs seuls.
  kEmptySetName,
  // Une commande est restée sans réponse au-delà de son délai de grâce.
  kNoAnswer,
  // La pièce qu'un dépôt a rangée n'est pas l'objet que le joueur avait choisi
  // pour la place : l'objet de cette place du sac a changé en route.
  kNotChosenItem,
  // Le serveur a ouvert l'armurerie sans liste que ce client sache lire.
  kUnreadableList,
  // Une page du journal, dite lue par le serveur, n'est pas arrivée lisible.
  kUnreadableJournal,
  // Un geste groupé court déjà.
  kGroupRunning,
};

[[nodiscard]] std::string ArmoryLocalRefusalText(ArmoryLocalRefusal refusal);

}  // namespace moonclient
