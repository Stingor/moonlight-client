#pragma once

// « ASSIGNER CETTE PLACE », au Ctrl+Alt+clic droit d'un modèle ou du sol, pour
// le staff : la case visée devient le lieu de la quête que le journal a
// choisie — le nœud `place:` du delta des quêtes (`quest/quest_delta.h`).

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "ro/sim/world_fwd.h"
#include "ro/ui/entity_menu.h"

#include "quest/quest_catalog.h"

namespace ro::formats {
class GndMap;
}  // namespace ro::formats

namespace ro::render {
struct MapScene;
}  // namespace ro::render

namespace moonclient {

class QuestStage;

// CE QUE LA LIGNE ASSIGNERA, retenu à l'ouverture du menu.
struct PendingQuestPlace {
  std::uint32_t quest_id = 0;
  std::string quest_title;
  QuestPlace place;
};

// Le point du monde où se pose le modèle de ce rang : l'origine de sa pose.
[[nodiscard]] std::array<float, 3> ModelWorldPoint(const ro::render::MapScene& scene,
                                                   std::size_t model_index);

// La ligne, ajoutée à `built`, pour la case de `world_point` (repère du monde)
// sur la carte `map_name`. `quest_id` nul : aucune quête choisie, la ligne est
// grisée. `pending` retient ce qu'elle assignera, ou se vide.
void OfferQuestPlace(ro::ui::EntityMenuView& built, std::optional<PendingQuestPlace>& pending,
                     const ro::formats::GndMap& gnd, std::string_view map_name,
                     const std::array<float, 3>& world_point, std::uint32_t quest_id,
                     std::string_view quest_title);

// Vrai quand `verb` est cette ligne : le lieu se pose dans le delta, et la
// conversation dit ce qui a été écrit.
bool PlayQuestPlace(int verb, std::optional<PendingQuestPlace>& pending, QuestStage& quests,
                    ro::sim::World& world, std::uint32_t now_ms);

}  // namespace moonclient
