// Les outils d'écriture des quêtes, joués. Voir l'en-tête.

#include "game/quest_authoring.h"

#include <string>

#include <SDL3/SDL.h>

#include "ro/core/i18n.h"
#include "ro/core/printed.h"
#include "ro/render/sprite_catalog.h"
#include "ro/sim/world.h"

#include "quest/quest_npc_node.h"

namespace moonclient {
namespace {

using ro::core::Tr;

// Le nom d'un objet tel que la table le donne, identifié ; à défaut, celui que
// le menu montrait.
[[nodiscard]] std::string ItemNameOf(const EntityMenuFacts& target,
                                     const std::optional<ro::render::ActorWardrobe>& wardrobe) {
  if (wardrobe.has_value()) {
    if (const ro::vfs::ItemEntry* entry = wardrobe->catalog().items.Find(target.item_id);
        entry != nullptr && !entry->name.empty()) {
      return entry->name;
    }
  }
  return target.name;
}

void Copy(const std::string& text) {
  if (!text.empty()) {
    SDL_SetClipboardText(text.c_str());
  }
}

void Pose(const EntityMenuFacts& target, QuestAuthoringReach reach, std::uint32_t now_ms) {
  const std::optional<QuestNpcPlace> place =
      QuestNpcPlaceOf(reach.world, target.id, reach.wardrobe);
  if (target.chosen_quest_id == 0 || !place.has_value()) {
    return;
  }
  const bool written = reach.quests.PoseNpc(target.chosen_quest_id, *place);
  const std::string said =
      written ? ro::core::Printed(Tr("Quête « %s » : NPC posé (%s, %d, %d), dans "
                                     "savedata\\quest_npc_delta.yml."),
                                  target.chosen_quest_title.c_str(), place->map_name.c_str(),
                                  place->cell_x, place->cell_y)
              : ro::core::Printed(Tr("Quête « %s » : le delta des NPC n'a pas pu s'écrire."),
                                  target.chosen_quest_title.c_str());
  reach.world.RecordChat(ro::sim::ChatKind::kServer, 0, said, now_ms);
}

}  // namespace

void NoteChosenQuest(EntityMenuFacts& facts, const QuestStage& quests,
                     const QuestWindows& windows) {
  QuestStage::ChosenQuest chosen = quests.Chosen(windows);
  facts.chosen_quest_id = chosen.quest_id;
  facts.chosen_quest_title = std::move(chosen.title);
}

bool PlayQuestAuthoring(EntityVerb verb, const EntityMenuFacts& target, QuestAuthoringReach reach,
                        std::uint32_t now_ms) {
  const ro::sim::Actor* const actor = reach.world.Find(target.id);
  switch (verb) {
    case EntityVerb::kCopyQuestNpcNode:
      Copy(QuestNpcNodeOf(reach.world, target.id, reach.wardrobe));
      return true;
    case EntityVerb::kCopyNaviTag:
      if (actor == nullptr) {
        return true;
      }
      Copy(target.family == EntityFamily::kMonster
               ? MonsterNaviTag(actor->name, reach.world.map_name(), actor->position.x,
                                actor->position.y, actor->look.job)
               : NpcNaviTag(actor->name, reach.world.map_name(), actor->position.x,
                            actor->position.y));
      return true;
    case EntityVerb::kCopyItemTag:
      if (target.item_id != 0) {
        Copy(ItemTag(ItemNameOf(target, reach.wardrobe), target.item_id));
      }
      return true;
    case EntityVerb::kPoseQuestNpc:
      Pose(target, reach, now_ms);
      return true;
    default:
      return false;
  }
}

}  // namespace moonclient
