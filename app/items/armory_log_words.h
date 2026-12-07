#pragma once

#include <cstdint>
#include <ctime>
#include <string>

#include "ro/sim/armory_journal.h"
#include "ro/ui/armory_journal.h"

#include "items/armory_piece_views.h"

namespace moonclient {

// UNE LIGNE DU JOURNAL EN MOTS : l'heure locale, le geste, la pièce nommée
// comme dans les listes, le set, et qui — le personnage, ou le staff. Une
// action que ce client ne connaît pas se dit sobrement, sans son code.
// `now_s` : l'instant présent, qui dit l'année courante.
[[nodiscard]] ro::ui::ArmoryLogLineView ArmoryLogLineViewOf(const ro::sim::ArmoryLogLine& line,
                                                            const ArmoryTables& tables,
                                                            std::time_t now_s);

// L'HEURE LOCALE d'une ligne, jour et minute, et l'année quand ce n'est pas
// celle de `now_s` ; vide si elle ne se lit pas.
[[nodiscard]] std::string ArmoryLogWhen(std::uint32_t unix_s, std::time_t now_s);

}  // namespace moonclient
