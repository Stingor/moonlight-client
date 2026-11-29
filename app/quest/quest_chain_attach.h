#pragma once

// CE QU'UNE ÉTAPE DE PARCOURS COMPOSÉE APPREND APRÈS COUP de l'atlas et du
// catalogue, que la vue du parcours (`quest/quest_chain_view.h`) ne connaît
// pas. Les deux passes écrivent dans `into.steps`, au rang de `chain.steps`.

#include "quest/quest_atlas.h"
#include "quest/quest_catalog.h"
#include "quest/quest_chain.h"
#include "quest/quest_chain_view.h"

namespace moonclient {

// LES FICHES DE L'ATLAS de chaque étape : celles qui comptent l'une de ses
// quêtes, dans l'ordre de ses quêtes, celle où l'on en est d'abord.
void AttachAtlasLinks(const QuestChain& chain, const QuestAtlas& atlas, const QuestCatalog* catalog,
                      const QuestChainFacts& facts, QuestChainBuffers& into);

// OÙ L'ON EN EST dans chaque étape en cours : la quête, son rang, et — quand
// le guide de l'étape ne dit rien — le PNJ que l'atlas désigne : celui qui pose
// la quête suivante quand la quête est au journal, sinon celui qui pose la
// quête à prendre.
void AttachStepProgress(const QuestChain& chain, const QuestAtlas* atlas,
                        const QuestCatalog* catalog, const QuestChainFacts& facts,
                        QuestChainBuffers& into);

}  // namespace moonclient
