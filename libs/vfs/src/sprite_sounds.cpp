#include "ro/vfs/sprite_sounds.h"

#include <algorithm>
#include <utility>

#include "ro/core/ascii.h"

#include "install_table.h"

namespace ro::vfs {

std::string_view SpriteSounds::Find(std::string_view sprite, SpriteGesture gesture) const {
  const auto found = sprites_.find(core::AsciiLower(sprite));
  if (found == sprites_.end()) {
    return {};
  }
  return found->second[static_cast<std::size_t>(gesture)];
}

core::Result<SpriteSounds> ParseSpriteSounds(std::string_view yaml_text) {
  constexpr std::string_view kWaveExtension = ".wav";
  std::map<std::string, SpriteSounds::Gestures, std::less<>> sprites;
  auto read = VisitTableSection(
      yaml_text, kSpriteSoundsPath, "sprites", YAML::NodeType::Map,
      [&sprites](const YAML::Node& entries) {
        for (const auto& pair : entries) {
          SpriteSounds::Gestures gestures;
          if (!pair.second.IsMap()) {
            throw YAML::RepresentationException(pair.second.Mark(), "des gestes attendus");
          }
          for (const auto& gesture : pair.second) {
            const std::string name = gesture.first.as<std::string>();
            const auto known = std::ranges::find(kSpriteGestureNames, name);
            if (known == kSpriteGestureNames.end()) {
              throw YAML::RepresentationException(gesture.first.Mark(), "geste inconnu : " + name);
            }
            std::string sound = ArchivedText(gesture.second);
            if (!core::AsciiLower(sound).ends_with(kWaveExtension)) {
              throw YAML::RepresentationException(gesture.second.Mark(),
                                                  "un son doit finir par .wav");
            }
            gestures[static_cast<std::size_t>(known - kSpriteGestureNames.begin())] =
                std::move(sound);
          }
          sprites.insert_or_assign(core::AsciiLower(ArchivedText(pair.first)), std::move(gestures));
        }
      });
  if (!read) {
    return std::unexpected(read.error());
  }
  return SpriteSounds(std::move(sprites));
}

core::Result<SpriteSounds> ReadSpriteSounds(Vfs& vfs) {
  auto text = ReadOptionalTable(vfs, kSpriteSoundsPath);
  if (!text) {
    return std::unexpected(text.error());
  }
  if (!text->has_value()) {
    return SpriteSounds();
  }
  return ParseSpriteSounds(**text);
}

}  // namespace ro::vfs
