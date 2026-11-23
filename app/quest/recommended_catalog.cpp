#include "quest/recommended_catalog.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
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
    step.quests = ReadIds(step_node["quests"]);
    step.finished_by = ReadIds(step_node["finished_by"]);
    step.variable = step_node["variable"].as<std::string>(std::string());
    step.done_at = step_node["done_at"].as<std::int32_t>(1);
    step.started_at = step_node["started_at"].as<std::int32_t>(1);
    step.after = ReadKeys(step_node["after"]);
    step.after_started = ReadKeys(step_node["after_started"]);
    step.needs = step_node["needs"].as<std::size_t>(0);
    step.base_level = step_node["base_level"].as<int>(0);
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
  // Une étape qui en demande une inconnue serait fermée pour toujours.
  for (const QuestChainStep& step : chain.steps) {
    for (const std::vector<std::string>* keys : {&step.after, &step.after_started}) {
      for (const std::string& key : *keys) {
        if (!chain.RankOf(key).has_value()) {
          throw YAML::BadConversion(node.Mark());
        }
      }
    }
  }
  return chain;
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
  return catalog;
}

const RecommendedQuest* RecommendedCatalog::Find(std::uint32_t entry_id) const {
  const auto found = std::ranges::find(entries_, entry_id, &RecommendedQuest::entry_id);
  return found != entries_.end() ? &*found : nullptr;
}

}  // namespace moonclient
