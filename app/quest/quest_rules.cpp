// Les règles du journal des quêtes. Voir l'en-tête.

#include "quest/quest_rules.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <ctime>
#include <limits>
#include <optional>

#include "ro/core/ascii.h"
#include "ro/core/i18n.h"
#include "ro/core/local_time.h"
#include "ro/core/printed.h"
#include "ro/vfs/item_words.h"
#include "ro/vfs/monster_words.h"

#include "game/braces_filled.h"

namespace moonclient {
namespace {

using ro::sim::QuestHunt;
using ro::sim::QuestRecord;

// ── LA DESCRIPTION D'UNE CHASSE GÉNÉRIQUE ───────────────────────────────────
//
// Le serveur la compose en anglais, critères dans cet ordre et séparés par
// « , » : la carte, la race, la taille, l'élément — chacun absent quand il les
// prend tous. Elle tient dans le champ de nom d'un monstre, qui la tronque.

constexpr std::string_view kHuntCriterionSeparator = ", ";

// Rangés comme les constantes du serveur : le rang est la valeur.
constexpr std::array<std::string_view, ro::vfs::kMonsterRaceCount> kServerRaceWords = {
    "Formless", "Undead", "Brute",     "Plant", "Insect",
    "Fish",     "Demon",  "Demihuman", "Angel", "Dragon"};
constexpr std::array<std::string_view, ro::vfs::kMonsterSizeCount> kServerSizeWords = {
    "Small", "Medium", "Large"};
constexpr std::array<std::string_view, ro::vfs::kMonsterElementCount> kServerElementWords = {
    "Neutral Element", "Water Element", "Earth Element",  "Fire Element",  "Wind Element",
    "Poison Element",  "Holy Element",  "Shadow Element", "Ghost Element", "Undead Element"};

struct GenericHuntCriteria {
  std::string_view map_name;
  std::optional<std::size_t> race;
  std::optional<std::size_t> size;
  std::optional<std::size_t> element;
};

// Le rang du mot `said` dans `words` ; `truncated` admet un début de mot, pour
// le dernier critère que le champ a coupé.
template <std::size_t kCount>
[[nodiscard]] std::optional<std::size_t> WordRank(const std::array<std::string_view, kCount>& words,
                                                  std::string_view said, bool truncated) {
  for (std::size_t rank = 0; rank < kCount; ++rank) {
    if (words[rank] == said || (truncated && !said.empty() && words[rank].starts_with(said))) {
      return rank;
    }
  }
  return std::nullopt;
}

// Rien si un critère n'est pas reconnu, ou n'est pas à sa place.
[[nodiscard]] std::optional<GenericHuntCriteria> ParseGenericHunt(std::string_view described) {
  // Une coupure peut laisser la moitié d'un séparateur.
  while (!described.empty() && (described.back() == ',' || described.back() == ' ')) {
    described.remove_suffix(1);
  }
  GenericHuntCriteria criteria;
  // Les étapes, dans l'ordre du serveur : chaque critère vient après le précédent.
  enum class Step : std::uint8_t { kMap, kRace, kSize, kElement, kDone };
  Step next = Step::kMap;
  while (!described.empty()) {
    const std::size_t cut = described.find(kHuntCriterionSeparator);
    const std::string_view said = described.substr(0, cut);
    described = cut == std::string_view::npos
                    ? std::string_view()
                    : described.substr(cut + kHuntCriterionSeparator.size());
    const bool last = described.empty();
    if (next <= Step::kRace) {
      if (const auto race = WordRank(kServerRaceWords, said, last)) {
        criteria.race = race;
        next = Step::kSize;
        continue;
      }
    }
    if (next <= Step::kSize) {
      if (const auto size = WordRank(kServerSizeWords, said, last)) {
        criteria.size = size;
        next = Step::kElement;
        continue;
      }
    }
    if (next <= Step::kElement) {
      if (const auto element = WordRank(kServerElementWords, said, last)) {
        criteria.element = element;
        next = Step::kDone;
        continue;
      }
    }
    if (next != Step::kMap || said.empty()) {
      return std::nullopt;
    }
    criteria.map_name = said;
    next = Step::kRace;
  }
  return criteria;
}

// « Monstres : race Bête, taille Petite, sur prt_fild08 », dans la langue
// courante ; la description du serveur telle quelle si elle ne se lit pas.
[[nodiscard]] std::string GenericHuntName(std::string_view described) {
  const std::optional<GenericHuntCriteria> criteria = ParseGenericHunt(described);
  if (!criteria) {
    return std::string(described);
  }
  ro::vfs::MonsterWords words;
  ro::vfs::FillMonsterWords(words);
  std::string said;
  const auto add = [&said](std::string_view pattern, std::string_view value) {
    if (!said.empty()) {
      said += kHuntCriterionSeparator;
    }
    said += BracesFilled(pattern, {value});
  };
  if (criteria->race) {
    add(ro::core::Tr("race {}"), words.race[*criteria->race]);
  }
  if (criteria->size) {
    add(ro::core::Tr("taille {}"), words.size[*criteria->size]);
  }
  if (criteria->element) {
    add(ro::core::Tr("élément {}"), words.element[*criteria->element]);
  }
  if (!criteria->map_name.empty()) {
    add(ro::core::Tr("sur {}"), criteria->map_name);
  }
  if (said.empty()) {
    return ro::core::Tr("Monstres de toute sorte");
  }
  return BracesFilled(ro::core::Tr("Monstres : {}"), {said});
}

constexpr std::int64_t kSecondsPerMinute = 60;
constexpr std::int64_t kSecondsPerHour = 3600;
constexpr std::int64_t kSecondsPerDay = 86400;

// L'année et le mois de `std::tm` partent de 1900 et de zéro.
constexpr int kFirstYear = 1900;
constexpr int kFirstMonth = 1;

// Le balisage du jeu : `^RRGGBB` change la couleur, `<TAG>texte<INFO>charge
// </INFO></TAG>` fait un lien dont seul le texte se lit.
constexpr char kColorMark = '^';
constexpr std::size_t kColorDigits = 6;
constexpr std::string_view kInfoOpen = "<INFO>";
constexpr std::string_view kInfoClose = "</INFO>";

[[nodiscard]] bool IsHexDigit(char letter) {
  return std::isxdigit(static_cast<unsigned char>(letter)) != 0;
}

[[nodiscard]] char Lower(char letter) {
  return static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
}

[[nodiscard]] bool LessByName(const QuestRecord* left, const QuestRecord* right,
                              const QuestCatalog* catalog) {
  const QuestInfo* left_info = catalog != nullptr ? catalog->Find(left->quest_id) : nullptr;
  const QuestInfo* right_info = catalog != nullptr ? catalog->Find(right->quest_id) : nullptr;
  const std::string_view left_title = left_info != nullptr ? left_info->title : std::string_view();
  const std::string_view right_title =
      right_info != nullptr ? right_info->title : std::string_view();
  const auto order = std::lexicographical_compare_three_way(
      left_title.begin(), left_title.end(), right_title.begin(), right_title.end(),
      [](char a, char b) { return Lower(a) <=> Lower(b); });
  if (order != 0) {
    return order < 0;
  }
  return left->quest_id < right->quest_id;
}

}  // namespace

bool IsWaitingQuest(const QuestInfo* info) { return info != nullptr && info->cooldown; }

bool QuestInTab(const QuestRecord& quest, const QuestInfo* info, ro::ui::QuestTab tab) {
  switch (tab) {
    case ro::ui::QuestTab::kActive:
      return quest.active && !IsWaitingQuest(info);
    case ro::ui::QuestTab::kWaiting:
      return quest.active && IsWaitingQuest(info);
    case ro::ui::QuestTab::kSuspended:
      return !quest.active;
    case ro::ui::QuestTab::kHistory:
    case ro::ui::QuestTab::kRecommended:
    case ro::ui::QuestTab::kAtlas:
      return false;
  }
  return false;
}

// LA RECHERCHE IGNORE LA CASSE ASCII : un accent reste un accent, mais
// « poring » trouve « Poring ».
bool QuestTextContains(std::string_view haystack, std::string_view needle) {
  return ro::core::AsciiContainsFolded(haystack, needle);
}

std::string HuntTargetName(const QuestHunt& hunt) {
  return hunt.mob_id == 0 ? GenericHuntName(hunt.mob_name) : hunt.mob_name;
}

std::string QuestReceivedLine() { return ro::core::Tr("Vous avez reçu une nouvelle quête."); }

std::string QuestDeletedLine(std::string_view title) {
  return BracesFilled(ro::core::Tr("La quête [{}] a été supprimée."), {title});
}

std::string QuestHuntLine(std::string_view title, const QuestHunt& hunt) {
  if (title.empty()) {
    return {};
  }
  return BracesFilled(
      ro::core::Tr("Quête [{}] : vaincre [{}], progression ({}/{})."),
      {title, HuntTargetName(hunt), std::to_string(hunt.killed), std::to_string(hunt.total)});
}

std::string HuntLabel(const QuestHunt& hunt) {
  std::string label = HuntTargetName(hunt);
  const bool has_min = hunt.level_min > 0;
  const bool has_max = hunt.level_max > 0;
  if (has_min && has_max && hunt.level_min != hunt.level_max) {
    label += BracesFilled(" Lv.{}~Lv.{}",
                          {std::to_string(hunt.level_min), std::to_string(hunt.level_max)});
  } else if (has_min || has_max) {
    label += BracesFilled(" Lv.{}", {std::to_string(has_min ? hunt.level_min : hunt.level_max)});
  }
  return label;
}

std::string HuntBalloonLine(const QuestHunt& hunt) {
  // ⚠ « PLEIN » SE LIT À L'ÉGALITÉ, comme le client : un compte qui dépasse son
  // total garde ses chiffres.
  if (hunt.killed == hunt.total) {
    return BracesFilled("{} [ {} ]", {HuntLabel(hunt), ro::core::Tr("Terminé")});
  }
  return BracesFilled("{} [ {} / {} ]",
                      {HuntLabel(hunt), std::to_string(hunt.killed), std::to_string(hunt.total)});
}

QuestTimeLeft TimeLeftOf(std::uint32_t expires_unix_s, std::int64_t now_unix_s) {
  QuestTimeLeft left;
  if (expires_unix_s == 0) {
    return left;
  }
  const std::int64_t seconds = static_cast<std::int64_t>(expires_unix_s) - now_unix_s;
  if (seconds <= 0) {
    left.expired = true;
    left.text = ro::core::Tr("expirée");
    return left;
  }
  left.urgent = seconds < kQuestUrgentSeconds;
  const std::int64_t days = seconds / kSecondsPerDay;
  const std::int64_t hours = seconds % kSecondsPerDay / kSecondsPerHour;
  const std::int64_t minutes = seconds % kSecondsPerHour / kSecondsPerMinute;
  if (days > 0) {
    left.text =
        BracesFilled(ro::core::Tr("{} j {} h"), {std::to_string(days), std::to_string(hours)});
  } else if (hours > 0) {
    left.text =
        BracesFilled(ro::core::Tr("{} h {} min"), {std::to_string(hours), std::to_string(minutes)});
  } else if (minutes > 0) {
    left.text = BracesFilled(ro::core::Tr("{} min"), {std::to_string(minutes)});
  } else {
    left.text = ro::core::Tr("moins d'une minute");
  }
  return left;
}

QuestTimeLeft WaitLeftOf(std::uint32_t expires_unix_s, std::int64_t now_unix_s) {
  QuestTimeLeft left = TimeLeftOf(expires_unix_s, now_unix_s);
  left.urgent = false;
  if (left.expired) {
    left.text = ro::core::Tr("prête");
  }
  return left;
}

std::string QuestDateText(std::int64_t unix_s) {
  if (unix_s <= 0) {
    return {};
  }
  const auto seconds = static_cast<std::time_t>(unix_s);
  std::tm local{};
  if (!ro::core::ToLocalTime(seconds, local)) {
    return {};
  }
  return ro::core::Printed("%04d/%02d/%02d %02d:%02d", local.tm_year + kFirstYear,
                           local.tm_mon + kFirstMonth, local.tm_mday, local.tm_hour, local.tm_min);
}

float QuestProgress(const QuestRecord& quest) {
  std::int64_t killed = 0;
  std::int64_t total = 0;
  for (const QuestHunt& hunt : quest.hunts) {
    if (hunt.total <= 0) {
      continue;
    }
    total += hunt.total;
    killed += std::clamp<std::int64_t>(hunt.killed, 0, hunt.total);
  }
  if (total == 0) {
    return -1.0F;
  }
  return static_cast<float>(killed) / static_cast<float>(total);
}

bool ObjectivesMet(const QuestRecord& quest) {
  return !quest.hunts.empty() &&
         std::ranges::all_of(quest.hunts, [](const QuestHunt& hunt) { return hunt.done(); });
}

std::vector<std::string> QuestTextLines(std::string_view text) {
  std::vector<std::string> lines;
  std::size_t start = 0;
  while (start <= text.size()) {
    const std::size_t end = text.find('\n', start);
    if (end == std::string_view::npos) {
      lines.emplace_back(text.substr(start));
      break;
    }
    lines.emplace_back(text.substr(start, end - start));
    start = end + 1;
  }
  if (lines.size() == 1 && lines.front().empty()) {
    lines.clear();
  }
  return lines;
}

std::string PlainQuestText(std::string_view marked) {
  std::string plain;
  plain.reserve(marked.size());
  for (std::size_t at = 0; at < marked.size();) {
    if (marked[at] == kColorMark && at + kColorDigits < marked.size() &&
        std::all_of(marked.begin() + static_cast<std::ptrdiff_t>(at + 1),
                    marked.begin() + static_cast<std::ptrdiff_t>(at + 1 + kColorDigits),
                    IsHexDigit)) {
      at += kColorDigits + 1;
      continue;
    }
    if (marked.substr(at).starts_with(kInfoOpen)) {
      // La charge d'un lien ne se lit pas : on saute jusqu'à sa fermeture.
      const std::size_t closing = marked.find(kInfoClose, at);
      at = closing == std::string_view::npos ? marked.size() : closing + kInfoClose.size();
      continue;
    }
    if (marked[at] == '<') {
      const std::size_t closing = marked.find('>', at);
      if (closing != std::string_view::npos) {
        at = closing + 1;
        continue;
      }
    }
    plain.push_back(marked[at]);
    ++at;
  }
  return plain;
}

bool QuestMatches(const QuestRecord& quest, const QuestInfo* info, std::string_view needle) {
  if (needle.empty()) {
    return true;
  }
  if (info != nullptr) {
    if (QuestTextContains(info->title, needle) || QuestTextContains(info->summary, needle) ||
        QuestTextContains(PlainQuestText(info->description), needle)) {
      return true;
    }
    if (info->npc.has_value() && QuestTextContains(info->npc->map_name, needle)) {
      return true;
    }
  }
  return std::ranges::any_of(quest.hunts, [needle](const QuestHunt& hunt) {
    return QuestTextContains(HuntTargetName(hunt), needle);
  });
}

bool AtlasMatches(const AtlasQuest& entry, const QuestCatalog* catalog,
                  std::string_view region_label, std::string_view needle) {
  if (needle.empty() || QuestTextContains(region_label, needle)) {
    return true;
  }
  if (catalog != nullptr && std::ranges::any_of(entry.steps, [&](std::uint32_t step) {
        return QuestMatches(QuestRecord{.quest_id = step}, catalog->Find(step), needle);
      })) {
    return true;
  }
  if (entry.giver.has_value() && (QuestTextContains(entry.giver->name, needle) ||
                                  QuestTextContains(entry.giver->map_name, needle))) {
    return true;
  }
  return std::ranges::any_of(entry.hunts, [needle](const AtlasHunt& hunt) {
    return QuestTextContains(hunt.mob_name, needle);
  });
}

std::vector<std::uint32_t> QuestsNamedByArc(const RecommendedCatalog& recommended,
                                            std::string_view needle) {
  std::vector<std::uint32_t> named;
  if (needle.empty()) {
    return named;
  }
  for (const RecommendedQuest& poster : recommended.entries()) {
    if (!poster.chain.has_value()) {
      continue;
    }
    for (const QuestChainStep& step : poster.chain->steps) {
      if (step.home_entry_id == 0 && QuestTextContains(step.title, needle)) {
        named.insert(named.end(), step.quests.begin(), step.quests.end());
      }
    }
  }
  std::ranges::sort(named);
  const auto repeated = std::ranges::unique(named);
  named.erase(repeated.begin(), repeated.end());
  return named;
}

bool AtlasNamedByArc(const AtlasQuest& entry, std::span<const std::uint32_t> named) {
  return std::ranges::any_of(entry.steps, [named](std::uint32_t quest_id) {
    return std::ranges::binary_search(named, quest_id);
  });
}

std::string_view QuestGroupKey(const QuestInfo* info, const QuestCatalog* catalog) {
  if (info == nullptr || catalog == nullptr) {
    return kQuestOtherCategory;
  }
  return catalog->CategoryOf(*info);
}

bool QuestInCategory(const QuestInfo* info, const QuestCatalog* catalog,
                     std::string_view category_key) {
  if (category_key.empty() || category_key == kQuestAllCategory) {
    return true;
  }
  return QuestGroupKey(info, catalog) == category_key;
}

std::vector<const QuestRecord*> QuestsOfTab(std::span<const QuestRecord> quests,
                                            const QuestCatalog* catalog, const QuestQuery& query,
                                            const QuestSortFacts& facts, std::int64_t now_unix_s) {
  std::vector<const QuestRecord*> rows;
  for (const QuestRecord& quest : quests) {
    const QuestInfo* info = catalog != nullptr ? catalog->Find(quest.quest_id) : nullptr;
    if (!QuestInTab(quest, info, query.tab)) {
      continue;
    }
    if (!QuestInCategory(info, catalog, query.category) ||
        !QuestMatches(quest, info, query.search)) {
      continue;
    }
    rows.push_back(&quest);
  }
  const auto received = [&facts](const QuestRecord* quest) {
    const auto found = facts.received_unix_s.find(quest->quest_id);
    return found == facts.received_unix_s.end() ? std::int64_t{0} : found->second;
  };
  switch (query.sort) {
    case ro::ui::QuestSort::kRecent:
      std::ranges::stable_sort(rows,
                               [&received](const QuestRecord* left, const QuestRecord* right) {
                                 return received(left) > received(right);
                               });
      break;
    case ro::ui::QuestSort::kTimeLeft: {
      // Une quête sans limite va au bout ; une échue garde sa place en tête.
      const auto deadline = [now_unix_s](const QuestRecord* quest) {
        return quest->expires_unix_s == 0
                   ? std::numeric_limits<std::int64_t>::max()
                   : static_cast<std::int64_t>(quest->expires_unix_s) - now_unix_s;
      };
      std::ranges::stable_sort(rows, std::ranges::less{}, deadline);
      break;
    }
    case ro::ui::QuestSort::kName:
      std::ranges::stable_sort(rows, [catalog](const QuestRecord* left, const QuestRecord* right) {
        return LessByName(left, right, catalog);
      });
      break;
    case ro::ui::QuestSort::kProgress:
      std::ranges::stable_sort(rows, std::ranges::greater{},
                               [](const QuestRecord* quest) { return QuestProgress(*quest); });
      break;
  }
  return rows;
}

std::vector<const QuestRecord*> TrackedQuests(std::span<const QuestRecord> quests,
                                              std::span<const std::uint32_t> tracked,
                                              const QuestCatalog* catalog,
                                              std::string_view current_map,
                                              bool current_map_first) {
  std::vector<const QuestRecord*> shown;
  for (const QuestRecord& quest : quests) {
    if (quest.active && std::ranges::find(tracked, quest.quest_id) != tracked.end()) {
      shown.push_back(&quest);
    }
  }
  if (current_map_first && !current_map.empty()) {
    const auto here = [catalog, current_map](const QuestRecord* quest) {
      const QuestInfo* info = catalog != nullptr ? catalog->Find(quest->quest_id) : nullptr;
      return info != nullptr && info->npc.has_value() && info->npc->map_name == current_map;
    };
    std::ranges::stable_partition(shown, here);
  }
  return shown;
}

}  // namespace moonclient
