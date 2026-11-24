// L'HISTORIQUE DU PRESSE-PAPIERS, dans la trame de l'interface. À part de
// `ui_stage.cpp`, qui n'a plus la place de le porter.

#include <utility>

#include "ro/ui/clipboard_window.h"

#include "capture/clipboard_desk.h"
#include "game/ui_stage.h"
#include "game/ui_windows.h"

namespace moonclient {

void UiStage::DrawClipboardWindow(Windows& windows) {
  ClipboardRound& round = *windows.clipboard;
  round.ask = ro::ui::DrawClipboardWindow(round.view, round.state, skin_);
  // Échap qui annule une modification ne ferme pas la fenêtre par-dessus.
  if (std::exchange(round.state.escape_taken, false)) {
    escape_.Suppress();
  }
  // Épinglée, Échap ne la ferme plus.
  if (round.state.pinned) {
    escape_.SkipNext();
  }
  escape_.Register(ro::ui::kClipboardWindowId, &round.state.open);
}

}  // namespace moonclient
