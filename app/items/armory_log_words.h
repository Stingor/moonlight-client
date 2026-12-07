#pragma once

#include <cstdint>
#include <string>

#include "ro/sim/armory_journal.h"
#include "ro/ui/armory_journal.h"

#include "items/armory_piece_views.h"

namespace moonclient {

// UNE LIGNE DU JOURNAL EN MOTS : l'heure locale, le geste, la pièce nommée
// comme dans les listes, le set, et qui — le personnage, ou le staff. Une
// action que ce client ne connaît pas se dit sobrement, sans son code.
[[nodiscard]] ro::ui::ArmoryLogLineView ArmoryLogLineViewOf(const ro::sim::ArmoryLogLine& line,
                                                            const ArmoryTables& tables);

// L'HEURE LOCALE d'une ligne, jour et minute ; vide si elle ne se lit pas.
[[nodiscard]] std::string ArmoryLogWhen(std::uint32_t unix_s);

}  // namespace moonclient
