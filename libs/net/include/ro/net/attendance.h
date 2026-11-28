#pragma once

#include <cstdint>

#include "ro/core/error.h"
#include "ro/net/connection.h"
#include "ro/net/world_update.h"
#include "ro/sim/attendance.h"

namespace ro::net {

// ── LA PRÉSENCE, SUR LE FIL ─────────────────────────────────────────────────
//
// `ZC 0x0F6F` porte tout l'état du cycle et le calendrier ; il répond aux deux
// demandes, et part de lui-même à la connexion quand le jour n'est pas pris.
// Rend `kUnhandled` pour le reste.
[[nodiscard]] FrameOutcome ApplyAttendanceFrame(const Frame& frame, sim::Attendance& attendance,
                                                std::uint32_t now_ms);

// « Montre-moi la présence. »
core::Result<void> RequestAttendance(Connection& link);

// « Je réclame le jour. » Refuse d'émettre ce que `sim::Attendance::CanClaim`
// rejette : le serveur répondrait « déjà réclamé ».
core::Result<void> ClaimAttendance(Connection& link, sim::Attendance& attendance);

// « Je récupère ici ce que j'ai réclamé sur le site. » Tout va au personnage
// qui envoie ; refuse d'émettre quand rien n'attend.
core::Result<void> CollectAttendance(Connection& link, sim::Attendance& attendance);

}  // namespace ro::net
