#pragma once

#include <cstddef>
#include <string_view>

#include "ro/render/actor_sprite.h"
#include "ro/vfs/sprite_sounds.h"

namespace moonclient {

// Un geste de monstre couvre huit actions : une par direction.
inline constexpr std::size_t kActionsPerSpriteGesture = 8;

// LE SON DE SECOURS DE CETTE IMAGE, ou vide (voir `ro/vfs/sprite_sounds.h`).
//
// Il ne sonne qu'à la PREMIÈRE image d'une action, et seulement quand le
// `.act` ne déclare aucun son dans toute cette action : un monstre dont
// l'animation a déjà son bruit ne l'entend pas en double. Les joueurs n'en ont
// pas : `non_player` est faux pour eux.
[[nodiscard]] inline std::string_view SpriteFallbackSound(
    const ro::vfs::SpriteSounds& table, std::string_view resource_name, bool non_player,
    const ro::render::ComposedActor& composed) {
  if (!non_player || composed.action_sounded || composed.frame_index != 0 ||
      resource_name.empty()) {
    return {};
  }
  const std::size_t gesture = composed.action_index / kActionsPerSpriteGesture;
  if (gesture >= ro::vfs::kSpriteGestureCount) {
    return {};
  }
  return table.Find(resource_name, static_cast<ro::vfs::SpriteGesture>(gesture));
}

}  // namespace moonclient
