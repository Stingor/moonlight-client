#pragma once

#include <cstdint>
#include <string>

namespace moonclient {

// LES COUPS QUE VISE UN DRAPEAU `BF_*` du serveur, le troisième argument d'un
// `bonus3 bAddEle|bSubEle|bSubRace,cible,n,drapeau` : « (physique) »,
// « (magique, mêlée) », ou rien quand il les vise tous.
//
// Une famille laissée vide — nature, portée, genre de coup — vaut toute la
// famille, sauf la nature, que le serveur pose alors à « physique ».
[[nodiscard]] std::string AttackScopeText(std::int32_t attack_flag);

}  // namespace moonclient
