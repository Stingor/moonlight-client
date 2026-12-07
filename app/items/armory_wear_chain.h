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
// 🔴 UNE PIÈCE QU'AUCUN SET NE CITE PERD SA LIGNE en sortant : le serveur
// l'efface et le dit (`ReceivePieceGone`). Plus de ligne, plus de différence ;
// c'est alors l'objet retenu au départ qui la désigne au sac — un exemplaire
// identique, non porté, qu'aucune pièce sur moi ne tient déjà.
//
// Un retrait refusé ou resté sans réponse arrête l'enchaînement ; une pièce
// qui n'est pas portée `kArmoryWearArrivalMs` après son verdict aussi, même
// arrivée au sac entre-temps. Rien ne se rejoue, et le retrait fait reste
// fait : la pièce est alors dans le sac.
inline constexpr std::uint32_t kArmoryWearArrivalMs = 5000;

// OÙ LE JOUEUR LA VEUT : l'emplacement de la case visée (zéro sans case), et
// Ctrl tenu pour l'autre main. La même règle que pour une pièce du sac
// (`WearAimedAt`).
struct ArmoryWearAim {
  std::uint32_t aimed_at = 0;
  bool alternate = false;
};

// LA DEMANDE D'ÉQUIPEMENT À ÉMETTRE : la place au sac, l'emplacement demandé.
struct ArmoryWearDue {
  std::uint16_t bag_slot = 0;
  std::uint32_t wear_at = 0;
};

class ArmoryWearChain {
 public:
  // LE RETRAIT EST PARTI, pour la pièce `piece_no` qui tient `item`, à porter
  // selon `aim`. Un enchaînement plus ancien sur la même pièce cède.
  void Start(std::uint32_t piece_no, const ro::sim::InventoryItem& item, ArmoryWearAim aim = {});

  // LE VERDICT D'UNE COMMANDE. Celui d'un retrait qu'un enchaînement attend le
  // fait passer à son second temps, ou l'arrête s'il n'a rien sorti. Tout
  // autre verdict ne change rien.
  void Resolve(const ro::sim::ArmoryVerdict& verdict, std::uint32_t now_ms);

  // LE RETRAIT DE CETTE PIÈCE EST RESTÉ SANS RÉPONSE : l'enchaînement
  // s'abandonne, et un verdict tardif ne le ranimera pas.
  void Drop(std::uint32_t piece_no);

  // LA DEMANDE À ÉMETTRE : la première pièce sortie que le sac tient, non
  // portée, à l'emplacement que sa visée choisit. Rendue une fois, son enchaînement s'achève. Une
  // pièce déjà portée achève le sien sans rien rendre ; une pièce en retard abandonne le sien, même
  // au sac.
  [[nodiscard]] std::optional<ArmoryWearDue> TakeDue(const ro::sim::Armory& armory,
                                                     const ro::sim::Inventory& bag,
                                                     std::uint32_t now_ms);

  // L'ARMURERIE N'EST PLUS TENUE : ses différences ne viendront plus, tout
  // s'abandonne.
  void Clear() noexcept { waiting_.clear(); }

  [[nodiscard]] bool empty() const noexcept { return waiting_.empty(); }

 private:
  struct Waiting {
    std::uint32_t piece_no = 0;
    // L'objet de la pièce au départ : il la retrouve au sac si sa ligne part.
    ro::sim::InventoryItem item;
    ArmoryWearAim aim;
    // L'instant du verdict qui l'a sortie ; vide tant qu'il n'est pas venu.
    std::optional<std::uint32_t> withdrawn_ms;
  };
  std::vector<Waiting> waiting_;
};

}  // namespace moonclient
