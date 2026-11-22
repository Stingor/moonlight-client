#pragma once

// LES PNJ POSÉS SUR DES QUÊTES depuis le jeu, par « Poser sur la quête
// choisie » : un delta de `quests.yml`, dans `savedata\quest_npc_delta.yml`.
//
// Le client ne touche jamais à `quests.yml` : il écrit le delta, et le journal
// préfère ses PNJ à ceux du catalogue dès la pose. Le script
// `scripts/yaml_tables/apply_quest_npc_delta.py` le fusionne dans le fichier versionné.
//
// Le delta a le schéma de `quests.yml`, réduit au titre — pour la relecture —
// et au nœud `npc:`.

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "quest/quest_npc_node.h"

namespace moonclient {

inline constexpr std::string_view kQuestNpcDeltaFileName = "quest_npc_delta.yml";

// UNE QUÊTE ET SON PNJ, tels que le staff les a posés.
struct QuestNpcPose {
  std::uint32_t quest_id = 0;
  // Le titre que montrait le journal ; il ne sert qu'à relire le delta.
  std::string title;
  QuestNpcPlace place;
};

[[nodiscard]] std::filesystem::path QuestNpcDeltaPath(const std::filesystem::path& client_root);

// Les poses d'un texte, rangées par quête. Un texte illisible, ou une entrée
// sans carte, ne donne rien : le delta est un outil, pas une donnée du jeu.
[[nodiscard]] std::vector<QuestNpcPose> ParseQuestNpcDelta(std::string_view text);

// Le texte du delta, en-tête compris : il dit d'où il vient et comment le
// fusionner.
[[nodiscard]] std::string QuestNpcDeltaText(const std::vector<QuestNpcPose>& poses);

// La pose remplace celle de la même quête, ou s'ajoute ; l'ordre des quêtes
// reste croissant.
void PutQuestNpcPose(std::vector<QuestNpcPose>& poses, QuestNpcPose pose);

// Le delta du disque ; vide s'il manque.
[[nodiscard]] std::vector<QuestNpcPose> LoadQuestNpcDelta(const std::filesystem::path& client_root);
// Faux si l'écriture a échoué ; la raison va au journal.
bool SaveQuestNpcDelta(const std::filesystem::path& client_root,
                       const std::vector<QuestNpcPose>& poses);

}  // namespace moonclient
