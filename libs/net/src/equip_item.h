#pragma once

#include "ro/proto/map_packets.h"
#include "ro/sim/inventory.h"

// UNE PIÈCE D'ÉQUIPEMENT TELLE QUE LES LISTES LA DÉCRIVENT (`EQUIPITEM_INFO`),
// traduite en objet du monde. Le sac, le coffre, la fiche d'un autre joueur et
// l'armurerie la reçoivent sous la même forme : une seule traduction les sert.
//
// En-tête PRIVÉ de `libs/net/src`.

namespace ro::net {

[[nodiscard]] sim::InventoryItem ItemFromEquip(const proto::EquipitemInfo& entry);

}  // namespace ro::net
