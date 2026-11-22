#pragma once

// LES OUTILS D'ÉCRITURE DES QUÊTES, joués : les verbes du staff que
// `world/quest_authoring_menu.h` offre dans le menu d'entité. Les copies vont
// au presse-papiers ; la pose écrit le delta des PNJ, et la conversation dit
// ce qui a été écrit.

#include <cstdint>
#include <optional>

#include "ro/render/actor_wardrobe.h"
#include "ro/sim/world_fwd.h"

#include "game/quest_stage.h"
#include "world/entity_menu.h"

namespace moonclient {

// La quête que le journal a choisie, dans les faits du menu.
void NoteChosenQuest(EntityMenuFacts& facts, const QuestStage& quests, const QuestWindows& windows);

// CE QUE LES VERBES ATTEIGNENT.
struct QuestAuthoringReach {
  ro::sim::World& world;
  const std::optional<ro::render::ActorWardrobe>& wardrobe;
  QuestStage& quests;
};

// Joue `verb` sur l'entité `target`, retenue à l'ouverture du menu ; faux pour
// un verbe qui n'est pas d'ici.
bool PlayQuestAuthoring(EntityVerb verb, const EntityMenuFacts& target, QuestAuthoringReach reach,
                        std::uint32_t now_ms);

}  // namespace moonclient
