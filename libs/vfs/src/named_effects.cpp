#include "ro/vfs/named_effects.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

#include "ro/core/ascii.h"

#include "install_table.h"

namespace ro::vfs {
namespace {

// Les champs d'une fiche. Une clé que la table ne connaît pas est refusée : une
// faute de frappe y prendrait sinon le défaut sans rien dire.
constexpr const char* kFileKey = "file";
constexpr const char* kSoundKey = "sound";
constexpr const char* kOffsetXKey = "offset_x";
constexpr const char* kOffsetYKey = "offset_y";
constexpr const char* kStartDelayKey = "start_delay_ms";
constexpr const char* kQuakeDelayKey = "quake_delay_ticks";
constexpr const char* kInfiniteKey = "infinite";
constexpr const char* kFloorKey = "floor";
constexpr const char* kAboveUiKey = "above_ui";
constexpr const char* kSoundLoopKey = "sound_loop";
constexpr const char* kToGroundKey = "to_ground";
constexpr auto kKnownKeys = std::to_array<std::string_view>({
    kFileKey,
    kSoundKey,
    kOffsetXKey,
    kOffsetYKey,
    kStartDelayKey,
    kQuakeDelayKey,
    kInfiniteKey,
    kFloorKey,
    kAboveUiKey,
    kSoundLoopKey,
    kToGroundKey,
});

std::int32_t Int32Of(const YAML::Node& node) {
  return static_cast<std::int32_t>(Whole(node, std::numeric_limits<std::int32_t>::min(),
                                         std::numeric_limits<std::int32_t>::max()));
}

NamedEffect EntryOf(const YAML::Node& key, const YAML::Node& record) {
  if (!record.IsMap()) {
    throw YAML::RepresentationException(record.Mark(), "une fiche qui n'est pas une table");
  }
  NamedEffect entry;
  entry.name = core::AsciiLower(ArchivedText(key));
  for (const auto& field : record) {
    const auto name = field.first.as<std::string>();
    if (std::ranges::find(kKnownKeys, name) == kKnownKeys.end()) {
      throw YAML::RepresentationException(field.first.Mark(), "un champ inconnu : " + name);
    }
  }
  if (const YAML::Node file = record[kFileKey]) {
    entry.file = ArchivedText(file);
  }
  if (const YAML::Node sound = record[kSoundKey]) {
    entry.sound = ArchivedText(sound);
  }
  // Le client rétrécit lui-même ces deux doubles en flottants avant de les
  // écrire dans la position de l'effet.
  if (const YAML::Node offset = record[kOffsetXKey]) {
    entry.offset_x = static_cast<float>(offset.as<double>());
  }
  if (const YAML::Node offset = record[kOffsetYKey]) {
    entry.offset_y = static_cast<float>(offset.as<double>());
  }
  if (const YAML::Node delay = record[kStartDelayKey]) {
    entry.start_delay_ms = Int32Of(delay);
  }
  if (const YAML::Node delay = record[kQuakeDelayKey]) {
    entry.quake_delay_ticks = Int32Of(delay);
  }
  entry.is_infinite = record[kInfiniteKey].as<bool>(false);
  entry.is_floor = record[kFloorKey].as<bool>(false);
  entry.is_above_ui = record[kAboveUiKey].as<bool>(false);
  entry.is_sound_loop = record[kSoundLoopKey].as<bool>(false);
  entry.is_to_ground = record[kToGroundKey].as<bool>(false);
  return entry;
}

}  // namespace

core::Result<NamedEffectTable> NamedEffectTable::Parse(std::string_view yaml_text) {
  NamedEffectTable parsed;
  auto read = VisitTableSection(yaml_text, kNamedEffectTablePath, "effects", YAML::NodeType::Map,
                                [&parsed](const YAML::Node& effects) {
                                  for (const auto& pair : effects) {
                                    parsed.entries_.push_back(EntryOf(pair.first, pair.second));
                                  }
                                });
  if (!read) {
    return std::unexpected(read.error());
  }
  if (parsed.entries_.empty()) {
    return std::unexpected(RefusedTable(kNamedEffectTablePath, "aucun effet nommé"));
  }
  // STABLE : deux noms qui s'abaissent sur le même gardent leur ordre de la
  // table, et la recherche rend alors le premier — celui que le client garde,
  // son insertion ne remplaçant pas une clé déjà présente.
  std::ranges::stable_sort(parsed.entries_, {}, &NamedEffect::name);
  return parsed;
}

const NamedEffect* NamedEffectTable::Find(std::string_view name) const {
  const std::string key = core::AsciiLower(name);
  const auto found = std::ranges::lower_bound(entries_, key, {}, &NamedEffect::name);
  if (found == entries_.end() || found->name != key) {
    return nullptr;
  }
  return &*found;
}

core::Result<NamedEffectTable> ReadNamedEffects(Vfs& vfs) {
  auto text = ReadOptionalTable(vfs, kNamedEffectTablePath);
  if (!text) {
    return std::unexpected(text.error());
  }
  if (!text->has_value()) {
    return std::unexpected(
        core::Error{core::ErrorCode::kNotFound, std::string(kNamedEffectTablePath) + " : absente"});
  }
  return NamedEffectTable::Parse(**text);
}

}  // namespace ro::vfs
