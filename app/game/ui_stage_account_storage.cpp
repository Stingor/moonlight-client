// L'ALBUM DE CARTES ET L'ARMURERIE, dans la trame de l'interface : deux
// rangements du compte que le sac remplit. À part de `ui_stage.cpp`, qui n'a
// plus la place de les porter.

#include "ro/ui/armory_window.h"
#include "ro/ui/card_album_window.h"

#include "game/ui_answers.h"
#include "game/ui_stage.h"
#include "game/ui_windows.h"

namespace moonclient {

void UiStage::DrawAccountStorageWindows(Windows& windows, Answers& answers) {
  // APRÈS LES CONTENANTS : c'est le sac qui les remplit, et ils se consultent
  // ensemble.
  if (windows.card_album_view != nullptr) {
    *answers.card_album =
        ro::ui::DrawCardAlbumWindow(windows.card_album, *windows.card_album_view, skin_);
  }
  // ⚠ L'ARMURERIE SE DESSINE FERMÉE COMPRISE : c'est l'image où elle se voit
  // fermée qui rend le verrou au serveur.
  if (windows.armory_view != nullptr) {
    *answers.armory = ro::ui::DrawArmoryWindow(windows.armory, *windows.armory_view, skin_);
  }
}

void UiStage::RegisterAccountStorageEscapes(Windows& windows) {
  // L'un et l'autre EN SONT : leur interrupteur est au joueur, et la fenêtre
  // rend elle-même le verrou au serveur quand elle se voit fermée.
  escape_.Register(ro::ui::kCardAlbumWindowId, &windows.card_album->open);
  escape_.Register(ro::ui::kArmoryWindowId, &windows.armory->open);
}

}  // namespace moonclient
