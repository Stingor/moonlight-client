#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "ro/render/hat_effect_anchor.h"

namespace ro::render {

// LES EFFETS QU'UN ÉTAT DE COSTUME FAIT PORTER : Moon and Stars, Twilight,
// Decoration of Music… Équiper l'objet pose un état ; tant qu'il tient, un `.str`
// joue sur son porteur, attaché à lui comme l'aura d'un chapeau, et s'éteint
// avec l'état.
//
// 🔴 CES EFFETS ET CEUX DES CHAPEAUX FORMENT UN SEUL ENSEMBLE PAR PORTEUR. Quand
// l'un d'eux y entre, TOUS s'éteignent puis renaissent : ils repartent de leur
// première image ensemble. Quand l'un en sort, il s'éteint seul.
//
// ⚠ L'ANCRE EST CELLE D'UN `.str` DE CHAPEAU, sans fiche : la base du métier,
// une hauteur et un décalage à droite propres à chaque identifiant, et le
// décalage que le chemin du fichier donne d'office l'emporte sur celui de
// l'identifiant. Voir `hat_effect_anchor.h`.
struct StackedEffect {
  // L'état, numéroté comme les EFST du serveur.
  std::uint16_t status_id = 0;
  // L'effet qu'il fait porter, et le fichier que la table des effets lui donne.
  std::uint32_t effect_id = 0;
  // Le décalage à droite propre à l'identifiant, en unités d'ancre.
  float right_units = 0.0F;
  // La hauteur ajoutée à la base, en unités d'ancre.
  std::int32_t height_units = 0;
};

// Les quatorze états, triés par numéro.
[[nodiscard]] std::span<const StackedEffect> StackedEffectTable();

// L'effet que cet état fait porter, ou rien.
[[nodiscard]] std::optional<StackedEffect> StackedEffectFor(std::uint16_t status_id);

// La recette d'ancre du `.str` qu'il joue : le décalage du chemin du fichier
// s'il en donne un, celui de l'identifiant sinon.
[[nodiscard]] HatAnchorRecipe StackedStrAnchorRecipe(const StackedEffect& stacked,
                                                     std::string_view file);

}  // namespace ro::render
