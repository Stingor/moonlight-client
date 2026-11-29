// CE QUE LE SERVEUR DIT AU JOUEUR HORS DE LA CONVERSATION, dans la trame de
// l'interface : l'encart d'accueil et les pastilles des événements en cours. À
// part de `ui_stage.cpp`, qui n'a plus la place de les porter.

#include "ro/ui/server_event_badges.h"

#include "game/ui_stage.h"
#include "game/ui_windows.h"
#include "motd/motd_stage.h"
#include "world/server_events_stage.h"

namespace moonclient {

void UiStage::DrawServerNotices(Windows& windows) {
  // LES PASTILLES D'ABORD : l'encart, qui s'efface, passe devant elles.
  ro::ui::DrawServerEventBadges(windows.server_events->badges, skin_);
  MotdWindows& motd = windows.motd;
  motd.answer = ro::ui::DrawMotdWindow(motd.window, motd.view, skin_, motd.now_ms);
}

}  // namespace moonclient
