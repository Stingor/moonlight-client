#pragma once

// LA VUE D'UN PARCOURS : son état pour un personnage, mis en forme pour le
// journal (`ro::ui::QuestChainView`). Voir `quest_chain.h`.

#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <string>
#include <vector>

#include "ro/ui/quest_window.h"

#include "quest/quest_chain.h"

namespace moonclient {

// LES TAMPONS OÙ LA VUE POINTE. ⚠ ILS NE BOUGENT PLUS une fois la vue composée :
// les listes vivent dans des `deque`, qui ne déplacent rien en grandissant.
struct QuestChainBuffers {
  ro::ui::QuestChainView view;
  std::vector<ro::ui::QuestChainStepView> steps;
  std::vector<ro::ui::QuestChainLineView> lines;
  std::deque<std::vector<std::size_t>> rank_lists;
  std::deque<std::vector<std::span<const std::size_t>>> stop_lists;
  std::deque<std::vector<std::string>> hint_lists;
  std::deque<std::string> texts;
  // Les fiches de l'atlas de chaque étape, que `QuestStage` pose après coup.
  std::deque<std::vector<ro::ui::QuestAtlasLinkView>> atlas_lists;
  std::deque<std::vector<ro::ui::QuestNpcView>> npc_lists;
  std::vector<std::string> variables;
  std::vector<std::size_t> line_of_step;
  std::vector<std::size_t> suggestions;

  void Clear();
};

// LA VUE DE CE PARCOURS pour ces faits : rend `into.view`, dont les vues
// pointent dans `chain` et dans `into` — valables tant que ni l'un ni l'autre
// ne change.
const ro::ui::QuestChainView& ComposeQuestChain(const QuestChain& chain,
                                                const QuestChainFacts& facts,
                                                QuestChainBuffers& into);

// L'AVANCÉE SEULE de ce parcours pour ces faits, sans composer sa vue : la
// même règle de compte que `ComposeQuestChain`.
[[nodiscard]] ro::ui::QuestChainTally TallyQuestChain(const QuestChain& chain,
                                                      const QuestChainFacts& facts);

}  // namespace moonclient
