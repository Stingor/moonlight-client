#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ro/sim/armory.h"
#include "ro/ui/armory_window.h"

namespace moonclient {

// UN OBJET DU SAC CHOISI POUR UNE PLACE DE SET : il se range d'abord, puis la
// pièce qu'il devient prend la place.
//
// 🔴 DEUX COMMANDES, ET LA SECONDE N'ATTEND QUE LE VERDICT DE LA PREMIÈRE : le
// dépôt de CETTE place du sac, retrouvé par sa commande et son argument. Un
// dépôt refusé, ou resté sans réponse, arrête l'enchaînement ; rien ne se
// rejoue. Le dépôt fait reste fait : la pièce est dans l'armurerie, que la
// place la prenne ou non.
struct ArmoryPlaceDeposit {
  std::uint16_t bag_slot = 0;
  std::uint16_t set_no = 0;
  ro::ui::ArmoryLayer layer = ro::ui::ArmoryLayer::kGeneral;
  std::uint8_t place = 0;
  // L'OBJET CHOISI : le verdict ne dit que la place du sac, et l'objet qui
  // l'occupe peut changer avant que le serveur la lise — ou le verdict tardif
  // d'un dépôt plus ancien de la même place arriver. Seule une pièce de cet
  // objet prend la place.
  std::uint32_t item_id = 0;
  // Le nom de l'objet au départ : la liste des pièces peut arriver après le
  // verdict de la place.
  std::string piece_name;
  // Le nom du set au départ : un set supprimé pendant le dépôt se nomme
  // encore dans l'avis qui dit la place manquée.
  std::string set_name;
};

// LA PLACE À DEMANDER, le dépôt fait : la pièce porte le numéro que son
// verdict a donné.
struct ArmoryPlaceDue {
  ArmoryPlaceDeposit deposit;
  std::uint32_t piece_no = 0;
};

class ArmoryPlaceDeposits {
 public:
  // LE DÉPÔT EST PARTI. Un enchaînement plus ancien sur la même place du sac
  // n'a plus de dépôt en vol, et un autre vers la même place de set n'est plus
  // le dernier choix du joueur : tous deux cèdent.
  void Start(ArmoryPlaceDeposit deposit);

  // LE VERDICT D'UNE COMMANDE. Celui d'un dépôt qu'un enchaînement attend le
  // termine : la place à demander s'il a rangé une pièce, rien sinon. Tout
  // autre verdict ne change rien.
  [[nodiscard]] std::optional<ArmoryPlaceDue> Resolve(const ro::sim::ArmoryVerdict& verdict);

  // LE DÉPÔT DE CETTE PLACE DU SAC EST RESTÉ SANS RÉPONSE : l'enchaînement
  // s'abandonne, et un verdict tardif ne le ranimera pas.
  void Drop(std::uint16_t bag_slot);

  // LE JOUEUR A CHOISI AUTRE CHOSE POUR CETTE PLACE DE SET — une pièce, la
  // place vide — ou a supprimé le set : l'enchaînement qui la visait cède.
  // Son dépôt, lui, aura lieu.
  void DropPlace(std::uint16_t set_no, ro::ui::ArmoryLayer layer, std::uint8_t place);
  void DropSet(std::uint16_t set_no);

  // LES SETS QU'UN ENCHAÎNEMENT VISE, ajoutés à `into` : ils se disent en
  // attente.
  void AppendAwaitedSets(std::vector<std::uint16_t>& into) const;

  // LA FENÊTRE S'EST FERMÉE, ou l'armurerie n'est plus tenue : tout
  // s'abandonne.
  void Clear() noexcept { waiting_.clear(); }

  [[nodiscard]] bool empty() const noexcept { return waiting_.empty(); }

 private:
  std::vector<ArmoryPlaceDeposit> waiting_;
};

}  // namespace moonclient
