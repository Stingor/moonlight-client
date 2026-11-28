// La ligne qui assigne une case à une quête. Voir l'en-tête.

#include "game/quest_place_menu.h"

#include <utility>

#include <glm/vec3.hpp>

#include "ro/core/i18n.h"
#include "ro/core/printed.h"
#include "ro/formats/gnd.h"
#include "ro/render/map_effect_math.h"
#include "ro/render/map_scene.h"
#include "ro/render/terrain_mesh.h"
#include "ro/sim/world.h"

#include "game/quest_stage.h"

namespace moonclient {
namespace {

using ro::core::Tr;

// La ligne de la quête, au-delà de toutes celles de l'éditeur : le même menu
// les porte.
constexpr int kQuestPlaceVerb = 1000;

}  // namespace

std::array<float, 3> ModelWorldPoint(const ro::render::MapScene& scene, std::size_t model_index) {
  const std::array<float, 3>& native = scene.rsw.models()[model_index].position;
  const glm::vec3 world = ro::render::MapEffectFrame{scene.gnd.width(), scene.gnd.height()}.ToWorld(
      glm::vec3(native[0], native[1], native[2]));
  return {world.x, world.y, world.z};
}

void OfferQuestPlace(ro::ui::EntityMenuView& built, std::optional<PendingQuestPlace>& pending,
                     const ro::formats::GndMap& gnd, std::string_view map_name,
                     const std::array<float, 3>& world_point, std::uint32_t quest_id,
                     std::string_view quest_title) {
  pending.reset();
  const std::array<std::int32_t, 2> cell =
      ro::render::CellAtPosition(gnd, world_point[0], world_point[2]);
  if (cell[0] < 0 || cell[1] < 0) {
    return;
  }
  const QuestPlace place{.map_name = std::string(map_name), .cell_x = cell[0], .cell_y = cell[1]};
  const std::string title(quest_title);
  built.items.push_back(ro::ui::EntityMenuItem{
      .label = quest_id != 0 ? ro::core::Printed(Tr("Assigner cette place à « %s »"), title.c_str())
                             : std::string(Tr("Assigner cette place à la quête choisie")),
      .verb = kQuestPlaceVerb,
      .separator = true,
      .staff = true,
      .disabled = quest_id == 0,
      .tip = quest_id != 0
                 ? ro::core::Printed(
                       Tr("La case (%s, %d, %d) devient le lieu de la quête choisie dans le "
                          "journal : le delta savedata\\quest_delta.yml la retient, et le journal "
                          "la montre aussitôt. scripts/yaml_tables/apply_quest_delta.py la "
                          "fusionne dans quests.yml."),
                       place.map_name.c_str(), place.cell_x, place.cell_y)
                 : std::string(Tr("Choisissez d'abord une quête dans le journal des quêtes."))});
  if (quest_id != 0) {
    pending = PendingQuestPlace{.quest_id = quest_id, .quest_title = title, .place = place};
  }
}

bool PlayQuestPlace(int verb, std::optional<PendingQuestPlace>& pending, QuestStage& quests,
                    ro::sim::World& world, std::uint32_t now_ms) {
  if (verb != kQuestPlaceVerb) {
    return false;
  }
  const std::optional<PendingQuestPlace> asked = std::exchange(pending, std::nullopt);
  if (!asked.has_value()) {
    return true;
  }
  const QuestPlace& place = asked->place;
  const std::string said =
      quests.PosePlace(asked->quest_id, place)
          ? ro::core::Printed(Tr("Quête « %s » : lieu assigné (%s, %d, %d), dans "
                                 "savedata\\quest_delta.yml."),
                              asked->quest_title.c_str(), place.map_name.c_str(), place.cell_x,
                              place.cell_y)
          : ro::core::Printed(Tr("Quête « %s » : le delta des quêtes n'a pas pu s'écrire."),
                              asked->quest_title.c_str());
  world.RecordChat(ro::sim::ChatKind::kServer, 0, said, now_ms);
  return true;
}

}  // namespace moonclient
