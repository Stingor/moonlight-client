// LES GESTES SUR UN LIEU, d'où qu'il vienne : le `<NAVIL>` d'un lieu partagé,
// la carte d'une fiche, et le `<NAVI>` des textes du jeu recopié dans la
// conversation.

#include <cstdint>
#include <string>

#include <imgui.h>

#include "ro/formats/navi_tables.h"
#include "ro/ui/navigation_window.h"
#include "ro/ui/rich_text.h"

#include "character/staff_view.h"
#include "chat/chat_navi_place_link.h"
#include "chat/chat_place_link.h"
#include "chat/copied_place.h"
#include "game/game.h"
#include "game/navigation_windows.h"
#include "quest/quest_npc_node.h"

namespace moonclient {

void Game::FollowPlaceGesture(ro::ui::ChatLinkGesture gesture, const PlaceLink& place,
                              std::uint32_t now_ms) {
  if (gesture == ro::ui::ChatLinkGesture::kDescribe) {
    // Le trajet se lit sur la minimap et au sol, la destination reste écrite.
    navi_.GuideToPlace(place.map, place.x, place.y);
    world_.RecordChat(ro::sim::ChatKind::kServer, 0, PlaceDestinationLine(place), now_ms);
  } else if (gesture == ro::ui::ChatLinkGesture::kRepost) {
    PostChatLink(place);
  } else if (gesture == ro::ui::ChatLinkGesture::kCopyCode) {
    ImGui::SetClipboardText(place.map.c_str());
  } else if (gesture == ro::ui::ChatLinkGesture::kStaffWarp) {
    SendStaffWarp(place, Rights(), link_, world_);
  } else if (gesture == ro::ui::ChatLinkGesture::kStaffNaviTag) {
    // LE STAFF : la balise du lieu, sous le nom lisible de la carte.
    if (Rights().staff_tools) {
      const ro::vfs::MapDisplayNames* names =
          pieces_.map_display_names->has_value() ? &**pieces_.map_display_names : nullptr;
      ImGui::SetClipboardText(
          PlaceNaviTag(PlaceShownName(names, place.map), place.map, place.x, place.y).c_str());
    }
  } else if (gesture == ro::ui::ChatLinkGesture::kOpenInNavigation) {
    // 🔴 LA RECHERCHE PART SUR LE NOM INTERNE : le nom lisible porte une
    // ponctuation qui casse les morceaux de la recherche. Le guidage part
    // aussi, pour que la fenêtre montre l'itinéraire.
    ro::ui::OpenNavigationSearch(windows_.navigation->state, place.map, /*monsters_only=*/false);
    navi_.Search(place.map, /*only_map=*/{}, world_.map_name());
    navi_.GuideToPlace(place.map, place.x, place.y);
  } else if (gesture == ro::ui::ChatLinkGesture::kPlaceContents) {
    windows_.navigation->state.open = true;
    windows_.navigation->state.raise = true;
    if (const ro::formats::NaviData* data = navi_.data(); data != nullptr)
      navi_.navigation_view.ShowContents(*data, data->FindMap(place.map));
  }
}

void Game::FollowNaviPlaceGesture(ro::ui::ChatLinkGesture gesture, const NaviPlaceLink& link,
                                  std::uint32_t now_ms) {
  const ro::ui::RichPlace& place = link.place;
  const ro::vfs::MapDisplayNames* names =
      pieces_.map_display_names->has_value() ? &**pieces_.map_display_names : nullptr;
  if (gesture == ro::ui::ChatLinkGesture::kDescribe) {
    // CE QUE L'AUTEUR A ÉCRIT : le guidage, la fenêtre si la balise la demande.
    FollowPlaceLink(place, now_ms);
  } else if (gesture == ro::ui::ChatLinkGesture::kGoThere) {
    ro::ui::RichPlace guided = place;
    guided.open_window = false;
    FollowPlaceLink(guided, now_ms);
  } else if (gesture == ro::ui::ChatLinkGesture::kOpenInNavigation) {
    // ⚠ LA FENÊTRE S'OUVRE SUR CE QUE LE LIEN VISE — la fiche du PNJ ou du
    // monstre —, et le guidage part, pour qu'elle montre l'itinéraire.
    ro::ui::RichPlace shown = place;
    shown.open_window = true;
    FollowPlaceLink(shown, now_ms);
  } else if (gesture == ro::ui::ChatLinkGesture::kPlaceContents ||
             gesture == ro::ui::ChatLinkGesture::kStaffWarp) {
    if (!place.search) {
      FollowPlaceGesture(gesture, WarpPlaceOf(place), now_ms);
    }
  } else if (gesture == ro::ui::ChatLinkGesture::kCopyCode) {
    const bool aims_name = place.search || place.target == ro::ui::RichPlaceTarget::kNpc ||
                           place.target == ro::ui::RichPlaceTarget::kMonster;
    ImGui::SetClipboardText(aims_name ? NaviPlaceName(link).c_str() : place.map.c_str());
  } else if (gesture == ro::ui::ChatLinkGesture::kStaffNaviTag) {
    // LE STAFF : la balise telle qu'elle a voyagé.
    if (Rights().staff_tools) {
      ImGui::SetClipboardText(link.wire.c_str());
    }
  } else if (gesture == ro::ui::ChatLinkGesture::kRepost) {
    // 🔴 LE LIBELLÉ POSÉ EST CELUI QUE LE FIL RENDRA, composé chez nous comme le
    // lecteur le composera chez lui ; la balise part telle qu'elle a voyagé.
    static_cast<void>(PlaceInChatInput(PendingChatLink{.shown = NaviPlaceLinkLabel(link, names),
                                                       .wire = link.wire,
                                                       .kind = ro::ui::ChatLinkKind::kNaviPlace}));
  }
}

}  // namespace moonclient
