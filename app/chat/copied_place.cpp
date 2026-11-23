#include "chat/copied_place.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>

namespace moonclient {
namespace {

constexpr std::string_view kNaviOpen = "<NAVI>";
constexpr std::string_view kDescriptionItemOpen = "<ITEM>";
constexpr char kItemNameOpen = '[';
constexpr char kItemNameClose = ']';
constexpr std::string_view kPayloadOpen = "<INFO>";
constexpr std::string_view kPayloadClose = "</INFO>";

// Le lieu d'un `<NAVI>` qui commence à `text[0]`, ou rien.
[[nodiscard]] std::optional<ro::ui::RichPlace> ReadNaviPlace(std::string_view text) {
  const std::size_t payload_at = text.find(kPayloadOpen);
  if (payload_at == std::string_view::npos) {
    return std::nullopt;
  }
  const std::size_t body_at = payload_at + kPayloadOpen.size();
  const std::size_t close = text.find(kPayloadClose, body_at);
  if (close == std::string_view::npos) {
    return std::nullopt;
  }
  std::optional<ro::ui::RichPlace> place =
      ro::ui::ReadRichPlace(text.substr(body_at, close - body_at));
  if (!place.has_value() || place->search || place->map.empty()) {
    return std::nullopt;
  }
  return place;
}

[[nodiscard]] bool AimsWholeMap(const ro::ui::RichPlace& place) {
  return place.target == ro::ui::RichPlaceTarget::kMap ||
         place.target == ro::ui::RichPlaceTarget::kMonster || (place.x == 0 && place.y == 0);
}

}  // namespace

std::optional<ro::ui::RichPlace> ReadCopiedPlace(std::string_view text) {
  const std::size_t navi = text.find(kNaviOpen);
  const std::size_t shared = FindPlaceLink(text, 0);
  if (navi != std::string_view::npos && (shared == std::string_view::npos || navi < shared)) {
    if (std::optional<ro::ui::RichPlace> place = ReadNaviPlace(text.substr(navi))) {
      return place;
    }
  }
  if (shared == std::string_view::npos) {
    return std::nullopt;
  }
  PlaceLink link;
  std::size_t after = 0;
  if (!ParsePlaceLink(text.substr(shared), &link, &after)) {
    return std::nullopt;
  }
  const bool whole_map = link.x == 0 && link.y == 0;
  return ro::ui::RichPlace{
      .map = std::move(link.map),
      .x = link.x,
      .y = link.y,
      .target = whole_map ? ro::ui::RichPlaceTarget::kMap : ro::ui::RichPlaceTarget::kCell,
      .open_window = false};
}

PlaceLink WarpPlaceOf(const ro::ui::RichPlace& place) {
  if (AimsWholeMap(place)) {
    return PlaceLink{.map = place.map};
  }
  return PlaceLink{.map = place.map, .x = place.x, .y = place.y};
}

std::optional<ro::vfs::ItemLink> ReadCopiedItem(std::string_view text) {
  const std::size_t full = ro::vfs::FindItemLink(text, 0);
  const std::size_t plain = text.find(kDescriptionItemOpen);
  if (plain != std::string_view::npos && (full == std::string_view::npos || plain < full)) {
    const std::string_view tail = text.substr(plain);
    const std::size_t payload_at = tail.find(kPayloadOpen);
    const std::size_t close = payload_at == std::string_view::npos
                                  ? std::string_view::npos
                                  : tail.find(kPayloadClose, payload_at + kPayloadOpen.size());
    if (close != std::string_view::npos) {
      const std::size_t body_at = payload_at + kPayloadOpen.size();
      if (const std::optional<std::uint32_t> item_id =
              ro::ui::ReadRichItem(tail.substr(body_at, close - body_at))) {
        return ro::vfs::ItemLink{.item_id = *item_id};
      }
    }
  }
  if (full == std::string_view::npos) {
    return std::nullopt;
  }
  ro::vfs::ItemLink link;
  std::size_t after = 0;
  if (!ro::vfs::ParseItemLink(text.substr(full), &link, &after)) {
    return std::nullopt;
  }
  return link;
}

std::string_view CopiedItemShownName(std::string_view text) {
  const std::size_t plain = text.find(kDescriptionItemOpen);
  if (plain == std::string_view::npos) {
    return {};
  }
  std::string_view tail = text.substr(plain + kDescriptionItemOpen.size());
  if (!tail.starts_with(kItemNameOpen)) {
    return {};
  }
  tail.remove_prefix(1);
  const std::size_t close = tail.find(kItemNameClose);
  return close == std::string_view::npos ? std::string_view() : tail.substr(0, close);
}

std::optional<MonsterLink> ReadCopiedMonster(std::string_view text) {
  const std::size_t at = FindMonsterLink(text, 0);
  if (at == std::string_view::npos) {
    return std::nullopt;
  }
  MonsterLink link;
  std::size_t after = 0;
  if (!ParseMonsterLink(text.substr(at), &link, &after)) {
    return std::nullopt;
  }
  return link;
}

std::string CopiedPlaceLabel(const ro::ui::RichPlace& place) {
  if (AimsWholeMap(place)) {
    return place.map;
  }
  return std::format("{} {},{}", place.map, place.x, place.y);
}

}  // namespace moonclient
