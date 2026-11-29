// L'ENCART D'ACCUEIL, dans la boucle de la partie : son étage avance, et le
// bouton d'une nouveauté tape sa ligne dans la conversation.

#include <cstdint>
#include <optional>
#include <string>

#include "chat/chat_view.h"
#include "game/game.h"
#include "game/trade_items.h"
#include "game/trade_stages.h"
#include "game/ui_windows.h"
#include "motd/motd_stage.h"

namespace moonclient {

void Game::AdvanceMotd(std::uint32_t now_ms) {
  const TradeItems& items = pieces_.trade->items();
  const MotdLooks looks{
      .icon_of = [&items](std::uint32_t item_id) { return items.IconOf(item_id); }};
  pieces_.motd->Advance(windows_.motd, looks, now_ms);
  // ⚠ COMME UNE LIGNE TAPÉE : la commande suit le même chemin, et les mêmes
  // droits, que si le joueur l'avait écrite.
  if (std::optional<std::string> command = pieces_.motd->TakeCommand();
      command.has_value() && chat_dispatch_.has_value()) {
    SubmitChat(*chat_dispatch_, *command, now_ms);
  }
}

}  // namespace moonclient
