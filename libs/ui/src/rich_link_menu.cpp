// Le menu d'un lien de texte balisé. Voir l'en-tête.

#include "ro/ui/rich_link_menu.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include <imgui.h>

namespace ro::ui {

void ArmRichLinkMenu(const RichText& laid, int rank, RichLinkMenu& menu) {
  if (rank < 0 || rank >= static_cast<int>(laid.links.size())) {
    return;
  }
  const RichLink& link = laid.links[static_cast<std::size_t>(rank)];
  switch (link.kind) {
    case RichLinkKind::kItem:
    case RichLinkKind::kMonster: {
      const bool monster = link.kind == RichLinkKind::kMonster;
      const std::optional<std::uint32_t> id =
          monster ? ReadRichMonster(link.payload) : ReadRichItem(link.payload);
      if (id.has_value() && *id != 0) {
        menu.thing = ItemLinkMenu{.armed = true,
                                  .kind = monster ? ChatLinkKind::kMonster : ChatLinkKind::kItem,
                                  .item_id = *id,
                                  .label = RichLinkText(laid, rank)};
      }
      break;
    }
    case RichLinkKind::kPlace:
      if (std::optional<RichPlace> place = ReadRichPlace(link.payload);
          place.has_value() && !place->search) {
        menu.place_armed = true;
        menu.place = std::move(*place);
        menu.place_label = RichLinkText(laid, rank);
      }
      break;
    case RichLinkKind::kAddress:
      break;
  }
}

void DrawRichLinkMenu(const char* id, RichLinkMenu& menu, ItemLinkFacts link_facts, bool staff_warp,
                      RichLinkMenuAsk& asked) {
  ImGui::PushID(id);
  DrawItemLinkMenu("##lien_objet", menu.thing, asked.thing, link_facts);
  constexpr const char* kPlaceMenuId = "##lien_lieu";
  if (std::exchange(menu.place_armed, false)) {
    ImGui::OpenPopup(kPlaceMenuId);
  }
  const ChatLinkAsk chosen =
      DrawChatLinkMenu(kPlaceMenuId, ChatLinkKind::kPlace, 0, 0, menu.place_label, {}, nullptr,
                       nullptr, {}, nullptr, staff_warp);
  if (chosen.gesture != ChatLinkGesture::kNothing) {
    asked.place_gesture = chosen.gesture;
    asked.place = menu.place;
  }
  ImGui::PopID();
}

}  // namespace ro::ui
