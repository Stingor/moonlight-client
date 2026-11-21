#pragma once

#include <cstdint>
#include <span>

#include "ro/sim/inventory.h"
#include "ro/sim/world.h"
#include "ro/ui/inventory_window.h"

namespace moonclient {

// ── LA PLACE QUI RESTE DANS CHAQUE DESTINATION ─────────────────────────────
//
// Ce qu'un dépôt ou un retrait propose au plus : la pile source, bornée par la
// place que la destination garde sous la plus grande pile du serveur
// (`SessionSettings::item_amount_max`). Le serveur refuse un ajout qui la
// dépasserait.

// LA PLACE QUI RESTE DANS `into` POUR UNE PILE DE `item` : `most`, la plus
// grande pile du serveur, moins la première pile du même objet — même
// raffinement, mêmes cartes —, comme le serveur la cherche. `most` entier
// quand `into` n'en porte pas.
[[nodiscard]] int StackRoomIn(const ro::sim::Inventory& into, const ro::sim::InventoryItem& item,
                              std::int32_t most);

// POSE DANS CHAQUE CASE DE `from` la place de chacun des AUTRES contenants
// (`InventoryCellView::room_in_bag` et ses sœurs) : ce qu'un déplacement de la
// case y porte au plus.
void NoteMoveRooms(std::span<ro::ui::InventoryCellView> cells, const ro::sim::Inventory& from,
                   const ro::sim::World& world);

}  // namespace moonclient
