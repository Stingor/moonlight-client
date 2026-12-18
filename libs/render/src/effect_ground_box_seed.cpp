#include "ro/render/effect_ground_box_seed.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "ro/core/sorted_table.h"
#include "ro/render/effect_ground_box.h"
#include "ro/render/effect_node_pool.h"
#include "ro/render/effect_pooled_node_shape.h"
#include "ro/render/effect_track.h"

#include "effect_draw_below.h"

namespace ro::render {

namespace {

// L'ALPHA d'une recette, pris de la part que le joueur en garde. Un mur qui
// garde une part, même infime, reste visible.
std::int16_t SharedAlpha(std::int16_t alpha, float wall_share) {
  if (alpha <= 0) {
    return alpha;
  }
  const float kept = static_cast<float>(alpha) * std::clamp(wall_share, 0.0F, 1.0F);
  if (kept <= 0.0F) {
    return 0;
  }
  return static_cast<std::int16_t>(std::max(1L, std::lround(kept)));
}

// CE QUE LE BÂTISSEUR POSE pour un octet, réglages du client à leur défaut.
EffectGroundBoxRecipe ClientRecipeOf(std::uint8_t style_byte) {
  EffectGroundBoxRecipe recipe;
  // ⚠ LA TAILLE EST LA SEULE CHOSE QUE TOUT OCTET REÇOIT : le bâtisseur la pose
  // dans chacune de ses branches, y compris celle qui ne pose rien d'autre.
  recipe.half_side =
      style_byte == kGroundBoxPlainByte ? kGroundBoxWideHalfSide : kGroundBoxNarrowHalfSide;
  switch (style_byte) {
    case kGroundBoxPlainByte:
      recipe.lift_key = kGroundBoxTallLift;
      recipe.alpha = kGroundBoxDimAlpha;
      recipe.duration = kGroundBoxShortDuration;
      return recipe;
    case kGroundBoxPaleByte:
      recipe.lift_key = kGroundBoxMidLift;
      recipe.alpha = kGroundBoxBrightAlpha;
      recipe.duration = kGroundBoxMidDuration;
      return recipe;
    case kGroundBoxFullByte:
      recipe.lift_key = kGroundBoxFullLift;
      recipe.alpha = kGroundBoxDimAlpha;
      recipe.duration = kGroundBoxEndlessDuration;
      return recipe;
    case kGroundBoxMuteByte:
      // ⚠ CET OCTET NE POSE NI ALPHA NI DURÉE, et sa boîte naîtrait donc
      // invisible. Aucun site ne l'emploie ; lui prêter l'alpha d'un voisin
      // montrerait une figure que le client ne montre pas.
      recipe.lift_key = kGroundBoxMidLift;
      return recipe;
    case kGroundBoxPulsingByte:
      recipe.lift_key = kGroundBoxMidLift;
      recipe.alpha = kGroundBoxBrightAlpha;
      recipe.duration = kGroundBoxMidDuration;
      recipe.draws_blue = true;
      return recipe;
    default:
      // Le cas par défaut du bâtisseur ne pose QUE la taille.
      return recipe;
  }
}

}  // namespace

EffectGroundBoxRecipe EffectGroundBoxRecipeOf(std::uint8_t style_byte,
                                              const EffectGroundBoxLook& look) {
  EffectGroundBoxRecipe recipe = ClientRecipeOf(style_byte);
  if (style_byte == kGroundBoxPlainByte && look.minimal_effects) {
    recipe.lift_key = kGroundBoxReducedLift;
  }
  recipe.alpha = SharedAlpha(recipe.alpha, look.wall_share);
  return recipe;
}

std::span<const EffectGroundBoxPattern> EffectGroundBoxPatternsFor(std::uint32_t effect_id) {
  return core::RowsWithKey(EffectGroundBoxPatternTable(), effect_id,
                           &EffectGroundBoxPattern::effect_id);
}

std::array<EffectTrack, kEffectTracksPerNode> SeedEffectGroundBoxTracks(
    const EffectGroundBoxPattern& pattern, std::uint32_t& generator,
    const EffectGroundBoxLook& look) {
  const EffectGroundBoxRecipe recipe = EffectGroundBoxRecipeOf(pattern.style_byte, look);
  std::array<EffectTrack, kEffectTracksPerNode> tracks;
  EffectTrack& track = tracks.front();
  track.active = true;
  track.ticks = 0;
  // ⚠ L'ANGLE DE DÉPART EST TIRÉ AU SORT, et c'est le seul tirage que tous les
  // octets font : deux boîtes posées ensemble ne respirent pas en phase.
  track.degrees = static_cast<std::int16_t>(DrawBelow(generator, kEffectTrackFullTurnDegrees));
  track.azimuth_degrees = 0;
  track.alpha = recipe.alpha;
  track.style = recipe.duration;
  track.lift_key = recipe.lift_key;
  track.value[kGroundBoxSlotOfHalfX] = recipe.half_side;
  track.value[kGroundBoxSlotOfHalfZ] = recipe.half_side;
  // ⚠ LA HAUTEUR NAÎT NULLE : c'est le mouvement qui déplie la boîte.
  track.value[kGroundBoxSlotOfHeight] = 0.0F;
  track.value[kGroundBoxSlotOfVariant] = static_cast<float>(pattern.style_byte);
  if (recipe.draws_blue) {
    track.value[kGroundBoxSlotOfBlueFloor] =
        static_cast<float>(DrawBelow(generator, kGroundBoxBlueFloorSpread));
  }
  track.value[kGroundBoxSlotOfBlueWave] = 0.0F;
  track.value[kGroundBoxSlotOfBlueFalling] = 0.0F;
  return tracks;
}

PooledEffectNode SowEffectGroundBoxNode(const EffectGroundBoxPattern& pattern, glm::vec3 anchor,
                                        std::int32_t effect_life_ticks, std::uint32_t& generator,
                                        const EffectGroundBoxLook& look) {
  PooledEffectNode pooled = PooledNodeAt(PooledNodeShape::kGroundBox, anchor);
  pooled.node.life_ticks = effect_life_ticks;
  pooled.resource_paths = {std::string(pattern.texture)};
  pooled.tracks = SeedEffectGroundBoxTracks(pattern, generator, look);
  return pooled;
}

}  // namespace ro::render
