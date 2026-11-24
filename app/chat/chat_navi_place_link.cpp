#include "chat/chat_navi_place_link.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "chat/chat_navi_search_link.h"
#include "chat/chat_place_link.h"

namespace moonclient {
namespace {

// La famille de la recherche qui nomme ce que le lieu vise ; rien pour une
// case.
[[nodiscard]] std::optional<NaviSearchFamily> AimedFamily(const ro::ui::RichPlace& place) {
  switch (place.target) {
    case ro::ui::RichPlaceTarget::kNpc:
      return NaviSearchFamily::kNpc;
    case ro::ui::RichPlaceTarget::kMonster:
      return NaviSearchFamily::kMonster;
    case ro::ui::RichPlaceTarget::kMap:
      return NaviSearchFamily::kMap;
    case ro::ui::RichPlaceTarget::kCell:
      break;
  }
  return std::nullopt;
}

}  // namespace

std::size_t FindNaviPlaceLink(std::string_view text, std::size_t from) {
  return text.find(kNaviPlaceLinkOpen, from);
}

bool ParseNaviPlaceLink(std::string_view text, NaviPlaceLink* out, std::size_t* after) {
  if (after != nullptr) {
    *after = text.starts_with(kNaviPlaceLinkOpen) ? kNaviPlaceLinkOpen.size() : 0;
  }
  if (out == nullptr || !text.starts_with(kNaviPlaceLinkOpen)) {
    return false;
  }
  const std::size_t payload_at = text.find(kNaviPlacePayloadOpen, kNaviPlaceLinkOpen.size());
  const std::size_t close_at = text.find(kNaviPlaceLinkClose, kNaviPlaceLinkOpen.size());
  if (payload_at == std::string_view::npos || close_at == std::string_view::npos ||
      close_at < payload_at) {
    return false;
  }
  const std::size_t body_at = payload_at + kNaviPlacePayloadOpen.size();
  const std::size_t body_end = text.find(kNaviPlacePayloadClose, body_at);
  if (body_end == std::string_view::npos || body_end > close_at) {
    return false;
  }
  std::optional<ro::ui::RichPlace> place =
      ro::ui::ReadRichPlace(text.substr(body_at, body_end - body_at));
  if (!place.has_value() || place->map.empty()) {
    return false;
  }
  const std::size_t end = close_at + kNaviPlaceLinkClose.size();
  *out = NaviPlaceLink{.text = std::string(text.substr(kNaviPlaceLinkOpen.size(),
                                                       payload_at - kNaviPlaceLinkOpen.size())),
                       .place = std::move(*place),
                       .wire = std::string(text.substr(0, end))};
  if (after != nullptr) {
    *after = end;
  }
  return true;
}

std::string NaviPlaceName(const NaviPlaceLink& link) {
  return link.text.empty() ? link.place.map : link.text;
}

std::string NaviPlaceLinkLabel(const NaviPlaceLink& link, const ro::vfs::MapDisplayNames* names) {
  const ro::ui::RichPlace& place = link.place;
  if (place.search) {
    return "[" + NaviPlaceName(link) + "]";
  }
  if (const std::optional<NaviSearchFamily> family = AimedFamily(place)) {
    // ⚠ UNE CARTE SE NOMME PAR ELLE-MÊME, sans contexte : ce serait la redire.
    const bool map = *family == NaviSearchFamily::kMap;
    return NaviSearchLinkLabel(NaviSearchLink{.family = *family,
                                              .map = map ? std::string() : place.map,
                                              .term = map ? place.map : NaviPlaceName(link)},
                               names);
  }
  const std::string cell =
      PlaceLinkLabel(PlaceLink{.map = place.map, .x = place.x, .y = place.y}, names);
  if (link.text.empty() || cell.size() < 2) {
    return cell;
  }
  // « [Prontera 150,180] » devient « [Defaria (Prontera 150,180)] ».
  return "[" + link.text + " (" + cell.substr(1, cell.size() - 2) + ")]";
}

NaviSearchLink NaviPlaceSearchOf(const NaviPlaceLink& link) {
  NaviSearchFamily family = NaviSearchFamily::kNpc;
  if (link.place.search_shows == ro::ui::RichPlaceSearch::kMaps) {
    family = NaviSearchFamily::kMap;
  } else if (link.place.search_shows == ro::ui::RichPlaceSearch::kMonsters) {
    family = NaviSearchFamily::kMonster;
  }
  return NaviSearchLink{.family = family, .term = NaviPlaceName(link)};
}

ro::ui::NaviSearchMenuFacts NaviPlaceFactsOf(const NaviPlaceLink& link) {
  const ro::ui::RichPlace& place = link.place;
  return ro::ui::NaviSearchMenuFacts{
      .bounded = !place.search,
      .aims_sheet = !place.search && (place.target == ro::ui::RichPlaceTarget::kNpc ||
                                      place.target == ro::ui::RichPlaceTarget::kMonster),
      .search = place.search};
}

}  // namespace moonclient
