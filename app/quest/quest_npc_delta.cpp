// Les PNJ posés sur des quêtes depuis le jeu. Voir l'en-tête.

#include "quest/quest_npc_delta.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <utility>

#include <yaml-cpp/yaml.h>

#include "ro/core/error.h"
#include "ro/core/file_write.h"
#include "ro/core/log.h"
#include "ro/core/utf8_path.h"

#include "game/save_folder.h"

namespace moonclient {
namespace {

constexpr int kDeltaVersion = 1;

constexpr std::string_view kDeltaHeader =
    "# LES PNJ POSÉS SUR DES QUÊTES depuis le jeu, par « Poser sur la quête choisie »\n"
    "# (menu d'un NPC, « Outils du staff »). Le client les montre déjà dans le\n"
    "# journal ; dist/data/yaml_files/quests.yml ne les porte qu'après la fusion :\n"
    "#\n"
    "#     python scripts/yaml_tables/apply_quest_npc_delta.py --installation <jeu> --apply\n"
    "#\n"
    "# Le titre ne sert qu'à relire : la fusion ne prend que le nœud npc.\n";

}  // namespace

std::filesystem::path QuestNpcDeltaPath(const std::filesystem::path& client_root) {
  return client_root / kSaveFolder / kQuestNpcDeltaFileName;
}

std::vector<QuestNpcPose> ParseQuestNpcDelta(std::string_view text) {
  std::vector<QuestNpcPose> poses;
  YAML::Node whole;
  try {
    whole = YAML::Load(std::string(text));
  } catch (const YAML::Exception& broken) {
    ro::core::LogWarning("quêtes : delta des PNJ illisible ({})", broken.what());
    return poses;
  }
  const YAML::Node quests = whole["quests"];
  if (!quests || !quests.IsMap()) {
    return poses;
  }
  for (const auto& entry : quests) {
    try {
      const YAML::Node npc = entry.second["npc"];
      if (!npc || !npc.IsMap()) {
        continue;
      }
      QuestNpcPose pose{
          .quest_id = entry.first.as<std::uint32_t>(),
          .title = entry.second["title"].as<std::string>(std::string()),
          .place = QuestNpcPlace{.sprite = npc["sprite"].as<std::string>(std::string()),
                                 .map_name = npc["map"].as<std::string>(std::string()),
                                 .cell_x = npc["x"].as<int>(0),
                                 .cell_y = npc["y"].as<int>(0)}};
      if (pose.quest_id != 0 && !pose.place.map_name.empty()) {
        PutQuestNpcPose(poses, std::move(pose));
      }
    } catch (const YAML::Exception& broken) {
      ro::core::LogWarning("quêtes : entrée du delta des PNJ ignorée ({})", broken.what());
    }
  }
  return poses;
}

std::string QuestNpcDeltaText(const std::vector<QuestNpcPose>& poses) {
  YAML::Emitter out;
  out << YAML::BeginMap << YAML::Key << "version" << YAML::Value << kDeltaVersion;
  out << YAML::Key << "quests" << YAML::Value << YAML::BeginMap;
  for (const QuestNpcPose& pose : poses) {
    out << YAML::Key << pose.quest_id << YAML::Value << YAML::BeginMap;
    if (!pose.title.empty()) {
      out << YAML::Key << "title" << YAML::Value << pose.title;
    }
    out << YAML::Key << "npc" << YAML::Value << YAML::BeginMap;
    out << YAML::Key << "sprite" << YAML::Value << pose.place.sprite;
    out << YAML::Key << "map" << YAML::Value << pose.place.map_name;
    out << YAML::Key << "x" << YAML::Value << pose.place.cell_x;
    out << YAML::Key << "y" << YAML::Value << pose.place.cell_y;
    out << YAML::EndMap << YAML::EndMap;
  }
  out << YAML::EndMap << YAML::EndMap;
  return std::string(kDeltaHeader) + out.c_str() + "\n";
}

void PutQuestNpcPose(std::vector<QuestNpcPose>& poses, QuestNpcPose pose) {
  const auto at = std::ranges::lower_bound(poses, pose.quest_id, {}, &QuestNpcPose::quest_id);
  if (at != poses.end() && at->quest_id == pose.quest_id) {
    *at = std::move(pose);
  } else {
    poses.insert(at, std::move(pose));
  }
}

std::vector<QuestNpcPose> LoadQuestNpcDelta(const std::filesystem::path& client_root) {
  std::ifstream file(QuestNpcDeltaPath(client_root), std::ios::binary);
  if (!file) {
    return {};
  }
  const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  return ParseQuestNpcDelta(text);
}

bool SaveQuestNpcDelta(const std::filesystem::path& client_root,
                       const std::vector<QuestNpcPose>& poses) {
  const std::filesystem::path path = QuestNpcDeltaPath(client_root);
  if (const ro::core::Result<void> written =
          ro::core::WriteFileAtomically(path, QuestNpcDeltaText(poses));
      !written) {
    ro::core::LogWarning("quêtes : delta des PNJ non écrit dans {} ({})",
                         ro::core::Utf8FromPath(path), ro::core::Describe(written.error()));
    return false;
  }
  return true;
}

}  // namespace moonclient
