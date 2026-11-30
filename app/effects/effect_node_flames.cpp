#include "effects/effect_node_flames.h"

#include "ro/render/effect_node_blend.h"
#include "ro/render/effect_render_word.h"

namespace moonclient {

bool EffectNodeFlames::Take(const ro::render::PooledEffectNode& pooled, float weight) {
  if (pooled.shape != ro::render::PooledNodeShape::kSprite ||
      !ro::render::EffectIsDrawnAsFlame(pooled.sown_by_effect_id)) {
    return false;
  }
  // ENTRE DEUX TICS, la place et l'échelle glissent comme celles d'un sprite :
  // une flamme portée suit son porteur sans à-coup.
  burning_.push_back(ro::render::BurningFlame{
      .anchor = ro::render::EffectNodeDrawnPosition(pooled, weight),
      .scale = ro::render::EffectNodeDrawnBetweenTicks(pooled, weight).sprite_scale,
      .bearer_id = pooled.anchor_id,
      .fogged = ro::render::EffectLotIsFogged(pooled.node.render_word)});
  return true;
}

void EffectNodeFlames::Forget() {
  burning_.clear();
  lit_.Clear();
}

}  // namespace moonclient
