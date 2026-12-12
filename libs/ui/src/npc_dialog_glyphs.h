#pragma once

// LE TEXTE D'UN DIALOGUE DE PNJ, MESURÉ ET PEINT DANS SA POLICE.
//
// En-tête PRIVÉ de `libs/ui/src`. Un morceau ordinaire se dessine dans la police
// courante, celle que le joueur a choisie ; un morceau `symbol` — des
// caractères écrits par entité, `&#9733;` — dans la police des symboles. La
// mesure et le dessin passent par ici tous les deux : un mot mesuré dans une
// police et peint dans une autre déborde sur son voisin.

#include <string>
#include <string_view>

#include <imgui.h>

namespace ro::ui {

// La largeur d'un morceau, en pixels d'écran, à la taille courante : dans
// `symbol_font` quand c'en est une, sinon dans la police courante.
//
// ⚠ LA POLICE PASSE POUR LE PROPRIÉTAIRE, et c'est ce qui donne à cette mesure
// la forme d'une `RichMeasure` : la mise en page la reçoit telle quelle.
[[nodiscard]] float MeasureDialogPiece(std::string_view piece, void* symbol_font);

// LA COULEUR D'UN MORCEAU : `plain` quand le script n'en pose pas, sinon la
// sienne, gardée lisible sur le papier de la fenêtre en cours de dessin (voir
// `ScriptInkOn`).
[[nodiscard]] ImU32 DialogInk(ImU32 script_color, ImU32 plain);

// Peint un morceau, dans `symbol_font` quand elle n'est pas nulle.
void AddDialogPiece(ImDrawList* into, ImVec2 at, ImU32 color, const std::string& text, bool bold,
                    ImFont* symbol_font);

}  // namespace ro::ui
