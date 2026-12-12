#pragma once

#include <cstdint>
#include <vector>

#include "ro/sim/world.h"

#include "game/interface_sound.h"

namespace moonclient {

// La couleur de l'avis dans la conversation, en `0xRRGGBB` : le jaune du client
// d'origine.
inline constexpr std::uint32_t kPvpRankNewsColor = 0xFFFF00;

// LE CHANGEMENT DE NOTRE RANG PVP, lu une fois : l'avis d'une entrée dans les
// dix premiers ou d'une sortie, écrit dans la conversation, et le son de tout
// changement, rendu pour que la partie le joue. Rien, sans changement.
[[nodiscard]] std::vector<InterfaceSoundFile> AnnouncePvpRankChange(ro::sim::World& world,
                                                                    std::uint32_t now_ms);

}  // namespace moonclient
