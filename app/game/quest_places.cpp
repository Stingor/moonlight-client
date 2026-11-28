// OÙ MÈNE UNE QUÊTE : son PNJ, son lieu, et ce que le staff y pose depuis le
// jeu — le delta les fait primer sur le catalogue. Voir `game/quest_stage.h`.

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "game/quest_stage.h"

namespace moonclient {

std::optional<QuestNpc> QuestStage::NpcOf(std::uint32_t quest_id, const QuestInfo* info) const {
  if (const QuestDeltaEntry* posed = FindQuestDelta(delta_, quest_id);
      posed != nullptr && posed->npc.has_value()) {
    return QuestNpc{.sprite = posed->npc->sprite,
                    .map_name = posed->npc->map_name,
                    .cell_x = posed->npc->cell_x,
                    .cell_y = posed->npc->cell_y};
  }
  return info != nullptr ? info->npc : std::nullopt;
}

std::optional<QuestPlace> QuestStage::PlaceOf(std::uint32_t quest_id, const QuestInfo* info) const {
  if (const QuestDeltaEntry* posed = FindQuestDelta(delta_, quest_id);
      posed != nullptr && posed->place.has_value()) {
    return posed->place;
  }
  return info != nullptr ? info->place : std::nullopt;
}

std::optional<ro::ui::RichPlace> QuestStage::GuideOf(std::uint32_t quest_id,
                                                     const QuestInfo* info) const {
  if (const std::optional<QuestPlace> place = PlaceOf(quest_id, info); place.has_value()) {
    return ro::ui::RichPlace{.map = place->map_name,
                             .x = place->cell_x,
                             .y = place->cell_y,
                             .target = ro::ui::RichPlaceTarget::kCell,
                             .open_window = false};
  }
  if (const std::optional<QuestNpc> npc = NpcOf(quest_id, info); npc.has_value()) {
    return ro::ui::RichPlace{
        .map = npc->map_name, .x = npc->cell_x, .y = npc->cell_y, .open_window = false};
  }
  return std::nullopt;
}

bool QuestStage::PoseNpc(std::uint32_t quest_id, const QuestNpcPlace& place) {
  // ⚠ RELU AVANT D'ÉCRIRE : un autre client, sur la même installation, a pu
  // poser les siens depuis.
  std::vector<QuestDeltaEntry> entries = LoadQuestDelta(client_root_);
  PutQuestNpc(entries, quest_id, place);
  if (!SaveQuestDelta(client_root_, entries)) {
    return false;
  }
  delta_ = std::move(entries);
  return true;
}

bool QuestStage::PosePlace(std::uint32_t quest_id, const QuestPlace& place) {
  // ⚠ RELU AVANT D'ÉCRIRE, comme un PNJ posé.
  std::vector<QuestDeltaEntry> entries = LoadQuestDelta(client_root_);
  PutQuestPlace(entries, quest_id, place);
  if (!SaveQuestDelta(client_root_, entries)) {
    return false;
  }
  delta_ = std::move(entries);
  return true;
}

}  // namespace moonclient
