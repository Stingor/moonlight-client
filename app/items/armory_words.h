#pragma once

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

// CE QUE DIT LE VERDICT D'UNE COMMANDE. `piece_name` : le nom de la pièce que
// la commande désignait au départ, vide s'il n'est pas connu. Vide aussi en
// retour quand le verdict n'a rien à dire : une ouverture réussie se voit à la
// liste qui arrive.
//
// ⚠ LE LOT « Ranger l'équipement non porté » SE DIT À PART : voir
// `ArmoryUnwornText`.
[[nodiscard]] ArmoryNotice ArmoryVerdictNotice(const ro::sim::ArmoryVerdict& verdict,
                                               std::string_view piece_name);

// CE QUE DIT L'ENCHAÎNEMENT DES LOTS. `stored` : les pièces rangées depuis son
// départ ; `running` : il continue.
[[nodiscard]] ArmoryNotice ArmoryUnwornText(int stored, bool running);

// LES REFUS QUE LE CLIENT PRONONCE SANS RIEN ENVOYER.
enum class ArmoryLocalRefusal : std::uint8_t {
  // Le serveur n'a pas annoncé la règle de l'armurerie.
  kNotServed,
  // La même commande, sur la même pièce, attend déjà sa réponse.
  kAlreadyAsked,
  // Le rangement par lots court déjà.
  kUnwornRunning,
  // La connexion n'a pas pris la demande.
  kNotSent,
  // Un geste de set : leurs paquets ne sont pas encore servis.
  kSetsNotServed,
  // La liste est arrivée incomplète, et la redemander n'a pas suffi.
  kListIncomplete,
};

[[nodiscard]] std::string ArmoryLocalRefusalText(ArmoryLocalRefusal refusal);

}  // namespace moonclient
