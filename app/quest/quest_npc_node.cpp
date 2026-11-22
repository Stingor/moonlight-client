// Le nœud `npc:` d'une quête. Voir l'en-tête.

#include "quest/quest_npc_node.h"

#include <format>

#include "ro/render/sprite_catalog.h"
#include "ro/sim/world.h"

namespace moonclient {

std::string QuestNpcSprite(const std::unordered_map<std::uint32_t, std::string>& class_sprites,
                           std::uint32_t job) {
  if (const auto named = class_sprites.find(job);
      named != class_sprites.end() && !named->second.empty()) {
    return named->second;
  }
  return std::to_string(job);
}

std::string QuestNpcNode(const QuestNpcPlace& place) {
  return std::format("    npc:\n      sprite: {}\n      map: {}\n      x: {}\n      y: {}\n",
                     place.sprite, place.map_name, place.cell_x, place.cell_y);
}

std::string QuestNpcNodeOf(const ro::sim::World& world, std::uint32_t actor_id,
                           const std::optional<ro::render::ActorWardrobe>& wardrobe) {
  const ro::sim::Actor* const actor = world.Find(actor_id);
  if (actor == nullptr) {
    return {};
  }
  const std::unordered_map<std::uint32_t, std::string> none;
  const auto& classes = wardrobe.has_value() ? wardrobe->catalog().tables.class_sprites : none;
  return QuestNpcNode(QuestNpcPlace{.sprite = QuestNpcSprite(classes, actor->look.job),
                                    .map_name = world.map_name(),
                                    .cell_x = actor->position.x,
                                    .cell_y = actor->position.y});
}

}  // namespace moonclient
