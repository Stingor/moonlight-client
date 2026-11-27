#pragma once

// LES OUTILS DU STAFF DANS LE DIALOGUE D'UN PNJ.
//
// En-tête PRIVÉ de `libs/ui/src`. Deux outils, montrés seulement quand la vue
// dit que le lecteur est du staff :
//
// - LA PAGE EN TEXTE COPIABLE. Ctrl enfoncé sur le texte, la page peinte mot à
//   mot cède la place à un champ en lecture seule : on y sélectionne à la
//   souris, et Ctrl+C copie. Le champ reste tant qu'il a le clavier — Ctrl
//   relâché, la sélection ne disparaît pas sous la souris —, et un clic ailleurs
//   rend la page peinte.
// - ALT+CLIC SUR UNE LIGNE : la source s'ouvre au `mes` qui l'a dite.
// - « OUVRIR LA SOURCE », dans la barre de titre, à côté du rapport de bug.

#include "ro/ui/npc_dialog_window.h"

namespace ro::ui {

// Le corps du dialogue pour le staff, à appeler dans la zone du texte avant de
// la peindre : le champ copiable s'il le faut — et la fonction dit alors vrai,
// le dessin ordinaire n'ayant pas lieu —, sinon le geste Alt+clic.
// `content_height` est la hauteur de la page disposée, que le champ reprend
// pour garder l'ascenseur de la zone du texte.
[[nodiscard]] bool DrawStaffDialogBody(NpcDialogWindowState& state, const NpcDialogView& view,
                                       const DialogVocabulary& words, float content_height,
                                       NpcDialogAnswer* answer);

// LES BOUTONS DE LA BARRE DE TITRE — rapport de bug, puis source —, à poser
// AVANT `BeginSkinnedWindow`, et à relire entre le `Begin` et le `End`.
void PoseDialogTitleActions(const NpcDialogWindowState& state, const NpcDialogView& view);
void ReadDialogTitleActions(const NpcDialogWindowState& state, const NpcDialogView& view,
                            NpcDialogAnswer& answer);

}  // namespace ro::ui
