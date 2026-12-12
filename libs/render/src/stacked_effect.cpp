#include "ro/render/stacked_effect.h"

#include <algorithm>
#include <array>

namespace ro::render {
namespace {

// Les états et leurs effets. Un décalage ou une hauteur nuls sont ceux que le
// client donne à l'identifiant, et non une absence de mesure.
constexpr std::array<StackedEffect, 14> kStackedEffects = {{
    {.status_id = 674, .effect_id = 1012},                                          // HAT_EFFECT
    {.status_id = 718, .effect_id = 1034},                                          // MOONSTAR
    {.status_id = 719, .effect_id = 1035, .right_units = 5.0F, .height_units = 5},  // STRANGELIGHTS
    {.status_id = 728, .effect_id = 1036, .right_units = 5.0F},                     // SUPER_STAR
    {.status_id = 779, .effect_id = 1079},                       // DECORATION_OF_MUSIC
    {.status_id = 822, .effect_id = 1083, .height_units = -8},   // FLOWERSMOKE
    {.status_id = 823, .effect_id = 1084, .height_units = -7},   // FSTONE
    {.status_id = 825, .effect_id = 1085, .height_units = -5},   // QSCARABA
    {.status_id = 826, .effect_id = 1086, .right_units = 8.0F},  // LJOSALFAR
    {.status_id = 849, .effect_id = 1087},                       // HAPPINESS_STAR
    {.status_id = 857, .effect_id = 1089, .height_units = -5},   // MAPLE_FALLS
    {.status_id = 863, .effect_id = 1092},                       // MERMAID_LONGING
    {.status_id = 864, .effect_id = 1091, .height_units = -5},   // MAGICAL_FEATHER
    {.status_id = 872, .effect_id = 1095, .height_units = -5},   // TIME_ACCESSORY
}};

}  // namespace

std::span<const StackedEffect> StackedEffectTable() { return kStackedEffects; }

std::optional<StackedEffect> StackedEffectFor(std::uint16_t status_id) {
  const auto found = std::ranges::find(kStackedEffects, status_id, &StackedEffect::status_id);
  if (found == kStackedEffects.end()) {
    return std::nullopt;
  }
  return *found;
}

HatAnchorRecipe StackedStrAnchorRecipe(const StackedEffect& stacked, std::string_view file) {
  HatAnchorRecipe recipe = HatConcreteStrAnchorRecipe(file);
  if (recipe.right_units == 0.0F) {
    recipe.right_units = stacked.right_units;
  }
  recipe.record_height = stacked.height_units;
  return recipe;
}

}  // namespace ro::render
