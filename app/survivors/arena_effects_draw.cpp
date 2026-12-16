// LA PEINTURE DES EFFETS DE L'ARÈNE : derrière les corps, devant eux, et la
// chauffe qui fait naître hors champ l'effet de chaque skill avant la partie.

#include <cstdint>
#include <span>
#include <utility>

#include "ro/render/effect_sound_table.h"

#include "effects/effect_actor_change.h"
#include "effects/effect_paint.h"
#include "survivors/arena_effects.h"
#include "survivors/survivors_looks.h"

namespace moonclient {

void ArenaEffects::DrawBehindBodies(const ro::render::Camera& camera, float aspect_ratio,
                                    const ro::render::SceneFog& fog,
                                    const ro::render::EffectLighting& lighting,
                                    ro::render::SpriteRenderer& sprites) {
  if (marks_.has_value() && !mark_quads_.empty()) {
    marks_->Draw(camera, mark_quads_, aspect_ratio, fog);
  }
  trap_models_.Draw(world_, camera, aspect_ratio, fog);
  if (!renderer_.has_value()) return;
  if (const std::span<const ro::render::DrawnEffect> behind = effects_.DrawnBehindActors();
      !behind.empty()) {
    renderer_->Draw(camera, behind, aspect_ratio);
  }
  PaintClassSpritesBehindActors(effects_, sprites, camera, aspect_ratio, fog, lighting);
}

void ArenaEffects::DrawUnderWater(const ro::render::Camera& camera, float aspect_ratio,
                                  const ro::render::SceneFog& fog,
                                  const ro::render::EffectLighting& lighting) {
  if (!renderer_.has_value()) return;
  renderer_->DrawUnderWater(camera, nodes_.WorldQuads(), aspect_ratio, fog, lighting);
}

ro::render::MirroredEffectsPaint ArenaEffects::MirrorInWater(
    ro::render::SpriteRenderer& sprites, const MirroredActors& actors,
    const ro::render::Camera& camera, float aspect_ratio, const ro::render::SceneFog& fog,
    const ro::render::EffectLighting& lighting) {
  if (!renderer_.has_value()) return {};
  return MirrorEffects(effects_, nodes_, *renderer_, sprites, actors, camera, aspect_ratio, fog,
                       lighting);
}

void ArenaEffects::DrawAfterBodies(ro::render::SpriteRenderer& sprites,
                                   const ro::render::Camera& camera, float aspect_ratio,
                                   float viewport_width, float viewport_height,
                                   const ro::render::SceneFog& fog,
                                   const ro::render::EffectLighting& lighting,
                                   std::uint32_t now_ms) {
  if (!renderer_.has_value() || stage_ == nullptr || !planner_.has_value()) return;
  effects_.SeeScene(camera, {});
  const std::span<const ro::render::DrawnEffect> played =
      effects_.Drawn(now_ms, *stage_, world_, *planner_);
  // La troupe bat à chaque image, qu'il y ait ou non de quoi peindre.
  static_cast<void>(nodes_.Drawn(now_ms, camera));
  const EffectPainters painters{.sprites = &sprites,
                                .effects = &*renderer_,
                                .ground_quads = ground_.has_value() ? &*ground_ : nullptr,
                                .stage = stage_,
                                .camera = &camera,
                                .aspect_ratio = aspect_ratio,
                                .viewport_width = viewport_width,
                                .viewport_height = viewport_height,
                                .fog = fog,
                                .lighting = lighting,
                                .submerged_apart = true};
  PaintEffectsUnderStr(effects_, nodes_, painters);
  PaintStrEffects(effects_, nodes_, played, painters);
  effects_.SowRequestedEffects(world_, *stage_, *planner_, now_ms);
  PaintEffectsLast(effects_, nodes_, painters);
  // ⚠ LA SECOUSSE ET LES EFFETS LANCÉS SE JETTENT : la caméra de l'arène ne
  // tremble que sur l'ordre du mode, et le bruit d'un lancer part du mode, au
  // lancer (`SkillSoundFilesOf`).
  static_cast<void>(effects_.TakeScreenQuake());
  static_cast<void>(effects_.TakeLaunchedEffects());
  // LES BRUITS QUE LES EFFETS FONT EN VIVANT, eux, sont gardés pour le mode,
  // qui les passe par son budget de voix : chaque boule semée de Soul Strike,
  // et ce que les effets nommés jouent. Ceux de l'image précédente que
  // personne n'a pris se perdent.
  heard_.clear();
  std::uint32_t draw = now_ms;
  for (const SownNamedSound& named : effects_.TakeSownNamedSounds()) {
    ro::render::EffectSoundEntry pattern;
    pattern.sound = named.sound;
    pattern.variants = named.variants;
    heard_.push_back(ro::render::EffectSoundFile(pattern, draw++));
  }
  for (ro::render::EffectNodeSound& sown : nodes_.TakeSounds()) {
    heard_.push_back(std::move(sown.sound));
  }
  SettleActorEffects(world_, effects_.TakeActorEffects());
}

void ArenaEffects::Warm(std::span<const std::uint16_t> skill_ids, glm::vec3 far_point,
                        ro::render::SpriteRenderer& sprites, const ro::render::Camera& camera,
                        float aspect_ratio, float viewport_width, float viewport_height,
                        std::uint32_t now_ms) {
  for (const std::uint16_t skill_id : skill_ids) {
    const SkillLook* look = looks_.Find(skill_id);
    if (look == nullptr) continue;
    static_cast<void>(effects_.PlayById(look->effect_id, far_point, now_ms));
    static_cast<void>(effects_.PlayById(look->hit_effect_id, far_point, now_ms));
  }
  DrawAfterBodies(sprites, camera, aspect_ratio, viewport_width, viewport_height,
                  ro::render::SceneFog(), ro::render::EffectLighting(), now_ms);
  // RIEN NE SURVIT À LA CHAUFFE : la partie commence sans effet vivant.
  Restart();
}

}  // namespace moonclient
