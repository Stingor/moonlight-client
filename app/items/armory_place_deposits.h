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
  // Le nom de l'objet au départ : la liste des pièces peut arriver après le
  // verdict de la place.
  std::string piece_name;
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
  // n'a plus de dépôt en vol : il cède.
  void Start(ArmoryPlaceDeposit deposit);

  // LE VERDICT D'UNE COMMANDE. Celui d'un dépôt qu'un enchaînement attend le
  // termine : la place à demander s'il a rangé une pièce, rien sinon. Tout
  // autre verdict ne change rien.
  [[nodiscard]] std::optional<ArmoryPlaceDue> Resolve(const ro::sim::ArmoryVerdict& verdict);

  // LE DÉPÔT DE CETTE PLACE DU SAC EST RESTÉ SANS RÉPONSE : l'enchaînement
  // s'abandonne, et un verdict tardif ne le ranimera pas.
  void Drop(std::uint16_t bag_slot);

  // LA FENÊTRE S'EST FERMÉE, ou l'armurerie n'est plus tenue : tout
  // s'abandonne.
  void Clear() noexcept { waiting_.clear(); }

  [[nodiscard]] bool empty() const noexcept { return waiting_.empty(); }

 private:
  std::vector<ArmoryPlaceDeposit> waiting_;
};

}  // namespace moonclient
