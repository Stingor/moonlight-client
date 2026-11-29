// CE QUE LE SERVEUR DIT AU JOUEUR HORS DE LA CONVERSATION, dans la boucle de
// la partie : l'encart d'accueil, dont le bouton d'une nouveauté tape sa ligne
// dans la conversation, et les pastilles des événements en cours.

#include <cstdint>
#include <optional>
#include <string>

#include "chat/chat_view.h"
#include "game/game.h"
#include "game/trade_items.h"
#include "game/trade_stages.h"
#include "game/ui_windows.h"
#include "motd/motd_stage.h"
#include "world/server_events_stage.h"

namespace moonclient {

void Game::AdvanceServerNotices(std::uint32_t now_ms) {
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
  // 🔴 LES PASTILLES SE COMPOSENT À CHAQUE IMAGE : leur compte à rebours tourne
  // sur l'horloge du client, entre deux paroles du serveur.
  pieces_.server_events->Compose(
      windows_.server_events,
      pieces_.map_display_names->has_value() ? &**pieces_.map_display_names : nullptr, now_ms);
}

}  // namespace moonclient
