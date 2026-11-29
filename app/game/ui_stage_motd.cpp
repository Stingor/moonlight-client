// L'ENCART D'ACCUEIL, dans la trame de l'interface. À part de `ui_stage.cpp`,
// qui n'a plus la place de le porter.

#include "game/ui_stage.h"
#include "game/ui_windows.h"
#include "motd/motd_stage.h"

namespace moonclient {

void UiStage::DrawMotdWindows(MotdWindows& motd) {
  motd.answer = ro::ui::DrawMotdWindow(motd.window, motd.view, skin_, motd.now_ms);
}

}  // namespace moonclient
