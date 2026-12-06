#pragma once

// LE NOM D'UN COSTUME SANS SON PRÉFIXE, là où l'écran dit déjà qu'on est dans
// les costumes : l'album de l'armurerie et la boutique.

#include <array>
#include <string_view>

namespace moonclient {

// Les formes que la table des objets emploie : « Costume Angel Veil » et
// « Costume: Walking Poring ». La plus longue d'abord, pour qu'aucun
// deux-points ne reste en tête.
inline constexpr std::array<std::string_view, 2> kCostumePrefixes = {"Costume: ", "Costume "};

// `name` sans son préfixe de costume ; tel quel s'il n'en a pas, ou s'il n'en
// resterait rien.
[[nodiscard]] constexpr std::string_view WithoutCostumePrefix(std::string_view name) noexcept {
  for (const std::string_view prefix : kCostumePrefixes) {
    if (name.size() > prefix.size() && name.starts_with(prefix)) {
      return name.substr(prefix.size());
    }
  }
  return name;
}

}  // namespace moonclient
