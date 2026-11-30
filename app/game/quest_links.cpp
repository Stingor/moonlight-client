// LE JOURNAL OUVERT PAR UN LIEN DE QUÊTE, et le lien qu'un Maj+clic y prend.
// Voir `quest/quest_link.h`.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ro/core/i18n.h"

#include "chat/chat_quest_link.h"
#include "game/quest_stage.h"
#include "quest/quest_chain.h"

namespace moonclient {
namespace {

// La ligne « Pour vous : 3 / 17 étapes achevées », zéro final compris.
constexpr std::size_t kStandingBytes = 128;

}  // namespace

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

void QuestStage::OpenOnAtlas(QuestWindows& windows, std::uint32_t first_quest_id,
                             std::uint32_t step_quest_id) {
  ro::ui::QuestWindowState& state = windows.window;
  // ⚠ UN SAUT QUITTE LA RECHERCHE ET LES FILTRES : il mène à la fiche, et sa
  // ligne doit être dans la liste pour venir en vue.
  state.search.fill('\0');
  state.category = "all";
  state.atlas_filter = ro::ui::QuestAtlasFilter::kAll;
  state.atlas_here = false;
  state.tab = ro::ui::QuestTab::kAtlas;
  state.selected_atlas = first_quest_id;
  state.selected_atlas_step = step_quest_id;
  state.scroll_to_selected = true;
  state.raise = true;
  state.open = true;
  windows.news_lit = false;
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
  std::string tip = QuestLinkPath(target);
  if (const std::string standing = ReaderStanding(target); !standing.empty()) {
    tip.push_back('\n');
    tip += standing;
  }
  return tip;
}

std::string QuestStage::ReaderStanding(const QuestLinkTarget& target) const {
  using ro::core::Tr;
  // UNE QUÊTE : au journal, suspendue, achevée, ou absente.
  if (target.entry == nullptr) {
    if (const ro::sim::QuestRecord* quest = log_.Find(target.quest_id); quest != nullptr) {
      return quest->active ? Tr("Pour vous : dans votre journal") : Tr("Pour vous : suspendue");
    }
    std::vector<std::uint32_t> active;
    std::vector<std::uint32_t> finished;
    std::vector<std::string> marks;
    static_cast<void>(ChainFacts(active, finished, marks));
    return std::ranges::contains(finished, target.quest_id)
               ? Tr("Pour vous : achevée")
               : Tr("Pour vous : pas dans votre journal");
  }
  if (!target.entry->chain.has_value()) {
    return {};
  }
  const QuestChain& chain = *target.entry->chain;
  std::vector<std::uint32_t> active;
  std::vector<std::uint32_t> finished;
  std::vector<std::string> marks;
  const std::vector<QuestStepStatus> status =
      QuestChainStatus(chain, ChainFacts(active, finished, marks));
  // UNE AFFICHE ENTIÈRE : combien de ses étapes sont faites, sans celles
  // qu'elle emprunte ni ses annexes.
  if (target.step == nullptr) {
    std::size_t done = 0;
    std::size_t total = 0;
    for (std::size_t rank = 0; rank < status.size(); ++rank) {
      if (chain.steps[rank].home_entry_id == 0 && !chain.steps[rank].side) {
        ++total;
        if (status[rank].state == QuestStepState::kDone) {
          ++done;
        }
      }
    }
    std::array<char, kStandingBytes> line{};
    std::snprintf(line.data(), line.size(), Tr("Pour vous : %zu / %zu étapes achevées"), done,
                  total);
    return line.data();
  }
  const std::optional<std::size_t> rank = chain.RankOf(target.step->key);
  if (!rank.has_value() || *rank >= status.size()) {
    return {};
  }
  switch (status[*rank].state) {
    case QuestStepState::kDone:
      return Tr("Pour vous : achevée");
    case QuestStepState::kInProgress:
      return Tr("Pour vous : en cours");
    case QuestStepState::kOpen:
      return Tr("Pour vous : disponible");
    case QuestStepState::kLocked:
      break;
  }
  return Tr("Pour vous : pas encore disponible");
}

std::optional<QuestLinkKey> QuestStage::TakeShare() noexcept {
  return std::exchange(share_, std::nullopt);
}

}  // namespace moonclient
