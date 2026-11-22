#pragma once

// LES OUTILS D'ÉCRITURE DES QUÊTES, dans « Outils du staff » du menu d'entité :
// les balises à coller dans un texte du jeu, le nœud `npc:` d'une quête, et la
// pose d'un PNJ sur la quête que le journal a choisie.

#include <string>
#include <vector>

#include "world/entity_menu.h"

namespace moonclient {

// UNE LIGNE DU SOUS-MENU. Les textes sont déjà traduits.
struct QuestAuthoringLine {
  std::string label;
  EntityVerb verb = EntityVerb::kNone;
  const char* tip = nullptr;
  // Non nul : la ligne est grisée, et voici pourquoi.
  const char* refusal = nullptr;
};

// Les lignes que mérite cette entité, dans leur ordre ; aucune pour une famille
// qui n'a rien à écrire.
[[nodiscard]] std::vector<QuestAuthoringLine> QuestAuthoringLines(const EntityMenuFacts& facts);

}  // namespace moonclient
