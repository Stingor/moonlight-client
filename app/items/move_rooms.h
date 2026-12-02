#pragma once

#include <cstdint>
#include <span>
#include <string_view>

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

// LA PLACE QUI RESTE DANS LE COFFRE DE COMPTE, qui empile autrement que le sac
// (serveur, `storage_additem`) : une pile du même objet qui a la place, où
// qu'elle soit, sinon une case libre. D'où `most` entier tant qu'une case est
// libre, et sinon la plus grande place sous une pile du même objet. `most` est
// la plus grande pile du coffre (`SessionSettings::StorageAmountMax`).
// `partition` : la partition affichée, où le serveur empile — seules ses piles
// comptent ; -1 quand le serveur ne sert pas les partitions.
[[nodiscard]] int StorageRoomIn(const ro::sim::Inventory& storage,
                                const ro::sim::InventoryItem& item, std::int32_t most,
                                int partition = -1);

// LE NOM QUE LE SERVEUR DONNE AU COFFRE DE GUILDE, fixe (`storage.cpp`,
// `clif_storagelist(..., "Guild Storage")`) : seul indice que le contenant
// ouvert est celui de la guilde, qui garde la pile et l'empilage du sac.
inline constexpr std::string_view kGuildStorageName = "Guild Storage";
[[nodiscard]] bool IsGuildStorage(const ro::sim::Inventory& storage) noexcept;

// POSE DANS CHAQUE CASE DE `from` la place de chacun des AUTRES contenants
// (`InventoryCellView::room_in_bag` et ses sœurs) : ce qu'un déplacement de la
// case y porte au plus.
void NoteMoveRooms(std::span<ro::ui::InventoryCellView> cells, const ro::sim::Inventory& from,
                   const ro::sim::World& world);

}  // namespace moonclient
