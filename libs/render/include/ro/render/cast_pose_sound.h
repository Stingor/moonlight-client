#pragma once

#include <cstdint>
#include <string_view>

namespace ro::render {

// LE SON QUE LA POSE D'INCANTATION FAIT ENTENDRE, ou vide.
//
// Trois chants seulement en ont un, joué quand le client résout la pose de
// l'incantation, quel que soit le chemin qui en montre l'effet : Moonlit
// Serenade, Poem of the Netherworld et Lerad's Dew. Il sonne au centre de la
// carte, comme le bruit d'Elemental Cure. Le chemin est relatif au dossier des
// sons du client, écrit comme dans l'archive.
[[nodiscard]] std::string_view CastPoseSound(std::uint32_t skill_id);

}  // namespace ro::render
