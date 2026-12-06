#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "ro/sim/armory.h"
#include "ro/sim/inventory.h"

namespace moonclient {

// UNE PIÈCE RANGÉE À PORTER : elle sort de l'armurerie, puis le personnage la
// porte dès que le sac la tient.
//
// 🔴 DEUX TEMPS, RATTACHÉS À CETTE PIÈCE. Le retrait de son `piece_no`, retrouvé
// par sa commande et son argument ; puis l'objet du sac que la différence du
// serveur dit être elle (`ArmoryPiecesInBag`). Le protocole n'a pas de commande
// qui fasse les deux pour une pièce seule.
//
// Un retrait refusé ou resté sans réponse arrête l'enchaînement ; une pièce
// qui n'est pas au sac `kArmoryWearArrivalMs` après son verdict aussi. Rien ne
// se rejoue, et le retrait fait reste fait : la pièce est alors dans le sac.
inline constexpr std::uint32_t kArmoryWearArrivalMs = 5000;

class ArmoryWearChain {
 public:
  // LE RETRAIT EST PARTI. Un enchaînement plus ancien sur la même pièce cède.
  void Start(std::uint32_t piece_no);

  // LE VERDICT D'UNE COMMANDE. Celui d'un retrait qu'un enchaînement attend le
  // fait passer à son second temps, ou l'arrête s'il n'a rien sorti. Tout
  // autre verdict ne change rien.
  void Resolve(const ro::sim::ArmoryVerdict& verdict, std::uint32_t now_ms);

  // LE RETRAIT DE CETTE PIÈCE EST RESTÉ SANS RÉPONSE : l'enchaînement
  // s'abandonne, et un verdict tardif ne le ranimera pas.
  void Drop(std::uint32_t piece_no);

  // L'OBJET DU SAC À PORTER : la première pièce sortie que le sac tient, non
  // portée. Rendue une fois, son enchaînement s'achève. Une pièce déjà portée
  // achève le sien sans rien rendre ; une pièce en retard abandonne le sien.
  [[nodiscard]] std::optional<ro::sim::InventoryItem> TakeDue(const ro::sim::Armory& armory,
                                                              const ro::sim::Inventory& bag,
                                                              std::uint32_t now_ms);

  // L'ARMURERIE N'EST PLUS TENUE : ses différences ne viendront plus, tout
  // s'abandonne.
  void Clear() noexcept { waiting_.clear(); }

  [[nodiscard]] bool empty() const noexcept { return waiting_.empty(); }

 private:
  struct Waiting {
    std::uint32_t piece_no = 0;
    // L'instant du verdict qui l'a sortie ; vide tant qu'il n'est pas venu.
    std::optional<std::uint32_t> withdrawn_ms;
  };
  std::vector<Waiting> waiting_;
};

}  // namespace moonclient
