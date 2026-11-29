#pragma once

#include <cstdint>

#include "ro/net/world_update.h"
#include "ro/sim/server_events.h"

namespace ro::net {

// ── LES ÉVÉNEMENTS EN COURS, SUR LE FIL ─────────────────────────────────────
//
// `ZC 0x0F71` porte l'état ENTIER : il part à l'arrivée sur une carte et à
// chaque changement, aux seules sessions vérifiées. Un genre que ce client ne
// connaît pas est sauté ; le détail arrive dans la page de code du serveur et
// se range en UTF-8. Rend `kUnhandled` pour le reste.
[[nodiscard]] FrameOutcome ApplyServerEventsFrame(const Frame& frame, sim::ServerEvents& events,
                                                  std::uint32_t now_ms);

}  // namespace ro::net
