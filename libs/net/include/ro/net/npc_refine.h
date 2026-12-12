#pragma once

#include <cstdint>

#include "ro/core/error.h"
#include "ro/net/connection.h"
#include "ro/net/world_update.h"
#include "ro/sim/inventory.h"
#include "ro/sim/npc_refine.h"

namespace ro::net {

// L'AFFINAGE PAR PNJ, SUR LE FIL.
//
// L'ouverture, la proposition et le résultat sont à lui. Les changements de
// carte, il les lit sans les prendre : ils le ferment en silence. Le refus
// d'achat faute de zenys n'est à lui que s'il attend une réponse.
//
// 🔴 LE RÉSULTAT CORRIGE LE SAC, FENÊTRE OUVERTE OU NON : le serveur ne renvoie
// pas la pièce affinée par la fenêtre, et donne son niveau d'après. Un affinage
// par script le renvoie aussi, et la pièce suit alors par ses propres trames.
[[nodiscard]] FrameOutcome ApplyNpcRefineFrame(const Frame& frame, sim::NpcRefine& refine,
                                               sim::Inventory& bag);

// Demande au serveur ce que coûte la pièce qu'on vient de choisir, une fois.
void AskNpcRefineOffer(Connection& link, sim::NpcRefine& refine);

// « Affine la pièce choisie. » Refuse d'émettre ce que
// `sim::CheckNpcRefineRequest` rejette : le serveur ne répondrait pas.
[[nodiscard]] core::Result<void> RequestNpcRefine(Connection& link, sim::NpcRefine& refine,
                                                  sim::NpcRefineAttempt attempt,
                                                  const sim::Inventory& bag, std::int64_t zeny,
                                                  bool refineable);

// Émet la fermeture due (`sim::NpcRefine::TakeFarewell`).
void SayNpcRefineFarewell(Connection& link, sim::NpcRefine& refine);

}  // namespace ro::net
