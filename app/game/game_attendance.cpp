// LA PRÉSENCE, dans la boucle de la partie : son étage avance, et une
// récompense se décrit comme un butin.

#include <cstdint>

#include "ro/ui/chat_link.h"

#include "game/attendance_stage.h"
#include "game/game.h"
#include "game/trade_items.h"
#include "game/trade_stages.h"

namespace moonclient {

void Game::AdvanceAttendance(std::uint32_t now_ms) {
  const TradeItems& items = pieces_.trade->items();
  const AttendanceLooks looks{
      .name_of = [&items](std::uint32_t item_id) { return items.NameOf(item_id); },
      .icon_of = [&items](std::uint32_t item_id) { return items.IconOf(item_id); }};
  // 🔴 LIAISON FERMÉE COMPRISE : la fenêtre se dessine encore, et ses
  // demandes ne partent pas.
  pieces_.attendance->Advance(windows_.attendance, link_, link_.is_open(), looks, now_ms);
  if (const std::uint32_t described = pieces_.attendance->TakeDescribed(); described != 0) {
    FollowCatalogItem(ro::ui::ChatLinkAsk{.gesture = ro::ui::ChatLinkGesture::kDescribe,
                                          .kind = ro::ui::ChatLinkKind::kItem,
                                          .item_id = described},
                      now_ms);
  }
}

}  // namespace moonclient
