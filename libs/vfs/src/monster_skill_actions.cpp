#include "ro/vfs/monster_skill_actions.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "ro/core/ascii.h"

#include "install_table.h"

namespace ro::vfs {
namespace {

// Les champs d'une entrée. Une clé que la table ne connaît pas est refusée : une
// faute de frappe y prendrait sinon le défaut sans rien dire.
constexpr const char* kActionKey = "action";
constexpr const char* kLoopTypeKey = "loop_type";
constexpr auto kKnownKeys = std::to_array<std::string_view>({kActionKey, kLoopTypeKey});

std::int32_t Int32Of(const YAML::Node& node) {
  return static_cast<std::int32_t>(Whole(node, std::numeric_limits<std::int32_t>::min(),
                                         std::numeric_limits<std::int32_t>::max()));
}

std::uint32_t SkillIdOf(const YAML::Node& node) {
  return static_cast<std::uint32_t>(Whole(node, 0, std::numeric_limits<std::uint32_t>::max()));
}

MonsterSkillAction GestureOf(const YAML::Node& record) {
  if (!record.IsMap()) {
    throw YAML::RepresentationException(record.Mark(), "une entrée qui n'est pas une table");
  }
  for (const auto& field : record) {
    const auto name = field.first.as<std::string>();
    if (std::ranges::find(kKnownKeys, name) == kKnownKeys.end()) {
      throw YAML::RepresentationException(field.first.Mark(), "un champ inconnu : " + name);
    }
  }
  MonsterSkillAction gesture;
  gesture.action = Int32Of(Required(record, kActionKey));
  if (const YAML::Node loop_type = record[kLoopTypeKey]) {
    gesture.loop_type = Int32Of(loop_type);
  }
  return gesture;
}

auto SortKey(std::string_view resource_name, std::uint32_t skill_id) {
  return std::tuple(resource_name, skill_id);
}

}  // namespace

core::Result<MonsterSkillActionTable> MonsterSkillActionTable::Parse(std::string_view yaml_text) {
  MonsterSkillActionTable parsed;
  auto read =
      VisitTableSection(yaml_text, kMonsterSkillActionsPath, "monsters", YAML::NodeType::Map,
                        [&parsed](const YAML::Node& monsters) {
                          for (const auto& monster : monsters) {
                            std::string resource_name = ArchivedText(monster.first);
                            // La recherche abaisse le nom qu'elle cherche, pas celui de la table :
                            // une espèce écrite avec une majuscule ne répondrait à personne.
                            if (core::AsciiLower(resource_name) != resource_name) {
                              throw YAML::RepresentationException(
                                  monster.first.Mark(), "une espèce qui n'est pas en minuscules");
                            }
                            if (!monster.second.IsMap() || monster.second.size() == 0) {
                              throw YAML::RepresentationException(
                                  monster.second.Mark(), "une espèce sans table de compétences");
                            }
                            for (const auto& skill : monster.second) {
                              parsed.entries_.push_back(Entry{resource_name, SkillIdOf(skill.first),
                                                              GestureOf(skill.second)});
                            }
                          }
                        });
  if (!read) {
    return std::unexpected(read.error());
  }
  if (parsed.entries_.empty()) {
    return std::unexpected(RefusedTable(kMonsterSkillActionsPath, "aucun geste de créature"));
  }
  std::ranges::sort(parsed.entries_, {}, [](const Entry& entry) {
    return SortKey(entry.resource_name, entry.skill_id);
  });
  const auto twin = std::ranges::adjacent_find(parsed.entries_, [](const Entry& a, const Entry& b) {
    return a.resource_name == b.resource_name && a.skill_id == b.skill_id;
  });
  if (twin != parsed.entries_.end()) {
    return std::unexpected(RefusedTable(
        kMonsterSkillActionsPath,
        "« " + twin->resource_name + "." + std::to_string(twin->skill_id) + " » en double"));
  }
  return parsed;
}

std::optional<MonsterSkillAction> MonsterSkillActionTable::Find(std::string_view resource_name,
                                                                std::uint32_t skill_id) const {
  const std::string key = core::AsciiLower(resource_name);
  const auto found = std::ranges::lower_bound(
      entries_, SortKey(key, skill_id), {},
      [](const Entry& entry) { return SortKey(entry.resource_name, entry.skill_id); });
  if (found == entries_.end() || found->resource_name != key || found->skill_id != skill_id) {
    return std::nullopt;
  }
  return found->gesture;
}

core::Result<MonsterSkillActionTable> ReadMonsterSkillActions(Vfs& vfs) {
  auto text = ReadOptionalTable(vfs, kMonsterSkillActionsPath);
  if (!text) {
    return std::unexpected(text.error());
  }
  if (!text->has_value()) {
    return std::unexpected(core::Error{core::ErrorCode::kNotFound,
                                       std::string(kMonsterSkillActionsPath) + " : absente"});
  }
  return MonsterSkillActionTable::Parse(**text);
}

}  // namespace ro::vfs
