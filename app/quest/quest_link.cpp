#include "quest/quest_link.h"

#include <algorithm>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include "ro/core/i18n.h"

#include "quest/quest_catalog.h"
#include "quest/quest_chain.h"
#include "quest/recommended_catalog.h"

namespace moonclient {
namespace {

using ro::core::Tr;

constexpr char kFieldSeparator = ':';
constexpr char kQuestPrefix = 'q';
constexpr char kRecommendedPrefix = 'r';
constexpr char kStepSeparator = '.';
constexpr std::string_view kPathStep = " › ";

[[nodiscard]] std::optional<std::uint32_t> IdOf(std::string_view digits) {
  std::uint32_t id = 0;
  const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), id);
  if (error != std::errc() || end != digits.data() + digits.size() || id == 0) {
    return std::nullopt;
  }
  return id;
}

// Une étape se nomme comme dans le fichier : rien qui coupe la balise.
[[nodiscard]] bool StepTravels(std::string_view step) {
  return !step.empty() && step.find_first_of(":<>") == std::string_view::npos;
}

}  // namespace

std::optional<QuestLinkKey> ParseQuestLinkKey(std::string_view text) {
  if (text.empty()) {
    return std::nullopt;
  }
  const char prefix = text.front();
  std::string_view rest = text.substr(1);
  if (prefix == kQuestPrefix) {
    const std::optional<std::uint32_t> id = IdOf(rest);
    if (!id.has_value()) {
      return std::nullopt;
    }
    return QuestLinkKey{.kind = QuestLinkKind::kQuest, .id = *id};
  }
  if (prefix != kRecommendedPrefix) {
    return std::nullopt;
  }
  std::string_view step;
  if (const std::size_t dot = rest.find(kStepSeparator); dot != std::string_view::npos) {
    step = rest.substr(dot + 1);
    rest = rest.substr(0, dot);
    if (!StepTravels(step)) {
      return std::nullopt;
    }
  }
  const std::optional<std::uint32_t> id = IdOf(rest);
  if (!id.has_value()) {
    return std::nullopt;
  }
  return QuestLinkKey{.kind = QuestLinkKind::kRecommended, .id = *id, .step = std::string(step)};
}

std::string QuestLinkKeyText(const QuestLinkKey& key) {
  std::string text(1, key.kind == QuestLinkKind::kQuest ? kQuestPrefix : kRecommendedPrefix);
  text += std::to_string(key.id);
  if (key.kind == QuestLinkKind::kRecommended && !key.step.empty()) {
    text.push_back(kStepSeparator);
    text += key.step;
  }
  return text;
}

std::string BuildQuestLink(const QuestLink& link) {
  if (!ParseQuestLinkKey(link.key).has_value() ||
      link.fallback.find(kQuestLinkClose) != std::string::npos ||
      link.fallback.find(kQuestLinkOpen) != std::string::npos) {
    return {};
  }
  std::string tag(kQuestLinkOpen);
  tag += link.key;
  tag.push_back(kFieldSeparator);
  tag += link.fallback;
  tag += kQuestLinkClose;
  return tag;
}

QuestLinkRead ParseQuestLink(std::string_view text, QuestLink* out, std::size_t* after) {
  const std::size_t body_at = kQuestLinkOpen.size();
  const std::size_t close = text.find(kQuestLinkClose, body_at);
  // ⚠ UNE OUVRANTE AVANT LA FERMANTE : celle-ci appartient au lien suivant.
  const std::size_t next_open = text.find(kQuestLinkOpen, body_at);
  if (!text.starts_with(kQuestLinkOpen) || close == std::string_view::npos || next_open < close) {
    if (after != nullptr) {
      *after = text.starts_with(kQuestLinkOpen) ? body_at : 0;
    }
    return QuestLinkRead::kUnclosed;
  }
  if (after != nullptr) {
    *after = close + kQuestLinkClose.size();
  }
  const std::string_view body = text.substr(body_at, close - body_at);
  const std::size_t colon = body.find(kFieldSeparator);
  if (colon == std::string_view::npos) {
    return QuestLinkRead::kNoSeparator;
  }
  if (out != nullptr) {
    out->key = std::string(body.substr(0, colon));
    out->fallback = std::string(body.substr(colon + 1));
  }
  return QuestLinkRead::kRead;
}

std::size_t FindQuestLink(std::string_view text, std::size_t from) {
  return text.find(kQuestLinkOpen, from);
}

QuestLinkTarget ResolveQuestLink(const QuestLinkKey& key, const QuestLinkBook& book) {
  QuestLinkTarget target;
  if (key.kind == QuestLinkKind::kQuest) {
    if (book.quests == nullptr) {
      return target;
    }
    if (const QuestInfo* const quest = book.quests->Find(key.id);
        quest != nullptr && !quest->title.empty()) {
      target.quest_id = key.id;
      target.name = quest->title;
    }
    return target;
  }
  if (book.recommended == nullptr) {
    return target;
  }
  const RecommendedQuest* const entry = book.recommended->Find(key.id);
  if (entry == nullptr) {
    return target;
  }
  if (key.step.empty()) {
    target.entry = entry;
    target.name = entry->title;
    return target;
  }
  // L'ÉTAPE SE CHERCHE SUR L'AFFICHE QUI LA PORTE : celle du lien quand elle y
  // est en propre, sinon celle qui l'a — une étape empruntée, ou un lien plus
  // ancien que le partage des parcours entre affiches.
  const auto own_step = [&](const RecommendedQuest& candidate) -> const QuestChainStep* {
    if (!candidate.chain.has_value()) {
      return nullptr;
    }
    const std::optional<std::size_t> rank = candidate.chain->RankOf(key.step);
    if (!rank.has_value() || candidate.chain->steps[*rank].home_entry_id != 0) {
      return nullptr;
    }
    return &candidate.chain->steps[*rank];
  };
  const RecommendedQuest* home = entry;
  const QuestChainStep* step = own_step(*entry);
  const std::vector<RecommendedQuest>& entries = book.recommended->entries();
  for (auto other = entries.begin(); step == nullptr && other != entries.end(); ++other) {
    home = &*other;
    step = own_step(*other);
  }
  if (step == nullptr) {
    return target;
  }
  target.entry = home;
  target.step = step;
  target.name = target.step->title;
  return target;
}

std::string QuestLinkLabel(const QuestLinkTarget& target) {
  std::string label = "[";
  label += Tr("Quête");
  label += ": ";
  label += target.name;
  label.push_back(']');
  return label;
}

std::string QuestLinkLabelOf(std::string_view key, const QuestLinkBook& book) {
  const std::optional<QuestLinkKey> read = ParseQuestLinkKey(key);
  if (!read.has_value()) {
    return {};
  }
  const QuestLinkTarget target = ResolveQuestLink(*read, book);
  return target.known() ? QuestLinkLabel(target) : std::string();
}

std::string QuestLinkPath(const QuestLinkTarget& target) {
  if (target.entry == nullptr) {
    std::string path(Tr("Journal des quêtes"));
    path += kPathStep;
    path += target.name;
    return path;
  }
  std::string path(Tr("Recommandées"));
  path += kPathStep;
  path += target.entry->title;
  if (target.step != nullptr) {
    path += kPathStep;
    path += target.step->title;
  }
  return path;
}

std::optional<QuestLinkKey> RecommendedStepOfQuest(std::uint32_t quest_id,
                                                   const RecommendedCatalog& book) {
  for (const RecommendedQuest& entry : book.entries()) {
    if (!entry.chain.has_value()) {
      continue;
    }
    for (const QuestChainStep& step : entry.chain->steps) {
      if (step.home_entry_id == 0 && std::ranges::contains(step.quests, quest_id)) {
        return QuestLinkKey{
            .kind = QuestLinkKind::kRecommended, .id = entry.entry_id, .step = step.key};
      }
    }
  }
  return std::nullopt;
}

}  // namespace moonclient
