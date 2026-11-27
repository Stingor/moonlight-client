// L'INSTANCE, dans la boucle de la partie : son étage avance, et ses avis
// s'écrivent dans la conversation.

#include <ctime>
#include <string>
#include <utility>

#include "game/game.h"
#include "game/game_settings.h"
#include "game/memorial_stage.h"
#include "options/confirmation_options.h"

namespace moonclient {

void Game::AdvanceMemorialDungeon(std::uint32_t now_ms) {
  // 🔴 LIAISON FERMÉE COMPRISE : la fenêtre se dessine encore, et sa demande
  // de destruction ne part pas.
  const auto now_unix_s = static_cast<std::int64_t>(std::time(nullptr));
  // LA CASE NE S'ÉCRIT QU'AVEC LA DESTRUCTION QU'ELLE ACCOMPAGNE : `Advance`
  // consomme la réponse, on la lit avant.
  if (windows_.memorial->answer.stop_confirming) {
    settings_->SetRowSwitch(ConfirmationRowId(ConfirmationRow::kMemorialDestroy), false,
                            OptionsTargets(), now_ms);
  }
  pieces_.memorial->Advance(windows_.memorial, link_, link_.is_open(), now_unix_s);
  windows_.memorial->view.destroy_confirmed =
      settings_->options().pages().confirmations->memorial_destroy_asked();
  for (std::string& notice : pieces_.memorial->TakeNotices()) {
    world_.RecordChat(ro::sim::ChatKind::kServer, 0, std::move(notice), now_ms);
  }
}

}  // namespace moonclient
