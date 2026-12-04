#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "ro/sim/quest_log.h"
#include "ro/ui/quest_window.h"

#include "game/bug_report_context.h"
#include "quest/quest_atlas.h"
#include "quest/quest_catalog.h"
#include "quest/quest_memory.h"
#include "quest/recommended_catalog.h"

namespace moonclient {

// Ce que le journal des quêtes montrait quand le joueur a signalé un bug.
struct QuestBugScene {
  const ro::ui::QuestWindowState* window = nullptr;
  const ro::sim::QuestLog* log = nullptr;
  // Nuls quand leur fichier manque ou ne se lit pas ; `*_problem` dit pourquoi.
  const QuestCatalog* catalog = nullptr;
  std::string_view catalog_problem;
  const RecommendedCatalog* recommended = nullptr;
  const QuestAtlas* atlas = nullptr;
  std::string_view atlas_problem;
  // Ce que le client retient du personnage ; nul tant qu'on ne le connaît pas.
  const RememberedQuests* kept = nullptr;
  // La liste entière est arrivée dans cette session.
  bool list_received = false;
  // LA QUÊTE CHOISIE telle que le journal la montre : son PNJ et son lieu,
  // retouches du staff comprises, et si le staff y a retouché quelque chose.
  std::optional<QuestNpc> selected_npc;
  std::optional<QuestPlace> selected_place;
  bool selected_retouched = false;
  std::int64_t now_unix_s = 0;
};

// LE RAPPORT D'UN BUG DE QUÊTE, selon l'onglet que le joueur regardait :
//   - une quête choisie au journal ou dans l'historique : son état au journal
//     (active, échéance, chasses), ce que le serveur en a dit (achevée, raison
//     de sa sortie), sa fiche du catalogue, son PNJ et son lieu, son étape
//     dans l'atlas ;
//   - une affiche recommandée : l'affiche et l'étape dépliée de son parcours ;
//   - une quête de l'atlas : l'entrée, l'étape choisie, celles au journal.
// La vue de la fenêtre — onglet, filtre, recherche, comptes — l'accompagne
// toujours.
//
// ⚠ LE CONTEXTE TIENT DANS `kBugReportContextMostBytes`, que le serveur coupe
// sans relire : trop long, le rapport se recompose plus sobre — sans noms,
// puis sans chasses — plutôt que d'arriver tronqué.
[[nodiscard]] BugReportContext QuestBugReport(const QuestBugScene& scene);

}  // namespace moonclient
