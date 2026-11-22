// Le nœud `npc:` d'une quête. Voir l'en-tête.

#include "quest/quest_npc_node.h"

#include <format>
#include <string>

#include "ro/render/sprite_catalog.h"
#include "ro/sim/world.h"
#include "ro/ui/rich_text.h"

namespace moonclient {
namespace {

// Les champs de la charge d'un lieu (voir `ro/ui/rich_text.h`) : la cible —
// le PNJ de la case, ou les apparitions d'une classe de monstre —, le trajet
// permis, et l'ouverture de la fenêtre de navigation.
constexpr int kCellTarget = 0;
constexpr int kMapTarget = 1;
constexpr int kNpcTarget = 2;
constexpr int kMonsterTarget = 3;
constexpr int kTransportRoute = 101;
constexpr int kNoWindow = 0;
constexpr int kOpenWindow = 1;
// Le dièse ouvre la partie cachée d'un nom de PNJ.
constexpr char kHiddenNameMark = '#';

}  // namespace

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

std::optional<QuestNpcPlace> QuestNpcPlaceOf(
    const ro::sim::World& world, std::uint32_t actor_id,
    const std::optional<ro::render::ActorWardrobe>& wardrobe) {
  const ro::sim::Actor* const actor = world.Find(actor_id);
  if (actor == nullptr) {
    return std::nullopt;
  }
  const std::unordered_map<std::uint32_t, std::string> none;
  const auto& classes = wardrobe.has_value() ? wardrobe->catalog().tables.class_sprites : none;
  return QuestNpcPlace{.sprite = QuestNpcSprite(classes, actor->look.job),
                       .map_name = world.map_name(),
                       .cell_x = actor->position.x,
                       .cell_y = actor->position.y};
}

std::string QuestNpcNodeOf(const ro::sim::World& world, std::uint32_t actor_id,
                           const std::optional<ro::render::ActorWardrobe>& wardrobe) {
  const std::optional<QuestNpcPlace> place = QuestNpcPlaceOf(world, actor_id, wardrobe);
  return place.has_value() ? QuestNpcNode(*place) : std::string();
}

std::string NpcNaviTag(std::string_view npc_name, std::string_view map_name, int cell_x,
                       int cell_y) {
  const std::string_view shown = npc_name.substr(0, npc_name.find(kHiddenNameMark));
  return std::format("<NAVI>{}<INFO>{},{},{},{},{},{}</INFO></NAVI>", shown, map_name, cell_x,
                     cell_y, kNpcTarget, kTransportRoute, kNoWindow);
}

std::string MonsterNaviTag(std::string_view monster_name, std::string_view map_name, int cell_x,
                           int cell_y, std::uint32_t monster_class) {
  return std::format("<NAVI>{}<INFO>{},{},{},{},{},{},{}</INFO></NAVI>", monster_name, map_name,
                     cell_x, cell_y, kMonsterTarget, kTransportRoute, kOpenWindow, monster_class);
}

std::string PlaceNaviTag(std::string_view shown_name, std::string_view map_name, int cell_x,
                         int cell_y) {
  const bool whole_map = cell_x == 0 && cell_y == 0;
  return std::format("<NAVI>{}<INFO>{},{},{},{},{},{}</INFO></NAVI>",
                     shown_name.empty() ? map_name : shown_name, map_name, cell_x, cell_y,
                     whole_map ? kMapTarget : kCellTarget, kTransportRoute, kNoWindow);
}

std::string MonsterSearchNaviTag(std::string_view monster_name) {
  std::string term(monster_name);
  std::erase(term, ',');
  return std::format("<NAVI>{}<INFO>{},0,0,{},{}</INFO></NAVI>", monster_name, term,
                     static_cast<int>(ro::ui::RichPlaceSearch::kMonsters),
                     ro::ui::kRichPlaceSearchCode);
}

std::string ItemTag(std::string_view item_name, std::uint32_t item_id) {
  return std::format("<ITEM>[{}]<INFO>{}</INFO></ITEM>", item_name, item_id);
}

std::string ItemTagOf(std::uint32_t item_id,
                      const std::optional<ro::render::ActorWardrobe>& wardrobe,
                      std::string_view shown_name) {
  if (wardrobe.has_value()) {
    if (const ro::vfs::ItemEntry* entry = wardrobe->catalog().items.Find(item_id);
        entry != nullptr && !entry->name.empty()) {
      return ItemTag(entry->name, item_id);
    }
  }
  return ItemTag(shown_name, item_id);
}

}  // namespace moonclient
