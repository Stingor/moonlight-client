#include "quest/quest_atlas.h"

#include <algorithm>
#include <compare>
#include <iterator>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <yaml-cpp/yaml.h>

#include "quest/quest_yaml_text.h"

namespace moonclient {
namespace {

constexpr int kSupportedVersion = 1;
// Une chasse s'écrit [monstre, nombre, nom].
constexpr std::size_t kHuntMob = 0;
constexpr std::size_t kHuntCount = 1;
constexpr std::size_t kHuntName = 2;
constexpr std::size_t kHuntFields = 3;
constexpr std::string_view kWikiScheme = "https://";

using QuestPair = std::pair<std::uint32_t, std::uint32_t>;

// Vrai si `key` n'a qu'une paire dans `sorted`, et qu'elle le lie à `partner`.
[[nodiscard]] bool OnlyPartnerIs(std::span<const QuestPair> sorted, std::uint32_t key,
                                 std::uint32_t partner) {
  const auto [first, last] = std::ranges::equal_range(sorted, key, {}, &QuestPair::first);
  return last - first == 1 && first->second == partner;
}

// UNE ENTRÉE EST LINÉAIRE quand chaque étape n'est remplacée que par la
// suivante, et que la suivante ne remplace qu'elle. `replacing` : (remplaçante,
// remplacée), rangé.
void MarkLinear(std::vector<AtlasQuest>& quests, std::span<const QuestPair> replacing) {
  std::vector<QuestPair> replaced_by;
  replaced_by.reserve(replacing.size());
  for (const auto& [replacing_id, replaced_id] : replacing) {
    replaced_by.emplace_back(replaced_id, replacing_id);
  }
  std::ranges::sort(replaced_by);
  for (AtlasQuest& quest : quests) {
    quest.linear = quest.steps.size() > 1;
    for (std::size_t rank = 0; quest.linear && rank + 1 < quest.steps.size(); ++rank) {
      const std::uint32_t here = quest.steps[rank];
      const std::uint32_t next = quest.steps[rank + 1];
      quest.linear = OnlyPartnerIs(replaced_by, here, next) && OnlyPartnerIs(replacing, next, here);
    }
  }
}

[[nodiscard]] AtlasGiver ReadGiver(const YAML::Node& giver) {
  return AtlasGiver{.name = giver["name"].as<std::string>(std::string()),
                    .map_name = giver["map"].as<std::string>(),
                    .cell_x = giver["x"].as<int>(0),
                    .cell_y = giver["y"].as<int>(0)};
}

AtlasQuest ReadQuest(std::uint32_t first_quest_id, const YAML::Node& node) {
  if (!node.IsMap() || !node["steps"] || !node["steps"].IsSequence()) {
    throw YAML::BadConversion(node.Mark());
  }
  AtlasQuest quest;
  quest.first_quest_id = first_quest_id;
  quest.region = node["region"].as<std::string>(std::string());
  if (const YAML::Node giver = node["giver"]; giver && giver.IsMap()) {
    quest.giver = ReadGiver(giver);
  }
  for (const YAML::Node& step : node["steps"]) {
    quest.steps.push_back(step.as<std::uint32_t>());
  }
  // ⚠ LA PREMIÈRE ÉTAPE EST LA CLÉ : une liste qui ne la porte pas en tête
  // désignerait un autre titre.
  if (quest.steps.empty() || quest.steps.front() != first_quest_id) {
    throw YAML::BadConversion(node.Mark());
  }
  if (const YAML::Node givers = node["givers"]; givers && givers.IsMap()) {
    for (const auto& step : givers) {
      if (!step.second.IsMap()) {
        throw YAML::BadConversion(step.second.Mark());
      }
      quest.step_givers.push_back(AtlasStepGiver{.quest_id = step.first.as<std::uint32_t>(),
                                                 .giver = ReadGiver(step.second)});
    }
  }
  if (const YAML::Node hunts = node["hunts"]; hunts && hunts.IsMap()) {
    for (const auto& step : hunts) {
      const auto quest_id = step.first.as<std::uint32_t>();
      for (const YAML::Node& hunt : step.second) {
        if (!hunt.IsSequence() || hunt.size() != kHuntFields) {
          throw YAML::BadConversion(hunt.Mark());
        }
        quest.hunts.push_back(AtlasHunt{.quest_id = quest_id,
                                        .mob_id = hunt[kHuntMob].as<std::uint32_t>(),
                                        .count = hunt[kHuntCount].as<std::uint32_t>(),
                                        .mob_name = hunt[kHuntName].as<std::string>()});
      }
    }
  }
  return quest;
}

}  // namespace

const AtlasGiver* AtlasQuest::GiverOfStep(std::uint32_t quest_id) const {
  if (quest_id == first_quest_id) {
    return giver.has_value() ? &*giver : nullptr;
  }
  const auto found = std::ranges::find(step_givers, quest_id, &AtlasStepGiver::quest_id);
  return found != step_givers.end() ? &found->giver : nullptr;
}

const AtlasGiver* AtlasQuest::GiverToSee(std::uint32_t journal_quest_id) const {
  const AtlasGiver* const first = giver.has_value() ? &*giver : nullptr;
  const auto held = std::ranges::find(steps, journal_quest_id);
  if (journal_quest_id == 0 || held == steps.end()) {
    return first;
  }
  if (const auto next = std::next(held); next != steps.end()) {
    if (const AtlasGiver* const poses_next = GiverOfStep(*next); poses_next != nullptr) {
      return poses_next;
    }
  }
  const AtlasGiver* const posed_held = GiverOfStep(journal_quest_id);
  return posed_held != nullptr ? posed_held : first;
}

ro::core::Result<QuestAtlas> QuestAtlas::Parse(std::string_view yaml_text) {
  YAML::Node whole;
  try {
    whole = YAML::Load(std::string(yaml_text));
  } catch (const YAML::Exception& failure) {
    return ro::core::Fail(ro::core::ErrorCode::kCorruptData,
                          std::string("atlas des quêtes : YAML illisible : ") + failure.what());
  }
  if (!whole.IsMap()) {
    return ro::core::Fail(ro::core::ErrorCode::kCorruptData,
                          "atlas des quêtes : le fichier n'est pas un objet");
  }
  const int read_version = quest_yaml::SchemaVersion(whole);
  if (read_version != kSupportedVersion) {
    return ro::core::Fail(
        ro::core::ErrorCode::kUnsupportedVersion,
        "atlas des quêtes : version " + std::to_string(read_version) + " non gérée");
  }

  QuestAtlas atlas;
  if (const YAML::Node regions = whole["regions"]; regions && regions.IsMap()) {
    for (const auto& entry : regions) {
      try {
        atlas.regions_.push_back(AtlasRegion{.key = entry.first.as<std::string>(),
                                             .name = entry.second.as<std::string>(std::string())});
      } catch (const YAML::Exception&) {
        ++atlas.skipped_;
      }
    }
  }
  if (const YAML::Node quests = whole["quests"]; quests && quests.IsMap()) {
    for (const auto& entry : quests) {
      try {
        atlas.quests_.push_back(ReadQuest(entry.first.as<std::uint32_t>(), entry.second));
      } catch (const YAML::Exception&) {
        ++atlas.skipped_;
      }
    }
  }
  std::ranges::stable_sort(atlas.quests_, {}, &AtlasQuest::first_quest_id);
  atlas.by_region_.resize(atlas.regions_.size());
  for (std::size_t rank = 0; rank < atlas.quests_.size(); ++rank) {
    const AtlasQuest& quest = atlas.quests_[rank];
    for (const std::uint32_t step : quest.steps) {
      atlas.step_index_.emplace_back(step, rank);
    }
    const auto region = std::ranges::find(atlas.regions_, quest.region, &AtlasRegion::key);
    const auto region_rank = static_cast<std::size_t>(region - atlas.regions_.begin());
    if (region == atlas.regions_.end()) {
      atlas.regions_.push_back(AtlasRegion{.key = quest.region, .name = quest.region});
      atlas.by_region_.emplace_back();
    }
    atlas.by_region_[region_rank].push_back(rank);
  }
  // UNE ÉTAPE QUE DEUX ENTRÉES REVENDIQUENT reste à la première.
  std::ranges::stable_sort(atlas.step_index_, {}, &std::pair<std::uint32_t, std::size_t>::first);
  if (const YAML::Node replaced_by = whole["replaced_by"]; replaced_by && replaced_by.IsMap()) {
    for (const auto& entry : replaced_by) {
      try {
        const auto replaced = entry.first.as<std::uint32_t>();
        if (!entry.second.IsSequence()) {
          throw YAML::BadConversion(entry.second.Mark());
        }
        for (const YAML::Node& replacing : entry.second) {
          atlas.replacing_.emplace_back(replacing.as<std::uint32_t>(), replaced);
        }
      } catch (const YAML::Exception&) {
        ++atlas.skipped_;
      }
    }
  }
  std::ranges::sort(atlas.replacing_);
  atlas.replaced_by_.reserve(atlas.replacing_.size());
  for (const auto& [replacing_id, replaced_id] : atlas.replacing_) {
    atlas.replaced_by_.emplace_back(replaced_id, replacing_id);
  }
  std::ranges::sort(atlas.replaced_by_);
  MarkLinear(atlas.quests_, atlas.replacing_);
  return atlas;
}

ro::core::Result<std::size_t> QuestAtlas::AttachWiki(std::string_view yaml_text) {
  YAML::Node whole;
  try {
    whole = YAML::Load(std::string(yaml_text));
  } catch (const YAML::Exception& failure) {
    return ro::core::Fail(ro::core::ErrorCode::kCorruptData,
                          std::string("pages du wiki : YAML illisible : ") + failure.what());
  }
  if (!whole.IsMap()) {
    return ro::core::Fail(ro::core::ErrorCode::kCorruptData,
                          "pages du wiki : le fichier n'est pas un objet");
  }
  const int read_version = quest_yaml::SchemaVersion(whole);
  if (read_version != kSupportedVersion) {
    return ro::core::Fail(ro::core::ErrorCode::kUnsupportedVersion,
                          "pages du wiki : version " + std::to_string(read_version) + " non gérée");
  }
  // ⚠ LE CLIENT N'OUVRE QUE DU « https:// » : une base qui mènerait ailleurs
  // refuse le fichier entier plutôt que d'écrire des liens.
  const std::string base = whole["base"] ? whole["base"].as<std::string>(std::string()) : "";
  if (!base.starts_with(kWikiScheme)) {
    return ro::core::Fail(ro::core::ErrorCode::kCorruptData,
                          "pages du wiki : `base` n'est pas une adresse https://");
  }
  // UNE ÉTAPE NOMME SA QUÊTE, et la meilleure page l'emporte : celle de la
  // quête avant celle de son épisode, puis celle de la première étape, puis
  // celle de la plus petite.
  struct Pick {
    bool whole_episode = true;
    bool later_step = true;
    std::uint32_t step = 0;
    auto operator<=>(const Pick&) const = default;
  };
  std::vector<std::optional<Pick>> picked(quests_.size());
  for (const auto& [key, whole_episode] :
       {std::pair{"quests", false}, std::pair{"episodes", true}}) {
    const YAML::Node links = whole[key];
    if (!links || !links.IsMap()) {
      continue;
    }
    for (const auto& entry : links) {
      try {
        const auto quest_id = entry.first.as<std::uint32_t>();
        const auto path = entry.second.as<std::string>();
        const AtlasQuest* const owner = FindByStep(quest_id);
        if (owner == nullptr || path.empty()) {
          continue;
        }
        const Pick pick{.whole_episode = whole_episode,
                        .later_step = quest_id != owner->first_quest_id,
                        .step = quest_id};
        const auto rank = static_cast<std::size_t>(owner - quests_.data());
        if (picked[rank].has_value() && *picked[rank] <= pick) {
          continue;
        }
        picked[rank] = pick;
        quests_[rank].wiki_address = base + path;
        quests_[rank].wiki_whole_episode = whole_episode;
      } catch (const YAML::Exception&) {
        continue;
      }
    }
  }
  return static_cast<std::size_t>(std::ranges::count_if(
      picked, [](const std::optional<Pick>& pick) { return pick.has_value(); }));
}

const AtlasRegion* QuestAtlas::FindRegion(std::string_view key) const {
  const auto found = std::ranges::find(regions_, key, &AtlasRegion::key);
  return found != regions_.end() ? &*found : nullptr;
}

const AtlasQuest* QuestAtlas::Find(std::uint32_t first_quest_id) const {
  const auto found =
      std::ranges::lower_bound(quests_, first_quest_id, {}, &AtlasQuest::first_quest_id);
  return found != quests_.end() && found->first_quest_id == first_quest_id ? &*found : nullptr;
}

const AtlasQuest* QuestAtlas::FindByStep(std::uint32_t quest_id) const {
  const auto found = std::ranges::lower_bound(step_index_, quest_id, {},
                                              &std::pair<std::uint32_t, std::size_t>::first);
  return found != step_index_.end() && found->first == quest_id ? &quests_[found->second] : nullptr;
}

std::vector<std::uint32_t> QuestAtlas::Overtaken(std::span<const std::uint32_t> reached) const {
  std::vector<std::uint32_t> overtaken;
  std::vector<std::uint32_t> pending(reached.begin(), reached.end());
  while (!pending.empty()) {
    const std::uint32_t replacing = pending.back();
    pending.pop_back();
    const auto [first, last] = std::ranges::equal_range(
        replacing_, replacing, {}, &std::pair<std::uint32_t, std::uint32_t>::first);
    for (auto edge = first; edge != last; ++edge) {
      // ⚠ UN CYCLE DE REMPLACEMENTS s'arrête à la quête déjà vue.
      if (std::ranges::find(overtaken, edge->second) == overtaken.end()) {
        overtaken.push_back(edge->second);
        pending.push_back(edge->second);
      }
    }
  }
  std::ranges::sort(overtaken);
  return overtaken;
}

std::vector<std::uint32_t> QuestAtlas::Ahead(std::uint32_t quest_id) const {
  std::vector<std::uint32_t> ahead;
  std::vector<std::uint32_t> pending{quest_id};
  while (!pending.empty()) {
    const std::uint32_t replaced = pending.back();
    pending.pop_back();
    const auto [first, last] =
        std::ranges::equal_range(replaced_by_, replaced, {}, &QuestPair::first);
    for (auto edge = first; edge != last; ++edge) {
      // ⚠ UN CYCLE DE REMPLACEMENTS s'arrête à la quête déjà vue.
      if (std::ranges::find(ahead, edge->second) == ahead.end()) {
        ahead.push_back(edge->second);
        pending.push_back(edge->second);
      }
    }
  }
  std::ranges::sort(ahead);
  return ahead;
}

std::vector<std::uint32_t> QuestAtlas::Bypassed(std::span<const std::uint32_t> reached) const {
  std::vector<std::uint32_t> known(reached.begin(), reached.end());
  std::ranges::sort(known);
  const auto holds = [&known](std::uint32_t quest_id) {
    return std::ranges::binary_search(known, quest_id);
  };
  std::vector<std::uint32_t> bypassed;
  // UN EMBRANCHEMENT : les paires d'une même remplacée, contiguës.
  for (auto fork = replaced_by_.begin(); fork != replaced_by_.end();) {
    const std::uint32_t replaced = fork->first;
    const auto fork_end =
        std::ranges::find_if(fork, replaced_by_.end(),
                             [replaced](const QuestPair& edge) { return edge.first != replaced; });
    for (auto taken = fork; taken != fork_end; ++taken) {
      if (!holds(taken->second)) {
        continue;
      }
      const std::vector<std::uint32_t> ahead = Ahead(taken->second);
      for (auto other = fork; other != fork_end; ++other) {
        if (!holds(other->second) && !std::ranges::binary_search(ahead, other->second)) {
          bypassed.push_back(other->second);
        }
      }
    }
    fork = fork_end;
  }
  std::ranges::sort(bypassed);
  const auto [tail_first, tail_last] = std::ranges::unique(bypassed);
  bypassed.erase(tail_first, tail_last);
  return bypassed;
}

}  // namespace moonclient
