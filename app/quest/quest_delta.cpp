// Les retouches des quêtes faites depuis le jeu. Voir l'en-tête.

#include "quest/quest_delta.h"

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

// LE DELTA DES SEULS PNJ POSÉS se relit quand celui des quêtes manque, PNJ
// seuls : son titre n'est qu'une aide à la relecture, pas une retouche. La
// première écriture le reprend dans le delta des quêtes.
constexpr std::string_view kNpcOnlyDeltaFileName = "quest_npc_delta.yml";

constexpr std::string_view kDeltaHeader =
    "# LES RETOUCHES DES QUÊTES faites depuis le jeu par le staff : « Poser sur la\n"
    "# quête choisie » (menu d'un NPC, « Outils du staff »), « Assigner cette place »\n"
    "# (Ctrl+Alt+clic droit d'un modèle ou du sol) et « Modifier la quête »\n"
    "# (journal des quêtes). Le client les montre déjà ; dist/data/yaml_files/quests.yml\n"
    "# ne les porte qu'après la fusion :\n"
    "#\n"
    "#     python scripts/yaml_tables/apply_quest_delta.py --installation <jeu> --apply\n";

[[nodiscard]] std::optional<std::string> TextField(const YAML::Node& entry, const char* key) {
  const YAML::Node field = entry[key];
  if (!field || !field.IsScalar()) {
    return std::nullopt;
  }
  return field.as<std::string>();
}

[[nodiscard]] QuestDeltaEntry& EntryFor(std::vector<QuestDeltaEntry>& entries,
                                        std::uint32_t quest_id) {
  const auto at = std::ranges::lower_bound(entries, quest_id, {}, &QuestDeltaEntry::quest_id);
  if (at != entries.end() && at->quest_id == quest_id) {
    return *at;
  }
  return *entries.insert(at, QuestDeltaEntry{.quest_id = quest_id});
}

void DropEmpty(std::vector<QuestDeltaEntry>& entries) {
  std::erase_if(entries, [](const QuestDeltaEntry& entry) { return entry.empty(); });
}

[[nodiscard]] std::optional<std::string> ReadFile(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return std::nullopt;
  }
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

}  // namespace

std::filesystem::path QuestDeltaPath(const std::filesystem::path& client_root) {
  return client_root / kSaveFolder / kQuestDeltaFileName;
}

std::vector<QuestDeltaEntry> ParseQuestDelta(std::string_view text) {
  std::vector<QuestDeltaEntry> entries;
  YAML::Node whole;
  try {
    whole = YAML::Load(std::string(text));
  } catch (const YAML::Exception& broken) {
    ro::core::LogWarning("quêtes : delta des retouches illisible ({})", broken.what());
    return entries;
  }
  const YAML::Node quests = whole["quests"];
  if (!quests || !quests.IsMap()) {
    return entries;
  }
  for (const auto& item : quests) {
    try {
      const YAML::Node entry = item.second;
      QuestDeltaEntry read{.quest_id = item.first.as<std::uint32_t>(),
                           .language = entry["language"].as<std::string>(std::string()),
                           .title = TextField(entry, "title"),
                           .summary = TextField(entry, "summary"),
                           .description = TextField(entry, "description")};
      if (const YAML::Node npc = entry["npc"]; npc && npc.IsMap()) {
        QuestNpcPlace place{.sprite = npc["sprite"].as<std::string>(std::string()),
                            .map_name = npc["map"].as<std::string>(std::string()),
                            .cell_x = npc["x"].as<int>(0),
                            .cell_y = npc["y"].as<int>(0)};
        if (!place.map_name.empty()) {
          read.npc = std::move(place);
        }
      }
      if (const YAML::Node place = entry["place"]; place && place.IsMap()) {
        QuestPlace where{.map_name = place["map"].as<std::string>(std::string()),
                         .cell_x = place["x"].as<int>(0),
                         .cell_y = place["y"].as<int>(0)};
        if (!where.map_name.empty()) {
          read.place = std::move(where);
        }
      }
      if (read.quest_id != 0 && !read.empty()) {
        EntryFor(entries, read.quest_id) = std::move(read);
      }
    } catch (const YAML::Exception& broken) {
      ro::core::LogWarning("quêtes : entrée du delta des retouches ignorée ({})", broken.what());
    }
  }
  return entries;
}

std::string QuestDeltaText(const std::vector<QuestDeltaEntry>& entries) {
  YAML::Emitter out;
  out << YAML::BeginMap << YAML::Key << "version" << YAML::Value << kDeltaVersion;
  out << YAML::Key << "quests" << YAML::Value << YAML::BeginMap;
  for (const QuestDeltaEntry& entry : entries) {
    out << YAML::Key << entry.quest_id << YAML::Value << YAML::BeginMap;
    if (entry.retouches_text() && !entry.language.empty()) {
      out << YAML::Key << "language" << YAML::Value << entry.language;
    }
    const auto text = [&out](const char* key, const std::optional<std::string>& value) {
      if (!value.has_value()) {
        return;
      }
      out << YAML::Key << key << YAML::Value;
      // 🔴 UNE DESCRIPTION SUR PLUSIEURS LIGNES s'écrit entre guillemets, ses
      // sauts de ligne échappés : le bloc littéral de yaml-cpp désindente la
      // ligne qui suit une ligne vide, et la relecture perdrait le texte. Le
      // script de fusion la récrit en bloc dans `quests.yml`.
      if (value->find('\n') != std::string::npos) {
        out << YAML::DoubleQuoted;
      }
      out << *value;
    };
    text("title", entry.title);
    text("summary", entry.summary);
    text("description", entry.description);
    if (entry.npc.has_value()) {
      out << YAML::Key << "npc" << YAML::Value << YAML::BeginMap;
      out << YAML::Key << "sprite" << YAML::Value << entry.npc->sprite;
      out << YAML::Key << "map" << YAML::Value << entry.npc->map_name;
      out << YAML::Key << "x" << YAML::Value << entry.npc->cell_x;
      out << YAML::Key << "y" << YAML::Value << entry.npc->cell_y;
      out << YAML::EndMap;
    }
    if (entry.place.has_value()) {
      out << YAML::Key << "place" << YAML::Value << YAML::BeginMap;
      out << YAML::Key << "map" << YAML::Value << entry.place->map_name;
      out << YAML::Key << "x" << YAML::Value << entry.place->cell_x;
      out << YAML::Key << "y" << YAML::Value << entry.place->cell_y;
      out << YAML::EndMap;
    }
    out << YAML::EndMap;
  }
  out << YAML::EndMap << YAML::EndMap;
  return std::string(kDeltaHeader) + out.c_str() + "\n";
}

const QuestDeltaEntry* FindQuestDelta(const std::vector<QuestDeltaEntry>& entries,
                                      std::uint32_t quest_id) {
  const auto at = std::ranges::lower_bound(entries, quest_id, {}, &QuestDeltaEntry::quest_id);
  return at != entries.end() && at->quest_id == quest_id ? &*at : nullptr;
}

void PutQuestNpc(std::vector<QuestDeltaEntry>& entries, std::uint32_t quest_id,
                 const QuestNpcPlace& place) {
  EntryFor(entries, quest_id).npc = place;
}

void PutQuestPlace(std::vector<QuestDeltaEntry>& entries, std::uint32_t quest_id,
                   const QuestPlace& place) {
  EntryFor(entries, quest_id).place = place;
}

void PutQuestTexts(std::vector<QuestDeltaEntry>& entries, std::uint32_t quest_id,
                   std::string_view language, const QuestTexts& wanted, const QuestTexts& catalog) {
  QuestDeltaEntry& entry = EntryFor(entries, quest_id);
  const auto keep = [](const std::string& value, const std::string& from_catalog) {
    return value != from_catalog ? std::optional<std::string>(value) : std::nullopt;
  };
  entry.title = keep(wanted.title, catalog.title);
  entry.summary = keep(wanted.summary, catalog.summary);
  entry.description = keep(wanted.description, catalog.description);
  entry.language = entry.retouches_text() ? std::string(language) : std::string();
  DropEmpty(entries);
}

void ForgetQuestTexts(std::vector<QuestDeltaEntry>& entries, std::uint32_t quest_id) {
  QuestDeltaEntry& entry = EntryFor(entries, quest_id);
  entry.title.reset();
  entry.summary.reset();
  entry.description.reset();
  entry.language.clear();
  DropEmpty(entries);
}

std::vector<QuestDeltaEntry> LoadQuestDelta(const std::filesystem::path& client_root) {
  if (const std::optional<std::string> text = ReadFile(QuestDeltaPath(client_root))) {
    return ParseQuestDelta(*text);
  }
  const std::optional<std::string> npc_only =
      ReadFile(client_root / kSaveFolder / kNpcOnlyDeltaFileName);
  if (!npc_only.has_value()) {
    return {};
  }
  std::vector<QuestDeltaEntry> entries = ParseQuestDelta(*npc_only);
  for (QuestDeltaEntry& entry : entries) {
    entry.title.reset();
    entry.summary.reset();
    entry.description.reset();
    entry.language.clear();
  }
  DropEmpty(entries);
  return entries;
}

bool SaveQuestDelta(const std::filesystem::path& client_root,
                    const std::vector<QuestDeltaEntry>& entries) {
  const std::filesystem::path path = QuestDeltaPath(client_root);
  if (const ro::core::Result<void> written =
          ro::core::WriteFileAtomically(path, QuestDeltaText(entries));
      !written) {
    ro::core::LogWarning("quêtes : delta des retouches non écrit dans {} ({})",
                         ro::core::Utf8FromPath(path), ro::core::Describe(written.error()));
    return false;
  }
  return true;
}

}  // namespace moonclient
