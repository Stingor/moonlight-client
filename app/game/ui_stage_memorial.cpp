// LA FENÊTRE D'INSTANCE, dans la trame de l'interface. À part de
// `ui_stage.cpp`, qui n'a plus la place de la porter.

#include "game/memorial_stage.h"
#include "game/ui_stage.h"
#include "game/ui_windows.h"

namespace moonclient {

void UiStage::DrawMemorialWindows(MemorialWindows& memorial) {
  memorial.answer = ro::ui::DrawMemorialDungeonWindow(memorial.window, memorial.view, skin_);
}

void UiStage::RegisterMemorialEscapes(MemorialWindows& memorial) {
  escape_.Register(ro::ui::kMemorialDungeonWindowId, &memorial.window.open);
}

}  // namespace moonclient
