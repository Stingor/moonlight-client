#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>

#include "ro/core/error.h"
#include "ro/vfs/vfs.h"

namespace ro::vfs {

// LES SONS DE SECOURS DES SPRITES : `data\yaml_files\sprite_sounds.yml`.
//
// Des monstres ont leurs `.wav` dans l'installation, mais un `.act` qui ne les
// déclare pas : le Shinobi, Loli Ruri, Miyabi Ningyo… Ils restent muets dans le
// client d'origine. La table donne, par geste, le son qu'une action joue quand
// son `.act` n'en déclare aucun :
//
//     version: 1
//     sprites:
//       shinobi: {attack: shinobi_attack.wav, damage: shinobi_damage.wav, die: shinobi_die.wav}
//
// Le sprite est nommé comme sa ressource, en minuscules ; le son est relatif à
// `data\wav\`, comme dans un `.act`.
inline constexpr std::string_view kSpriteSoundsPath = "data\\yaml_files\\sprite_sounds.yml";

// LES GESTES D'UN SPRITE DE MONSTRE, dans l'ordre de ses groupes d'actions :
// huit directions par geste.
enum class SpriteGesture : std::uint8_t { kStand, kMove, kAttack, kDamage, kDie };
inline constexpr std::size_t kSpriteGestureCount = 5;

// Les noms des gestes dans la table, dans l'ordre de `SpriteGesture`.
inline constexpr std::array<std::string_view, kSpriteGestureCount> kSpriteGestureNames = {
    "stand", "move", "attack", "damage", "die"};

class SpriteSounds {
 public:
  using Gestures = std::array<std::string, kSpriteGestureCount>;

  SpriteSounds() = default;
  explicit SpriteSounds(std::map<std::string, Gestures, std::less<>> sprites)
      : sprites_(std::move(sprites)) {}

  // Le son de secours de ce geste, en octets CP949, ou vide. `sprite` se
  // compare sans tenir compte de la casse ASCII.
  [[nodiscard]] std::string_view Find(std::string_view sprite, SpriteGesture gesture) const;

  [[nodiscard]] std::size_t size() const noexcept { return sprites_.size(); }

 private:
  // Par nom de sprite en minuscules, octets CP949.
  std::map<std::string, Gestures, std::less<>> sprites_;
};

// Le texte de `sprite_sounds.yml`. Refuse un texte qui n'est pas du YAML, dont
// `version` n'est pas 1, sans table `sprites`, un geste inconnu ou un son qui
// ne finit pas par `.wav`.
[[nodiscard]] core::Result<SpriteSounds> ParseSpriteSounds(std::string_view yaml_text);

// La table de l'installation ; une table vide quand elle est absente : aucun
// sprite n'a alors de secours.
[[nodiscard]] core::Result<SpriteSounds> ReadSpriteSounds(Vfs& vfs);

}  // namespace ro::vfs
