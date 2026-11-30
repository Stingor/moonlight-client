#include "quest/recommended_catalog.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <yaml-cpp/yaml.h>

#include "quest/quest_yaml_text.h"

namespace moonclient {
namespace {

using quest_yaml::Text;

constexpr int kSupportedVersion = 1;

[[nodiscard]] std::optional<QuestNpc> ReadNpc(const YAML::Node& npc) {
  if (!npc || !npc.IsMap()) {
    return std::nullopt;
  }
  QuestNpc place;
  place.sprite = npc["sprite"].as<std::string>(std::string());
  place.map_name = npc["map"].as<std::string>(std::string());
  place.cell_x = npc["x"].as<int>(0);
  place.cell_y = npc["y"].as<int>(0);
  place.name = npc["name"].as<std::string>(std::string());
  return place;
}

[[nodiscard]] std::vector<std::uint32_t> ReadIds(const YAML::Node& node) {
  std::vector<std::uint32_t> ids;
  if (node && node.IsSequence()) {
    for (const YAML::Node& id : node) {
      ids.push_back(id.as<std::uint32_t>());
    }
  }
  return ids;
}

// « 14: { map, x, y } » ou « 14: [{ map, x, y }, …] » par valeur de la
// variable, rangés par valeur croissante ; une liste vide : PNJ inconnu.
[[nodiscard]] std::vector<QuestGuideStop> ReadGuide(const YAML::Node& node) {
  std::vector<QuestGuideStop> guide;
  if (!node) {
    return guide;
  }
  if (!node.IsMap()) {
    throw YAML::BadConversion(node.Mark());
  }
  for (const auto& entry : node) {
    QuestGuideStop& stop = guide.emplace_back();
    stop.from_value = entry.first.as<std::int32_t>();
    const auto read_one = [&stop](const YAML::Node& place) {
      std::optional<QuestNpc> npc = ReadNpc(place);
      if (!npc.has_value()) {
        throw YAML::BadConversion(place.Mark());
      }
      stop.npcs.push_back(std::move(*npc));
    };
    if (entry.second.IsSequence()) {
      for (const YAML::Node& place : entry.second) {
        read_one(place);
      }
    } else {
      read_one(entry.second);
    }
  }
  std::ranges::sort(guide, {}, &QuestGuideStop::from_value);
  return guide;
}

[[nodiscard]] std::vector<std::string> ReadKeys(const YAML::Node& node) {
  std::vector<std::string> keys;
  if (node && node.IsSequence()) {
    for (const YAML::Node& key : node) {
      keys.push_back(key.as<std::string>());
    }
  }
  return keys;
}

// « 3275f0 » : six chiffres hexadécimaux, sans dièse.
[[nodiscard]] std::uint32_t ReadColor(const YAML::Node& node) {
  constexpr std::size_t kHexDigits = 6;
  constexpr int kHexBase = 16;
  const std::string text = node.as<std::string>(std::string());
  if (text.size() != kHexDigits || !std::ranges::all_of(text, [](char digit) {
        return std::isxdigit(static_cast<unsigned char>(digit)) != 0;
      })) {
    throw YAML::BadConversion(node.Mark());
  }
  return static_cast<std::uint32_t>(std::stoul(text, nullptr, kHexBase));
}

QuestChain ReadChain(const YAML::Node& node, std::string_view language,
                     std::string_view file_language) {
  if (!node.IsMap() || !node["steps"] || !node["steps"].IsMap() || !node["lines"] ||
      !node["lines"].IsSequence()) {
    throw YAML::BadConversion(node.Mark());
  }
  QuestChain chain;
  chain.title = Text(node["title"], language, file_language);
  for (const auto& entry : node["steps"]) {
    const YAML::Node& step_node = entry.second;
    if (!step_node.IsMap() || !step_node["title"]) {
      throw YAML::BadConversion(step_node.Mark());
    }
    QuestChainStep step;
    step.key = entry.first.as<std::string>();
    step.title = Text(step_node["title"], language, file_language);
    step.episode = step_node["episode"].as<std::string>(std::string());
    step.hint = Text(step_node["hint"], language, file_language);
    step.npc = ReadNpc(step_node["npc"]);
    step.guide = ReadGuide(step_node["guide"]);
    step.quests = ReadIds(step_node["quests"]);
    step.finished_by = ReadIds(step_node["finished_by"]);
    step.variable = step_node["variable"].as<std::string>(std::string());
    step.done_at = step_node["done_at"].as<std::int32_t>(1);
    step.started_at = step_node["started_at"].as<std::int32_t>(1);
    if (const YAML::Node detours = step_node["detours"]; detours && detours.IsSequence()) {
      for (const YAML::Node& value : detours) {
        step.detours.push_back(value.as<std::int32_t>());
      }
    }
    step.after = ReadKeys(step_node["after"]);
    step.after_started = ReadKeys(step_node["after_started"]);
    step.needs = step_node["needs"].as<std::size_t>(0);
    step.base_level = step_node["base_level"].as<int>(0);
    step.side = step_node["side"].as<bool>(false);
    chain.steps.push_back(std::move(step));
  }
  for (const YAML::Node& line_node : node["lines"]) {
    if (!line_node.IsMap() || !line_node["stops"] || !line_node["stops"].IsSequence()) {
      throw YAML::BadConversion(line_node.Mark());
    }
    QuestChainLine line;
    line.key = line_node["key"].as<std::string>(std::string());
    line.title = Text(line_node["title"], language, file_language);
    line.color_rgb = ReadColor(line_node["color"]);
    for (const YAML::Node& stop_node : line_node["stops"]) {
      std::vector<std::size_t>& stop = line.stops.emplace_back();
      const auto read_key = [&](const YAML::Node& key) {
        const std::optional<std::size_t> rank = chain.RankOf(key.as<std::string>());
        if (!rank.has_value()) {
          throw YAML::BadConversion(key.Mark());
        }
        stop.push_back(*rank);
      };
      if (stop_node.IsSequence()) {
        for (const YAML::Node& key : stop_node) {
          read_key(key);
        }
      } else {
        read_key(stop_node);
      }
    }
    chain.lines.push_back(std::move(line));
  }
  return chain;
}

// L'ÉTAPE QU'UNE AUTRE AFFICHE PORTE EN PROPRE sous cette clé ; nullptr : aucune.
[[nodiscard]] const QuestChainStep* OwnStepElsewhere(const std::vector<RecommendedQuest>& entries,
                                                     const std::vector<bool>& dropped,
                                                     std::size_t asking, std::string_view key,
                                                     std::uint32_t& home_entry_id) {
  for (std::size_t other = 0; other < entries.size(); ++other) {
    if (other == asking || dropped[other] || !entries[other].chain.has_value()) {
      continue;
    }
    for (const QuestChainStep& step : entries[other].chain->steps) {
      if (step.home_entry_id == 0 && step.key == key) {
        home_entry_id = entries[other].entry_id;
        return &step;
      }
    }
  }
  return nullptr;
}

// LES ÉTAPES QU'UN PARCOURS ATTEND SUR UNE AUTRE AFFICHE, empruntées à celle-ci.
// Une affiche est écartée quand une de ses étapes en attend une que nulle
// affiche ne porte — elle serait fermée pour toujours —, ou porte la clé d'une
// étape d'une affiche précédente : une marque ou un lien ne saurait laquelle.
// Rend le nombre d'affiches écartées.
std::size_t BorrowSteps(std::vector<RecommendedQuest>& entries) {
  std::vector<bool> dropped(entries.size(), false);
  for (std::size_t asking = 0; asking < entries.size(); ++asking) {
    if (!entries[asking].chain.has_value()) {
      continue;
    }
    for (std::size_t before = 0; before < asking && !dropped[asking]; ++before) {
      if (dropped[before] || !entries[before].chain.has_value()) {
        continue;
      }
      dropped[asking] =
          std::ranges::any_of(entries[asking].chain->steps, [&](const QuestChainStep& step) {
            return entries[before].chain->RankOf(step.key).has_value();
          });
    }
  }
  std::vector<std::vector<QuestChainStep>> borrowed(entries.size());
  for (std::size_t asking = 0; asking < entries.size(); ++asking) {
    if (dropped[asking] || !entries[asking].chain.has_value()) {
      continue;
    }
    const QuestChain& chain = *entries[asking].chain;
    for (const QuestChainStep& step : chain.steps) {
      for (const std::vector<std::string>* keys : {&step.after, &step.after_started}) {
        for (const std::string& key : *keys) {
          if (chain.RankOf(key).has_value() ||
              std::ranges::contains(borrowed[asking], key, &QuestChainStep::key)) {
            continue;
          }
          std::uint32_t home_entry_id = 0;
          const QuestChainStep* found =
              OwnStepElsewhere(entries, dropped, asking, key, home_entry_id);
          if (found == nullptr) {
            dropped[asking] = true;
            break;
          }
          QuestChainStep& copy = borrowed[asking].emplace_back(*found);
          copy.home_entry_id = home_entry_id;
        }
      }
    }
  }
  for (std::size_t asking = 0; asking < entries.size(); ++asking) {
    if (!dropped[asking] && entries[asking].chain.has_value()) {
      std::ranges::move(borrowed[asking], std::back_inserter(entries[asking].chain->steps));
    }
  }
  std::size_t kept = 0;
  for (std::size_t rank = 0; rank < entries.size(); ++rank) {
    if (!dropped[rank]) {
      if (kept != rank) {
        entries[kept] = std::move(entries[rank]);
      }
      ++kept;
    }
  }
  const std::size_t dropped_count = entries.size() - kept;
  entries.resize(kept);
  return dropped_count;
}

RecommendedQuest ReadEntry(std::uint32_t entry_id, const YAML::Node& node,
                           std::string_view language, std::string_view file_language) {
  if (!node.IsMap() || !node["title"]) {
    throw YAML::BadConversion(node.Mark());
  }
  RecommendedQuest entry;
  entry.entry_id = entry_id;
  entry.title = Text(node["title"], language, file_language);
  entry.summary = Text(node["summary"], language, file_language);
  entry.icon = node["icon"].as<std::string>(std::string());
  entry.image = node["image"].as<std::string>(std::string());
  entry.npc = ReadNpc(node["npc"]);
  if (const YAML::Node blocks = node["blocks"]; blocks && blocks.IsSequence()) {
    for (const YAML::Node& block : blocks) {
      entry.blocks.push_back(Text(block, language, file_language));
    }
  }
  if (const YAML::Node chain = node["chain"]; chain) {
    entry.chain = ReadChain(chain, language, file_language);
  }
  return entry;
}

}  // namespace

ro::core::Result<RecommendedCatalog> RecommendedCatalog::Parse(std::string_view yaml_text,
                                                               std::string_view language) {
  YAML::Node whole;
  try {
    whole = YAML::Load(std::string(yaml_text));
  } catch (const YAML::Exception& failure) {
    return ro::core::Fail(ro::core::ErrorCode::kCorruptData,
                          std::string("recommandations : YAML illisible : ") + failure.what());
  }
  if (!whole.IsMap()) {
    return ro::core::Fail(ro::core::ErrorCode::kCorruptData,
                          "recommandations : le fichier n'est pas un objet");
  }
  const int read_version = quest_yaml::SchemaVersion(whole);
  if (read_version != kSupportedVersion) {
    return ro::core::Fail(
        ro::core::ErrorCode::kUnsupportedVersion,
        "recommandations : version " + std::to_string(read_version) + " non gérée");
  }
  const std::string file_language = quest_yaml::FileLanguage(whole);
  RecommendedCatalog catalog;
  if (const YAML::Node entries = whole["recommended"]; entries && entries.IsMap()) {
    for (const auto& entry : entries) {
      try {
        catalog.entries_.push_back(
            ReadEntry(entry.first.as<std::uint32_t>(), entry.second, language, file_language));
      } catch (const YAML::Exception&) {
        ++catalog.skipped_;
      }
    }
  }
  catalog.skipped_ += BorrowSteps(catalog.entries_);
  return catalog;
}

ro::core::Result<std::size_t> RecommendedCatalog::ApplyGuides(std::string_view yaml_text) {
  YAML::Node whole;
  try {
    whole = YAML::Load(std::string(yaml_text));
  } catch (const YAML::Exception& failure) {
    return ro::core::Fail(ro::core::ErrorCode::kCorruptData,
                          std::string("guides : YAML illisible : ") + failure.what());
  }
  if (!whole.IsMap() || quest_yaml::SchemaVersion(whole) != kSupportedVersion) {
    return ro::core::Fail(ro::core::ErrorCode::kUnsupportedVersion, "guides : version non gérée");
  }
  std::size_t guided = 0;
  const YAML::Node guides = whole["guides"];
  if (!guides || !guides.IsMap()) {
    return guided;
  }
  for (RecommendedQuest& entry : entries_) {
    const YAML::Node steps = guides[std::to_string(entry.entry_id)];
    if (!entry.chain.has_value() || !steps || !steps.IsMap()) {
      continue;
    }
    for (QuestChainStep& step : entry.chain->steps) {
      const YAML::Node guide = steps[step.key];
      if (step.home_entry_id != 0 || !step.guide.empty() || !guide) {
        continue;
      }
      try {
        step.guide = ReadGuide(guide);
      } catch (const YAML::Exception&) {
        continue;
      }
      if (!step.guide.empty()) {
        ++guided;
      }
    }
  }
  return guided;
}

const RecommendedQuest* RecommendedCatalog::Find(std::uint32_t entry_id) const {
  const auto found = std::ranges::find(entries_, entry_id, &RecommendedQuest::entry_id);
  return found != entries_.end() ? &*found : nullptr;
}

}  // namespace moonclient
