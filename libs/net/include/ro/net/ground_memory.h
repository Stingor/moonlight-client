#pragma once

#include <cstdint>

#include "ro/net/world_update.h"
#include "ro/sim/ground_memory.h"

namespace ro::net {

// LA MÉMOIRE DU SOL SUR LE FIL, aux seules sessions vérifiées : `ZC 0x0F8A`, l'âge de
// la neige et de la pluie, à l'arrivée sur une carte ; `ZC 0x0F8B`, les traces, à
// l'arrivée puis quand le joueur s'approche, en autant de trames qu'il en faut. Une
// trace d'une sorte ou d'une direction inconnue est sautée. Les traces s'AJOUTENT à
// `memory` ; l'âge remplace le précédent.
[[nodiscard]] FrameOutcome ApplyGroundMemoryFrame(const Frame& frame, sim::GroundMemory& memory,
                                                  std::uint32_t now_ms);

}  // namespace ro::net
