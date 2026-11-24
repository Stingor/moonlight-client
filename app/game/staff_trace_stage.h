#pragma once

#include <cstdint>
#include <string>

#include "ro/net/connection.h"
#include "ro/net/staff_trace.h"
#include "ro/sim/world_fwd.h"
#include "ro/ui/staff_tools.h"

namespace moonclient {

// LE TRACEUR DU STAFF, côté partie : la ligne qu'une annonce écrit dans la
// conversation, et les cases de l'établi qui l'allument au serveur.

// La couleur des lignes du traceur : un cyan qu'aucune autre ligne ne prend.
inline constexpr std::uint32_t kStaffTraceChatColor = 0x66DDFF;

// LA LIGNE D'UNE ANNONCE, traduite : « [Trace] perso ep13_dorance : 2 -> 3 —
// PNJ Dorance#ep13 ». Une chaîne se montre entre guillemets, un tableau avec
// son indice, une quête par ses états.
[[nodiscard]] std::string StaffTraceLine(const ro::net::StaffTraceNotice& notice);

// Écrit l'annonce dans la conversation, sous la case du traceur. Rend vrai si
// elle s'est écrite : sans le droit du staff, elle ne s'écrit pas.
//
// ⚠ `staff` EST LE DROIT DE L'IMAGE (`SessionRights::staff_tools`) : le serveur
// garde déjà la porte, mais un compte rétrogradé en cours de session ne doit
// plus rien voir.
[[nodiscard]] bool RecordStaffTrace(const ro::net::StaffTraceNotice& notice, bool staff,
                                    ro::sim::World& world, std::uint32_t now_ms);

// LES CASES DE L'ÉTABLI : pose ce que le serveur a annoncé, puis envoie ce que
// le staff a demandé à l'image d'avant, et le tient d'avance pour fait — le
// serveur ne renvoie pas un réglage que le client lui a dit.
void AdvanceStaffTrace(ro::ui::StaffToolsState& tools, ro::net::Connection& link,
                       ro::sim::World& world, bool staff);

}  // namespace moonclient
