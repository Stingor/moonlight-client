// LE MENU DE CTRL+ALT+CLIC DROIT SUR UNE CELLULE VIDE, pour le staff : coller
// le modèle copié, ou assigner la case à une quête. Voir `game/game.h`.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include <SDL3/SDL_clipboard.h>

#include "ro/core/i18n.h"
#include "ro/render/map_effect_math.h"
#include "ro/ui/entity_menu.h"
#include "ro/ui/model_clipboard.h"

#include "game/game.h"
#include "game/quest_place_menu.h"
#include "game/quest_stage.h"
#include "game/ui_window_rounds.h"

namespace moonclient {
namespace {

// LA LIGNE DU MENU D'UNE CELLULE VIDE, que `PlayMapGroundVerb` reconnaît.
constexpr int kMapGroundVerbPaste = 1;

// Le modèle que porte le presse-papiers, s'il en porte un.
std::optional<ro::ui::ClipboardModel> ClipboardModelNow() {
  char* clipboard = SDL_GetClipboardText();
  std::optional<ro::ui::ClipboardModel> model =
      clipboard != nullptr ? ro::ui::ParseModelClipboard(clipboard) : std::nullopt;
  SDL_free(clipboard);
  return model;
}

}  // namespace

void Game::OpenMapGroundMenu(const std::array<float, 3>& world_point, std::uint32_t now_ms) {
  if (!stage_.has_value()) {
    return;
  }
  map_editor_.FollowMap(stage_->name, stage_->scene);
  const ro::render::MapEffectFrame map_frame{stage_->scene.gnd.width(), stage_->scene.gnd.height()};
  const glm::vec3 native =
      map_frame.ToNative(glm::vec3(world_point[0], world_point[1], world_point[2]));
  const bool has_model = ClipboardModelNow().has_value();
  ro::ui::EntityMenuView built;
  built.name = ro::core::Tr("Cellule vide");
  built.family = ro::core::Tr("Carte");
  built.items.push_back(ro::ui::EntityMenuItem{
      .label = ro::core::Tr("Coller le modèle"),
      .verb = kMapGroundVerbPaste,
      .staff = true,
      .disabled = !has_model,
      .tip = has_model ? std::string() : ro::core::Tr("Aucun modèle n'a été copié.")});
  const QuestStage::ChosenQuest chosen = pieces_.quests->Chosen(*windows_.quests);
  OfferQuestPlace(built, menu_quest_place_, stage_->scene.gnd, world_.map_name(), world_point,
                  chosen.quest_id, chosen.title);
  menu_model_.reset();
  menu_ground_ = std::array<float, 3>{native.x, native.y, native.z};
  menu_view_ = std::move(built);
  windows_.entity_menu->state.open_requested = true;
  menu_asked_ms_ = now_ms;
}

void Game::PlayMapGroundVerb(int verb) {
  const std::optional<std::array<float, 3>> point = std::exchange(menu_ground_, std::nullopt);
  if (!point.has_value() || !stage_.has_value() || verb != kMapGroundVerbPaste) {
    return;
  }
  const std::optional<ro::ui::ClipboardModel> model = ClipboardModelNow();
  if (!model.has_value()) {
    return;
  }
  const MapEditorSession::Outcome outcome =
      map_editor_.Apply(ro::ui::map_editor::AddModel{.file = model->model_file,
                                                     .position = point,
                                                     .rotation = model->rotation,
                                                     .scale = model->scale,
                                                     .opacity = model->opacity,
                                                     .animation_type = model->animation_type,
                                                     .animation_speed = model->animation_speed},
                        stage_->scene, map_edits_);
  if (PublishMapEdit(outcome)) {
    ReplaceMapModels();
  }
}

}  // namespace moonclient
