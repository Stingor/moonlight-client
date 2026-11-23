// LE JOURNAL OUVERT PAR UN LIEN DE QUÊTE, et le lien qu'un Maj+clic y prend.
// Voir `quest/quest_link.h`.

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "chat/chat_quest_link.h"
#include "game/quest_stage.h"

namespace moonclient {

bool QuestStage::OpenLink(QuestWindows& windows, const QuestLinkKey& key) {
  if (key.kind == QuestLinkKind::kRecommended) {
    if (recommended_ == nullptr || recommended_->Find(key.id) == nullptr) {
      return false;
    }
    OpenOnRecommended(windows, key.id, key.step);
    return true;
  }
  const bool kept_in_history = [&] {
    const RememberedQuests* kept = memory_.Of(character_);
    return kept != nullptr &&
           std::ranges::find(kept->history, key.id, &QuestHistoryEntry::quest_id) !=
               kept->history.end();
  }();
  if (log_.Find(key.id) != nullptr || kept_in_history) {
    OpenOnAnywhere(windows, key.id);
    return true;
  }
  // UNE QUÊTE QU'ON N'A PAS ENCORE : l'étape de parcours qui la compte dit où
  // la commencer.
  if (recommended_ != nullptr) {
    if (const std::optional<QuestLinkKey> step = RecommendedStepOfQuest(key.id, *recommended_);
        step.has_value()) {
      OpenOnRecommended(windows, step->id, step->step);
      return true;
    }
  }
  return false;
}

void QuestStage::OpenOnRecommended(QuestWindows& windows, std::uint32_t entry_id,
                                   std::string_view step_key) {
  ro::ui::QuestWindowState& state = windows.window;
  // ⚠ UN SAUT QUITTE LA RECHERCHE ET LE FILTRE : il mène à l'affiche.
  state.search.fill('\0');
  state.category = "all";
  state.tab = ro::ui::QuestTab::kRecommended;
  state.selected_recommended = entry_id;
  state.chain_step_open = std::string(step_key);
  state.scroll_to_selected = true;
  state.scroll_to_chain_step = !step_key.empty();
  state.raise = true;
  state.open = true;
  windows.news_lit = false;
  if (std::vector<std::uint32_t>* const seen =
          character_.empty() ? nullptr : &Kept().seen_recommended;
      seen != nullptr && !std::ranges::contains(*seen, entry_id)) {
    seen->push_back(entry_id);
    remember_asked_ = true;
  }
}

std::optional<PendingChatLink> QuestStage::FollowLink(QuestWindows& windows, std::string_view key,
                                                      ro::ui::ChatLinkGesture gesture) {
  const std::optional<QuestLinkKey> read = ParseQuestLinkKey(key);
  if (!read.has_value()) {
    return std::nullopt;
  }
  if (gesture == ro::ui::ChatLinkGesture::kDescribe) {
    static_cast<void>(OpenLink(windows, *read));
    return std::nullopt;
  }
  if (gesture != ro::ui::ChatLinkGesture::kRepost) {
    return std::nullopt;
  }
  PendingChatLink again = QuestPendingLink(*read, link_book());
  if (again.shown.empty()) {
    return std::nullopt;
  }
  return again;
}

std::optional<std::string> QuestStage::LinkTip(std::string_view key) const {
  const std::optional<QuestLinkKey> read = ParseQuestLinkKey(key);
  if (!read.has_value()) {
    return std::nullopt;
  }
  const QuestLinkTarget target = ResolveQuestLink(*read, link_book());
  if (!target.known()) {
    return std::nullopt;
  }
  return QuestLinkPath(target);
}

std::optional<QuestLinkKey> QuestStage::TakeShare() noexcept {
  return std::exchange(share_, std::nullopt);
}

}  // namespace moonclient
