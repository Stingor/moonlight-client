// LES ÉTAPES RECOMMANDÉES EN COURS : le serveur efface les quêtes de bien des
// étapes à mesure, et seule leur variable d'épisode dit où l'on en est. Le
// journal les liste donc à part, en tête de « En cours », et le panneau de
// suivi montre celles que le joueur suit.

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ro/core/i18n.h"

#include "game/braces_filled.h"
#include "game/quest_stage.h"
#include "quest/quest_chain_attach.h"
#include "quest/quest_rules.h"

namespace moonclient {
namespace {

// LA CLÉ DE SUIVI D'UNE ÉTAPE : son rang dans le panneau, au-dessus de tout
// identifiant de quête — le serveur les numérote bien en dessous.
constexpr std::uint32_t kJourneyTrackerKeyBase = 0xF0000000U;

// « Quête 15 sur 37 : Avant's back » ; vide : on ne sait pas où l'on en est.
[[nodiscard]] std::string ProgressText(const ro::ui::QuestChainStepView& row) {
  if (row.current_rank == 0) {
    return {};
  }
  const std::string rank = std::to_string(row.current_rank);
  const std::string count = std::to_string(row.quest_count);
  if (row.current_title.empty()) {
    return BracesFilled(ro::core::Tr("Quête {} sur {}"), {rank, count});
  }
  return BracesFilled(ro::core::Tr("Quête {} sur {} : {}"),
                      {rank, count, PlainQuestText(row.current_title)});
}

}  // namespace

void QuestStage::ComposeJourneys(const ro::ui::QuestWindowState& state) {
  journeys_.clear();
  journey_texts_.clear();
  if (recommended_ == nullptr) {
    return;
  }
  const std::string_view search(state.search.data());
  const QuestChainFacts facts = ChainFacts(chain_active_, chain_finished_, chain_marks_);
  std::size_t in_progress = 0;
  for (const RecommendedQuest& poster : recommended_->entries()) {
    if (!poster.chain.has_value()) {
      continue;
    }
    const QuestChain& chain = *poster.chain;
    const ro::ui::QuestChainView& view = ComposeQuestChain(chain, facts, journey_chain_);
    AttachStepProgress(chain, atlas_, catalog_, facts, journey_chain_);
    for (std::size_t rank = 0; rank < chain.steps.size(); ++rank) {
      const QuestChainStep& step = chain.steps[rank];
      const ro::ui::QuestChainStepView& row = view.steps[rank];
      if (step.home_entry_id != 0 || row.look != ro::ui::QuestStepLook::kInProgress) {
        continue;
      }
      ++in_progress;
      const std::string& progress = journey_texts_.emplace_back(ProgressText(row));
      if (!search.empty() && !QuestTextContains(step.title, search) &&
          !QuestTextContains(poster.title, search) && !QuestTextContains(progress, search)) {
        continue;
      }
      journeys_.push_back(
          ro::ui::QuestJourneyView{.entry_id = poster.entry_id,
                                   .step_key = step.key,
                                   .title = step.title,
                                   .poster = poster.title,
                                   .progress = progress,
                                   .tracked = JourneyTracked(poster.entry_id, step.key)});
    }
  }
  view_.tab_counts[static_cast<std::size_t>(ro::ui::QuestTab::kActive)] += in_progress;
  if (state.tab == ro::ui::QuestTab::kActive) {
    view_.journeys = journeys_;
  }
}

void QuestStage::ComposeTrackedJourneys(std::size_t most) {
  tracked_journeys_.clear();
  const RememberedQuests* kept = memory_.Of(character_);
  if (kept == nullptr || recommended_ == nullptr) {
    return;
  }
  const QuestChainFacts facts = ChainFacts(chain_active_, chain_finished_, chain_marks_);
  for (const auto& [entry_id, keys] : kept->chain_tracked) {
    const RecommendedQuest* poster = recommended_->Find(entry_id);
    if (poster == nullptr || !poster->chain.has_value()) {
      continue;
    }
    const QuestChain& chain = *poster->chain;
    for (const std::string& key : keys) {
      const std::optional<std::size_t> rank = chain.RankOf(key);
      if (!rank.has_value() || tracker_entries_.size() >= most) {
        continue;
      }
      const ro::ui::QuestChainView& view = ComposeQuestChain(chain, facts, journey_chain_);
      if (atlas_ != nullptr) {
        AttachAtlasLinks(chain, *atlas_, catalog_, facts, journey_chain_);
      }
      AttachStepProgress(chain, atlas_, catalog_, facts, journey_chain_);
      const ro::ui::QuestChainStepView& row = view.steps[*rank];
      TrackedJourney& tracked = tracked_journeys_.emplace_back();
      tracked.entry_id = entry_id;
      tracked.step_key = key;
      if (row.npc.has_value()) {
        tracked.place = ro::ui::RichPlace{
            .map = std::string(row.npc->map_name), .x = row.npc->cell_x, .y = row.npc->cell_y};
      }
      if (!row.atlas.empty()) {
        tracked.atlas_entry = row.atlas.front().first_quest_id;
        tracked.atlas_step = row.atlas.front().step_quest_id;
      }
      std::vector<ro::ui::TrackerLine>& lines = tracker_line_lists_.emplace_back();
      if (std::string progress = ProgressText(row); !progress.empty()) {
        lines.push_back(ro::ui::TrackerLine{
            .text = tracker_texts_.emplace_back(BracesFilled("- {}", {progress}))});
      }
      if (row.npc.has_value()) {
        lines.push_back(ro::ui::TrackerLine{.text = tracker_texts_.emplace_back(BracesFilled(
                                                "- {}", {std::string(row.npc->label)}))});
      } else if (row.npc_unknown) {
        lines.push_back(ro::ui::TrackerLine{
            .text = tracker_texts_.emplace_back(
                BracesFilled("- {}", {ro::core::Tr("Aucun PNJ connu à ce point de l'étape")}))});
      }
      const auto key_rank = static_cast<std::uint32_t>(tracked_journeys_.size() - 1);
      tracker_entries_.push_back(
          ro::ui::TrackerEntry{.key = kJourneyTrackerKeyBase + key_rank,
                               .name = tracker_texts_.emplace_back(chain.steps[*rank].title),
                               .completed = row.look == ro::ui::QuestStepLook::kDone,
                               .lines = lines,
                               .can_guide = tracked.place.has_value(),
                               .in_atlas = tracked.atlas_entry != 0});
    }
  }
}

bool QuestStage::FollowJourneyTracker(QuestWindows& windows,
                                      const ro::ui::TrackerPanelAction& asked) {
  const auto journey_of =
      [this](const std::optional<ro::ui::TrackerTarget>& target) -> const TrackedJourney* {
    if (!target.has_value() || target->kind != ro::ui::TrackerKind::kQuest ||
        target->key < kJourneyTrackerKeyBase) {
      return nullptr;
    }
    const std::size_t rank = target->key - kJourneyTrackerKeyBase;
    return rank < tracked_journeys_.size() ? &tracked_journeys_[rank] : nullptr;
  };
  bool handled = false;
  if (const TrackedJourney* journey = journey_of(asked.open); journey != nullptr) {
    OpenOnRecommended(windows, journey->entry_id, journey->step_key);
    handled = true;
  }
  if (const TrackedJourney* journey = journey_of(asked.guide); journey != nullptr) {
    if (journey->place.has_value()) {
      guide_ = journey->place;
    }
    handled = true;
  }
  if (const TrackedJourney* journey = journey_of(asked.share); journey != nullptr) {
    share_ = QuestLinkKey{
        .kind = QuestLinkKind::kRecommended, .id = journey->entry_id, .step = journey->step_key};
    handled = true;
  }
  if (const TrackedJourney* journey = journey_of(asked.atlas); journey != nullptr) {
    if (journey->atlas_entry != 0) {
      OpenOnAtlas(windows, journey->atlas_entry, journey->atlas_step);
    }
    handled = true;
  }
  // ⚠ EN DERNIER : ne plus suivre retire l'étape de la liste que les autres
  // gestes lisent.
  if (const TrackedJourney* journey = journey_of(asked.untrack); journey != nullptr) {
    const std::uint32_t entry_id = journey->entry_id;
    const std::string step_key = journey->step_key;
    TrackJourney(entry_id, step_key, false);
    handled = true;
  }
  return handled;
}

void QuestStage::TrackJourney(std::uint32_t entry_id, std::string_view step_key, bool tracked) {
  std::vector<std::string>& keys = Kept().chain_tracked[entry_id];
  std::erase(keys, step_key);
  if (tracked) {
    keys.emplace_back(step_key);
  }
  remember_asked_ = true;
}

bool QuestStage::JourneyTracked(std::uint32_t entry_id, std::string_view step_key) const {
  const RememberedQuests* kept = memory_.Of(character_);
  if (kept == nullptr) {
    return false;
  }
  const auto found = kept->chain_tracked.find(entry_id);
  return found != kept->chain_tracked.end() && std::ranges::contains(found->second, step_key);
}

}  // namespace moonclient
