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
// grande pile du serveur, moins la pile qui recevrait l'objet — la même en
// tout ce que le serveur compare et que le client connaît. `most` entier quand
// `into` n'en porte pas : une case neuve.
//
// ⚠ DEUX CHOSES ÉCHAPPENT AU CLIENT : l'identifiant unique d'un objet, qui
// sépare deux piles par ailleurs identiques, et la limite `Stack:` de la base
// des objets, qui borne certaines piles sous `MAX_AMOUNT` (flèches, potions).
// Le serveur reste seul juge de ces deux-là.
[[nodiscard]] int StackRoomIn(const ro::sim::Inventory& into, const ro::sim::InventoryItem& item,
                              std::int32_t most);

// POSE DANS CHAQUE CASE DE `from` la place de chacun des AUTRES contenants
// (`InventoryCellView::room_in_bag` et ses sœurs) : ce qu'un déplacement de la
// case y porte au plus.
void NoteMoveRooms(std::span<ro::ui::InventoryCellView> cells, const ro::sim::Inventory& from,
                   const ro::sim::World& world);

}  // namespace moonclient
