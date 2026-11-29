#include "quest/quest_chain_attach.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace moonclient {

void AttachAtlasLinks(const QuestChain& chain, const QuestAtlas& atlas, const QuestCatalog* catalog,
                      const QuestChainFacts& facts, QuestChainBuffers& into) {
  for (std::size_t rank = 0; rank < chain.steps.size() && rank < into.steps.size(); ++rank) {
    const QuestChainStep& step = chain.steps[rank];
    if (step.home_entry_id != 0) {
      continue;
    }
    std::vector<ro::ui::QuestAtlasLinkView>& links = into.atlas_lists.emplace_back();
    const std::uint32_t current = CurrentQuestOfStep(step, facts);
    for (const std::uint32_t quest_id : step.quests) {
      const AtlasQuest* entry = atlas.FindByStep(quest_id);
      if (entry == nullptr || std::ranges::contains(links, entry->first_quest_id,
                                                    &ro::ui::QuestAtlasLinkView::first_quest_id)) {
        continue;
      }
      const QuestInfo* info = catalog != nullptr ? catalog->Find(entry->first_quest_id) : nullptr;
      const bool holds_current = std::ranges::contains(entry->steps, current);
      ro::ui::QuestAtlasLinkView link{
          .first_quest_id = entry->first_quest_id,
          .step_quest_id = holds_current ? current : quest_id,
          .title = info != nullptr ? std::string_view(info->title) : std::string_view()};
      if (holds_current) {
        links.insert(links.begin(), link);
      } else {
        links.push_back(link);
      }
    }
    into.steps[rank].atlas = links;
  }
}

void AttachStepProgress(const QuestChain& chain, const QuestAtlas* atlas,
                        const QuestCatalog* catalog, const QuestChainFacts& facts,
                        QuestChainBuffers& into) {
  for (std::size_t rank = 0; rank < chain.steps.size() && rank < into.steps.size(); ++rank) {
    const QuestChainStep& step = chain.steps[rank];
    ro::ui::QuestChainStepView& row = into.steps[rank];
    if (step.home_entry_id != 0 || row.look != ro::ui::QuestStepLook::kInProgress) {
      continue;
    }
    const std::uint32_t current = CurrentQuestOfStep(step, facts);
    const auto found = std::ranges::find(step.quests, current);
    if (found == step.quests.end()) {
      continue;
    }
    row.current_rank = static_cast<std::size_t>(found - step.quests.begin()) + 1;
    row.quest_count = step.quests.size();
    if (const QuestInfo* info = catalog != nullptr ? catalog->Find(current) : nullptr;
        info != nullptr) {
      row.current_title = info->title;
      row.current_summary = info->summary;
    }
    if (atlas == nullptr || row.npc_unknown || GuideStopOf(step, facts) != nullptr) {
      continue;
    }
    const bool in_journal = std::ranges::contains(facts.active_quests, current);
    const auto next = in_journal ? std::next(found) : found;
    if (next == step.quests.end()) {
      continue;
    }
    const AtlasQuest* entry = atlas->FindByStep(*next);
    const AtlasGiver* giver = entry != nullptr ? entry->GiverOfStep(*next) : nullptr;
    if (giver == nullptr) {
      continue;
    }
    std::string label = giver->name.empty() ? std::string() : giver->name + " · ";
    label += giver->map_name + " (" + std::to_string(giver->cell_x) + ", " +
             std::to_string(giver->cell_y) + ")";
    row.npc = ro::ui::QuestNpcView{.label = into.texts.emplace_back(std::move(label)),
                                   .map_name = giver->map_name,
                                   .cell_x = giver->cell_x,
                                   .cell_y = giver->cell_y};
  }
}

}  // namespace moonclient
