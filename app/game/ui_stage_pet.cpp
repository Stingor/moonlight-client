// LES FENÊTRES DU FAMILIER, dans la trame de l'interface : la fiche, la liste
// d'éclosion que le serveur ouvre, et la machine à sous de la capture. À part de
// `ui_stage.cpp`, qui n'a plus la place de les porter.

#include "ro/ui/pet_hatch_window.h"
#include "ro/ui/pet_taming_window.h"
#include "ro/ui/pet_window.h"

#include "game/ui_answers.h"
#include "game/ui_stage.h"
#include "game/ui_windows.h"

namespace moonclient {

void UiStage::DrawPetWindows(Windows& windows, Answers& answers) {
  *answers.pet = ro::ui::DrawPetWindow(windows.pet, windows.pet_view, skin_);
  *answers.pet_hatch = ro::ui::DrawPetHatchWindow(windows.pet_hatch, windows.pet_hatch_view, skin_);
  // LA MACHINE À SOUS PAR-DESSUS : c'est elle qu'on clique.
  *answers.pet_taming = ro::ui::DrawPetTamingWindow(*windows.pet_taming_view);
}

}  // namespace moonclient
