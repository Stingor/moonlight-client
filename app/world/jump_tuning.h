#pragma once

#include "ro/sim/jump.h"
#include "ro/ui/staff_tools.h"

namespace moonclient {

// LA FORME DU SAUT QUE L'IMAGE EMPLOIE : celle de l'établi quand le staff la
// règle, celle du jeu sinon.
//
// Hors réglage, et à l'image où le staff demande de la rétablir, l'établi
// reçoit la forme du jeu : ses curseurs partent d'elle.
[[nodiscard]] ro::sim::JumpShape TunedJumpShape(ro::ui::StaffJumpShape& staff_jump,
                                                bool staff_tools);

}  // namespace moonclient
