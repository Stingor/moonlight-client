// La trace que chacun laisse dans la neige. Voir l'en-tête.

#include "ro/vfs/footprints.h"

#include <array>
#include <expected>
#include <utility>

#include <yaml-cpp/yaml.h>

#include "yaml_required.h"

namespace ro::vfs {

// CE QUI LIT LES LIGNES, hors de l'en-tête, qui ne connaît pas yaml-cpp.
struct FootprintReader {
  static constexpr int kSupportedVersion = 1;
  // La taille s'écrit en centièmes. Au-delà, c'est une faute de frappe.
  static constexpr float kWholeSize = 100.0F;
  static constexpr float kLeastSize = 5.0F;
  static constexpr float kMostSize = 1000.0F;

  static core::Error Refused(std::string_view path, const std::string& detail) {
    return core::Error{core::ErrorCode::kCorruptData, std::string(path) + " : " + detail};
  }

  static FootprintTable::Line Line(const YAML::Node& node) {
    if (!node.IsMap()) {
      throw YAML::RepresentationException(node.Mark(), "une ligne {gait: …, size: …} attendue");
    }
    FootprintTable::Line line;
    if (const YAML::Node gait = node["gait"]) {
      constexpr std::array<std::pair<std::string_view, Gait>, 6> kNames = {{
          {"feet", Gait::kFeet},
          {"paws", Gait::kPaws},
          {"legs", Gait::kLegs},
          {"hop", Gait::kHop},
          {"trail", Gait::kTrail},
          {"none", Gait::kNone},
      }};
      const auto name = gait.as<std::string>();
      for (const auto& [known, meant] : kNames) {
        if (known == name) {
          line.gait = meant;
        }
      }
      if (!line.gait.has_value()) {
        throw YAML::RepresentationException(gait.Mark(), "allure inconnue : " + name);
      }
    }
    if (const YAML::Node size = node["size"]) {
      const auto written = size.as<float>();
      if (!(written >= kLeastSize && written <= kMostSize)) {
        throw YAML::RepresentationException(size.Mark(), "une taille de 5 à 1000 attendue");
      }
      line.size = written / kWholeSize;
    }
    return line;
  }

  template <typename Key>
  static std::map<Key, FootprintTable::Line, std::less<>> Section(const YAML::Node& root,
                                                                  const char* name) {
    std::map<Key, FootprintTable::Line, std::less<>> lines;
    // Une section vide s'écrit aussi sans accolades.
    if (const YAML::Node section = root[name]; section && !section.IsNull()) {
      for (const auto& pair : section) {
        lines.insert_or_assign(pair.first.as<Key>(), Line(pair.second));
      }
    }
    return lines;
  }
};

FootprintTable FootprintTable::Load(Vfs& vfs, std::string* refused) {
  FootprintTable table;
  const auto read = [&](std::string_view path, auto parse) {
    const auto bytes = vfs.Read(std::string(path));
    if (!bytes) {
      return;
    }
    const auto done = (table.*parse)({reinterpret_cast<const char*>(bytes->data()), bytes->size()});
    if (!done && refused != nullptr) {
      refused->append(refused->empty() ? "" : " ; ").append(core::Describe(done.error()));
    }
  };
  read(kMonsterFootprintPath, &FootprintTable::ReadMonsters);
  read(kFootprintPath, &FootprintTable::ReadEdited);
  return table;
}

core::Result<void> FootprintTable::ReadEdited(std::string_view yaml_text) {
  // yaml-cpp signale par exception : elle ne franchit pas cette fonction.
  try {
    const auto root = VersionedRoot(yaml_text, FootprintReader::kSupportedVersion);
    if (!root) {
      return std::unexpected(FootprintReader::Refused(kFootprintPath, root.error()));
    }
    FootprintTable read;
    if (const YAML::Node players = (*root)["players"]) {
      read.players_ = FootprintReader::Line(players);
    }
    if (const YAML::Node npcs = (*root)["npcs"]) {
      read.npcs_ = FootprintReader::Line(npcs);
    }
    for (auto& [job, line] : FootprintReader::Section<std::uint32_t>(*root, "jobs")) {
      read.jobs_.emplace(job, line);
    }
    for (auto& [id, line] : FootprintReader::Section<std::uint32_t>(*root, "monsters")) {
      read.overrides_.emplace(id, line);
    }
    read.sprites_ = FootprintReader::Section<std::string>(*root, "sprites");
    read.monsters_ = std::move(monsters_);
    *this = std::move(read);
  } catch (const YAML::Exception& failure) {
    return std::unexpected(FootprintReader::Refused(kFootprintPath, failure.what()));
  }
  return {};
}

core::Result<void> FootprintTable::ReadMonsters(std::string_view yaml_text) {
  try {
    const auto root = VersionedRoot(yaml_text, FootprintReader::kSupportedVersion);
    if (!root) {
      return std::unexpected(FootprintReader::Refused(kMonsterFootprintPath, root.error()));
    }
    std::map<std::uint32_t, Monster> monsters;
    for (const auto& pair : Required(*root, "monsters")) {
      monsters.insert_or_assign(
          pair.first.as<std::uint32_t>(),
          Monster{.sprite = Required(pair.second, "sprite").as<std::string>(),
                  .print = FootprintReader::Line(pair.second).Over(Footprint())});
    }
    monsters_ = std::move(monsters);
  } catch (const YAML::Exception& failure) {
    return std::unexpected(FootprintReader::Refused(kMonsterFootprintPath, failure.what()));
  }
  return {};
}

Footprint FootprintTable::Of(std::uint32_t job, bool player) const {
  if (player) {
    const Footprint usual = players_.Over(Footprint());
    const auto own = jobs_.find(job);
    return own != jobs_.end() ? own->second.Over(usual) : usual;
  }
  Footprint print;
  if (const auto monster = monsters_.find(job); monster != monsters_.end()) {
    print = monster->second.print;
    if (const auto alike = sprites_.find(monster->second.sprite); alike != sprites_.end()) {
      print = alike->second.Over(print);
    }
  } else {
    // UN PNJ : sa classe dans `jobs` l'emporte sur la ligne commune.
    print = npcs_.Over(print);
    if (const auto own = jobs_.find(job); own != jobs_.end()) {
      print = own->second.Over(print);
    }
  }
  const auto own = overrides_.find(job);
  return own != overrides_.end() ? own->second.Over(print) : print;
}

}  // namespace ro::vfs
