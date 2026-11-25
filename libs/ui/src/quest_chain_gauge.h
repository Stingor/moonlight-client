#pragma once

#include "ro/ui/quest_window.h"

#include "quest_paint.h"

// LA JAUGE D'AVANCÉE D'UN PARCOURS, au bord droit d'une affiche de la liste.
//
// En-tête PRIVÉ. Les mesures sont en PIXELS D'ART.
namespace ro::ui::quest_window {

// Le côté de la boîte carrée qu'elle occupe.
inline constexpr float kChainGaugeSide = 32.0F;

// L'ANNEAU rempli de la part achevée, et au centre le compte — ou la coche,
// quand tout est fait. Bleu s'il avance, gris s'il n'est pas commencé, vert
// s'il est achevé. `left`, `top` : le coin de sa boîte.
void PaintChainGauge(const quest_paint::Painter& paint, float left, float top,
                     const QuestChainTally& tally);

// Ce que la jauge dit au survol.
void ChainGaugeTooltip(const QuestChainTally& tally);

}  // namespace ro::ui::quest_window
