#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace ro::render {

// LES AURAS DE COSTUME « NIVEAU 99 » ET « NIVEAU 160 » : quarante-six
// identifiants d'effet, une couleur nommée ou celle d'un métier, que les
// costumes d'aura désignent par leur fiche de chapeau. Le client d'origine ne
// leur attache aucun dessin ; nous leur donnons les figures des auras de
// niveau maximal, teintes. Voir `docs/auras-de-costume.md`.

// LA FIGURE que l'aura reprend.
enum class LevelAuraFigure : std::uint8_t {
  // Trois bandes d'anneau inclinées qui tournent, deux halos qui pulsent
  // sous les pieds.
  kLevel99,
  // Huit anneaux de bulles qui montent, quatre ondes au sol, et huit ondes
  // debout qui s'élargissent autour du porteur.
  kLevel160,
};

// LA PART DE SON DIAMÈTRE que la figure 160 garde, sa hauteur inchangée.
inline constexpr float kLevelAura160Spread = 0.7F;

// LA NUANCE DE L'AURA : sa couleur pleine, ou le noir et le gris, qui
// assombrissent le fond. Toutes se peignent en alpha (voir `EffectDye::darken`).
enum class LevelAuraShade : std::uint8_t {
  kColored,
  kBlack,
  kGray,
};

struct LevelAuraRecipe {
  std::uint32_t effect_id = 0;
  LevelAuraFigure figure = LevelAuraFigure::kLevel99;
  // La couleur de chaque particule, de zéro à 255 par composante.
  std::array<std::uint8_t, 3> hue = {255, 255, 255};
  LevelAuraShade shade = LevelAuraShade::kColored;
};

// La recette d'un identifiant, ou rien.
[[nodiscard]] const LevelAuraRecipe* LevelAuraRecipeFor(std::uint32_t effect_id);

// Toutes les recettes, par identifiant croissant.
[[nodiscard]] std::span<const LevelAuraRecipe> LevelAuraRecipes();

}  // namespace ro::render
