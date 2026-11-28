#pragma once

// LES RETOUCHES DES QUÊTES faites depuis le jeu par le staff : un delta de
// `quests.yml`, dans `savedata\quest_delta.yml`.
//
// Trois gestes l'écrivent : « Poser sur la quête choisie », au menu d'un NPC,
// qui donne son nœud `npc:` à une quête ; « Assigner cette place », au
// Ctrl+Alt+clic droit d'un modèle ou du sol (`game/quest_place_menu.h`), qui
// lui donne son nœud `place:` ;
// et « Modifier la quête », au journal, qui retouche son titre, son résumé ou
// sa description — balises comprises.
//
// Le client ne touche jamais à `quests.yml` : il écrit le delta, et le journal
// préfère ses retouches au catalogue dès qu'elles sont posées. Le script
// `scripts/yaml_tables/apply_quest_delta.py` les fusionne dans le fichier
// versionné, puis vide le delta.
//
// Le delta a le schéma de `quests.yml`, réduit aux champs retouchés. Un champ
// absent n'est pas demandé.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "quest/quest_catalog.h"
#include "quest/quest_npc_node.h"

namespace moonclient {

inline constexpr std::string_view kQuestDeltaFileName = "quest_delta.yml";

// LES TEXTES D'UNE QUÊTE, tels que le catalogue les tient : la description
// garde ses sauts de ligne et son balisage.
struct QuestTexts {
  std::string title;
  std::string summary;
  std::string description;
};

// UNE QUÊTE ET SES RETOUCHES.
struct QuestDeltaEntry {
  std::uint32_t quest_id = 0;
  // La langue des textes retouchés : celle du catalogue au moment de la
  // retouche. Un champ multilingue de `quests.yml` ne change que dans celle-là.
  std::string language;
  std::optional<std::string> title;
  std::optional<std::string> summary;
  std::optional<std::string> description;
  std::optional<QuestNpcPlace> npc;
  std::optional<QuestPlace> place;

  [[nodiscard]] bool retouches_text() const noexcept {
    return title.has_value() || summary.has_value() || description.has_value();
  }
  [[nodiscard]] bool empty() const noexcept {
    return !retouches_text() && !npc.has_value() && !place.has_value();
  }
};

[[nodiscard]] std::filesystem::path QuestDeltaPath(const std::filesystem::path& client_root);

// Les entrées d'un texte, rangées par quête. Un texte illisible ne donne rien,
// une entrée sans retouche, PNJ ni lieu non plus : le delta est un outil, pas une
// donnée du jeu.
[[nodiscard]] std::vector<QuestDeltaEntry> ParseQuestDelta(std::string_view text);

// Le texte du delta, en-tête compris : il dit d'où il vient et comment le
// fusionner.
[[nodiscard]] std::string QuestDeltaText(const std::vector<QuestDeltaEntry>& entries);

// L'entrée de la quête, ou nul.
[[nodiscard]] const QuestDeltaEntry* FindQuestDelta(const std::vector<QuestDeltaEntry>& entries,
                                                    std::uint32_t quest_id);

// LE PNJ POSÉ sur la quête : il remplace celui d'avant, les textes restent.
void PutQuestNpc(std::vector<QuestDeltaEntry>& entries, std::uint32_t quest_id,
                 const QuestNpcPlace& place);

// LE LIEU ASSIGNÉ à la quête : il remplace celui d'avant, le reste demeure.
void PutQuestPlace(std::vector<QuestDeltaEntry>& entries, std::uint32_t quest_id,
                   const QuestPlace& place);

// LES TEXTES RETOUCHÉS : seul ce qui diffère de `catalog` est retenu, et ce qui
// lui revient égal est oublié. Une entrée qui n'a plus rien disparaît.
void PutQuestTexts(std::vector<QuestDeltaEntry>& entries, std::uint32_t quest_id,
                   std::string_view language, const QuestTexts& wanted, const QuestTexts& catalog);

// Les retouches de texte de la quête oubliées ; son PNJ et son lieu restent.
void ForgetQuestTexts(std::vector<QuestDeltaEntry>& entries, std::uint32_t quest_id);

// Le delta du disque ; vide s'il manque.
[[nodiscard]] std::vector<QuestDeltaEntry> LoadQuestDelta(const std::filesystem::path& client_root);
// Faux si l'écriture a échoué ; la raison va au journal.
bool SaveQuestDelta(const std::filesystem::path& client_root,
                    const std::vector<QuestDeltaEntry>& entries);

}  // namespace moonclient
