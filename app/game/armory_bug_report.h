#pragma once

#include "ro/ui/armory_window.h"

#include "game/bug_report_context.h"

namespace moonclient {

// LE RAPPORT D'UN BUG DE L'ARMURERIE, selon ce que la fenêtre montrait :
//   - ce que la session tient — chargement, blocage par un autre compte,
//     verrou absent, liste incomplète — et les comptes : pièces, sets, objets
//     du sac, plafonds ;
//   - l'onglet et la recherche commune ;
//   - ce que l'onglet montre : la fiche de set ouverte et sa place visée, les
//     filtres et le tri des pièces, les comptes de « Sur moi », les filtres des
//     costumes ;
//   - la question « combien » d'un geste groupé, et le dernier verdict.
// ⚠ LES ORDRES SE LISENT DANS L'ÉTAT DE LA FENÊTRE TEL QUE L'IMAGE L'A DESSINÉ :
// à composer avant que l'armurerie n'applique les gestes de cette image.
[[nodiscard]] BugReportContext ArmoryBugReport(const ro::ui::ArmoryWindowState& window,
                                               const ro::ui::ArmoryView& view);

}  // namespace moonclient
