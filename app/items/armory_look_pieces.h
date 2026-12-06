#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "ro/sim/armory_looks.h"
#include "ro/ui/armory_window.h"

namespace moonclient {

// QUELLE PIÈCE DE L'ARMURERIE PORTE CHAQUE LOOK.
//
// LA RÈGLE DU CATALOGUE : les costumes qui portent le même sprite font un seul
// look, désigné par le plus petit numéro d'objet du groupe ; un costume sans
// sprite est un look à lui seul. Une pièce porte donc un look si elle EST son
// représentant, ou si c'est un costume du même genre — coiffe ou cape — et du
// même sprite.
//
// ⚠ UN ÉQUIPEMENT QUI N'EST PAS UN COSTUME n'ouvre aucun look, même s'il
// partage le sprite d'une coiffe : il n'est pas du catalogue.

// LE SPRITE QU'UN OBJET DONNE PORTÉ, tel que le catalogue des looks le compte ;
// zéro sans sprite ou pour un objet inconnu.
using ArmoryItemSprite = std::function<std::uint32_t(std::uint32_t item_id)>;

// Pour chaque look de `looks`, au même rang, le rang dans `pieces` de la pièce
// qui le porte, la mieux placée : rangée, puis sur moi, puis sur un autre
// perso ; à place égale, la première. Vide : aucune. Une pièce perdue ne
// compte pas.
[[nodiscard]] std::vector<std::optional<std::size_t>> ArmoryLookPiecesOf(
    std::span<const ro::sim::ArmoryLook> looks, std::span<const ro::ui::ArmoryPieceView> pieces,
    const ArmoryItemSprite& sprite_of);

}  // namespace moonclient
