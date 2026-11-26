#pragma once

// LA PAGE D'UN PNJ EN TEXTE COPIABLE, pour le staff.
//
// En-tête PRIVÉ de `libs/ui/src`. Ctrl enfoncé sur le texte, la page peinte
// mot à mot cède la place à un champ en lecture seule : on y sélectionne à la
// souris, et Ctrl+C copie. Le champ reste tant qu'il a le clavier — Ctrl
// relâché, la sélection ne disparaît pas sous la souris —, et un clic ailleurs
// rend la page peinte.

#include "ro/ui/npc_dialog_window.h"

namespace ro::ui {

// Pose le champ si la page doit l'être, et dit si elle l'a été : le dessin
// ordinaire n'a alors pas lieu. `content_height` est la hauteur de la page
// disposée, que le champ reprend pour garder l'ascenseur de la zone du texte.
[[nodiscard]] bool DrawCopyableDialog(NpcDialogWindowState& state, const NpcDialogView& view,
                                      const DialogVocabulary& words, float content_height);

}  // namespace ro::ui
