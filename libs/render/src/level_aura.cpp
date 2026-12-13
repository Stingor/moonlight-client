#include "ro/render/level_aura.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace ro::render {
namespace {

using Hue = std::array<std::uint8_t, 3>;

// LES TEINTES, peintes pleines. Le blanc sert aussi au noir et au gris : leur
// couleur vient de la teinture, et une particule blanche garde toute la force
// de son texel.
constexpr Hue kRed = {255, 0, 0};
constexpr Hue kUltramarine = {40, 0, 255};
constexpr Hue kCyan = {0, 255, 255};
constexpr Hue kLime = {120, 255, 0};
constexpr Hue kViolet = {150, 0, 255};
constexpr Hue kLilac = {200, 140, 255};
constexpr Hue kSunOrange = {255, 120, 0};
constexpr Hue kDeepPink = {255, 20, 147};
constexpr Hue kWhite = {255, 255, 255};
constexpr Hue kRoyalGuardBlue = {0, 60, 255};
constexpr Hue kSorcererLightBlue = {80, 180, 255};
constexpr Hue kRangerGreen = {0, 255, 60};
constexpr Hue kMinstrelPink = {255, 90, 200};
constexpr Hue kGuillotineSilver = {190, 200, 220};
constexpr Hue kMechanicGold = {255, 190, 0};
constexpr Hue kGeneticYellowGreen = {180, 255, 0};
constexpr Hue kStarEmperorBlue = {70, 110, 255};

constexpr LevelAuraFigure k99 = LevelAuraFigure::kLevel99;
constexpr LevelAuraFigure k160 = LevelAuraFigure::kLevel160;
constexpr LevelAuraShade kColored = LevelAuraShade::kColored;
constexpr LevelAuraShade kBlack = LevelAuraShade::kBlack;
constexpr LevelAuraShade kGray = LevelAuraShade::kGray;

// Par identifiant croissant : la recherche est dichotomique.
constexpr std::array<LevelAuraRecipe, 46> kRecipes = {{
    // Les couleurs nommées, niveau 99 puis niveau 160.
    {1164, k99, kRed, kColored},
    {1165, k99, kUltramarine, kColored},
    {1166, k99, kCyan, kColored},
    {1167, k99, kLime, kColored},
    {1168, k99, kViolet, kColored},
    {1169, k99, kLilac, kColored},
    {1170, k99, kSunOrange, kColored},
    {1171, k99, kDeepPink, kColored},
    {1172, k99, kWhite, kBlack},
    {1173, k99, kWhite, kColored},
    {1174, k160, kRed, kColored},
    {1175, k160, kUltramarine, kColored},
    {1176, k160, kCyan, kColored},
    {1177, k160, kLime, kColored},
    {1178, k160, kViolet, kColored},
    {1179, k160, kLilac, kColored},
    {1180, k160, kSunOrange, kColored},
    {1181, k160, kDeepPink, kColored},
    {1182, k160, kWhite, kBlack},
    {1183, k160, kWhite, kColored},
    // Les couleurs des métiers de troisième classe, niveau 99 : Rune Knight,
    // Royal Guard, Warlock, Sorcerer, Ranger, Minstrel, Archbishop,
    // Guillotine Cross, Shadow Chaser, Mechanic, Genetic.
    {1325, k99, kRed, kColored},
    {1326, k99, kRoyalGuardBlue, kColored},
    {1327, k99, kViolet, kColored},
    {1328, k99, kSorcererLightBlue, kColored},
    {1329, k99, kRangerGreen, kColored},
    {1330, k99, kMinstrelPink, kColored},
    {1331, k99, kWhite, kColored},
    {1332, k99, kGuillotineSilver, kColored},
    {1333, k99, kWhite, kBlack},
    {1334, k99, kMechanicGold, kColored},
    {1335, k99, kGeneticYellowGreen, kColored},
    // Les mêmes, niveau 160.
    {1336, k160, kRed, kColored},
    {1337, k160, kRoyalGuardBlue, kColored},
    {1338, k160, kViolet, kColored},
    {1339, k160, kSorcererLightBlue, kColored},
    {1340, k160, kRangerGreen, kColored},
    {1341, k160, kMinstrelPink, kColored},
    {1342, k160, kWhite, kColored},
    {1343, k160, kGuillotineSilver, kColored},
    {1344, k160, kWhite, kBlack},
    {1345, k160, kMechanicGold, kColored},
    {1346, k160, kGeneticYellowGreen, kColored},
    // Star Emperor et Soul Reaper, niveau 99 puis 160 pour chacun.
    {2281, k99, kStarEmperorBlue, kColored},
    {2282, k160, kStarEmperorBlue, kColored},
    {2283, k99, kWhite, kGray},
    {2284, k160, kWhite, kGray},
}};

static_assert(std::ranges::is_sorted(kRecipes, {}, &LevelAuraRecipe::effect_id),
              "la recherche des auras est dichotomique");

}  // namespace

const LevelAuraRecipe* LevelAuraRecipeFor(std::uint32_t effect_id) {
  const auto found = std::ranges::lower_bound(kRecipes, effect_id, {}, &LevelAuraRecipe::effect_id);
  return found != kRecipes.end() && found->effect_id == effect_id ? &*found : nullptr;
}

std::span<const LevelAuraRecipe> LevelAuraRecipes() { return kRecipes; }

}  // namespace ro::render
