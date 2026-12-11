// LE SON D'UNE IMAGE : celui que déclare le `.act`, sinon celui de la table des
// sons de secours (`ro/vfs/sprite_sounds.h`).

#include <string>
#include <string_view>
#include <utility>

#include "ro/core/log.h"
#include "ro/render/sprite_catalog.h"
#include "ro/sim/world.h"
#include "ro/vfs/sprite_sounds.h"

#include "world/actor_sounds.h"
#include "world/sprite_fallback_sound.h"

namespace moonclient {

ro::vfs::SpriteSounds ActorSounds::ReadFallbackSounds(ro::vfs::Vfs& vfs) {
  auto table = ro::vfs::ReadSpriteSounds(vfs);
  if (!table) {
    ro::core::LogWarning("sons de secours des sprites illisibles — {}",
                         ro::core::Describe(table.error()));
    return {};
  }
  return std::move(*table);
}

std::string_view ActorSounds::FrameSound(const SoundStage& scene, std::uint32_t id,
                                         const ro::render::ComposedActor& composed) const {
  if (!composed.sound.empty()) {
    return composed.sound;
  }
  if (scene.catalog == nullptr || scene.world == nullptr || fallback_sounds_.size() == 0) {
    return {};
  }
  const ro::sim::Actor* actor = scene.world->Find(id);
  if (actor == nullptr) {
    return {};
  }
  const bool non_player =
      actor->kind == ro::sim::ActorKind::kMonster || actor->kind == ro::sim::ActorKind::kNonPlayer;
  return SpriteFallbackSound(
      fallback_sounds_,
      non_player ? ro::render::NonPlayerResourceName(*scene.catalog, actor->look.job)
                 : std::string(),
      non_player, composed);
}

}  // namespace moonclient
