// LES CHARGES DES LIENS DU TEXTE BALISÉ : un lieu, un objet, un monstre.
// Voir `ro/ui/rich_text.h`.

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include "ro/ui/rich_text.h"

namespace ro::ui {
namespace {

constexpr char kPlaceSeparator = ',';

// Les chiffres décimaux du champ de trajet : une permission chacun.
constexpr int kRouteTransportDigit = 100;
constexpr int kRouteScrollDigit = 10;

// La valeur d'un champ de la queue : les chiffres en tête, signe compris, et
// zéro quand il n'y en a pas — « 000 » vaut zéro, un champ vide aussi.
[[nodiscard]] int LenientField(std::string_view field) noexcept {
  int value = 0;
  if (std::from_chars(field.data(), field.data() + field.size(), value).ec != std::errc()) {
    return 0;
  }
  return value;
}

// Le champ de rang `rank` après les trois premiers, vide s'il manque.
[[nodiscard]] std::string_view TailField(std::string_view tail, std::size_t rank) noexcept {
  for (std::size_t skipped = 0; skipped < rank; ++skipped) {
    const std::size_t comma = tail.find(kPlaceSeparator);
    if (comma == std::string_view::npos) {
      return {};
    }
    tail.remove_prefix(comma + 1);
  }
  return tail.substr(0, tail.find(kPlaceSeparator));
}

// Le 5ᵉ champ, lu chiffre par chiffre DE GAUCHE À DROITE : un chiffre des
// centaines ou des dizaines au-delà de 1 déborde sur le suivant.
void ReadRoute(int route, RichPlace& place) noexcept {
  place.allow_transport_services = route >= kRouteTransportDigit;
  if (place.allow_transport_services) {
    route -= kRouteTransportDigit;
  }
  place.allow_scrolls = route >= kRouteScrollDigit;
  if (place.allow_scrolls) {
    route -= kRouteScrollDigit;
  }
  place.allow_airport = route >= 1;
}

}  // namespace

std::optional<RichPlace> ReadRichPlace(std::string_view payload) {
  const std::size_t first = payload.find(kPlaceSeparator);
  if (first == 0 || first == std::string_view::npos) {
    return std::nullopt;
  }
  RichPlace place{.map = std::string(payload.substr(0, first))};
  const char* at = payload.data() + first + 1;
  const char* const end = payload.data() + payload.size();
  auto [after_x, x_error] = std::from_chars(at, end, place.x);
  if (x_error != std::errc() || after_x == end || *after_x != kPlaceSeparator) {
    return std::nullopt;
  }
  const auto [after_y, y_error] = std::from_chars(after_x + 1, end, place.y);
  if (y_error != std::errc()) {
    return std::nullopt;
  }
  if (after_y == end || *after_y != kPlaceSeparator) {
    return place;
  }

  // ── La queue : cible, trajet, fenêtre, monstre ──────────────────────────────
  const std::string_view tail(after_y + 1, static_cast<std::size_t>(end - after_y - 1));
  const int target = LenientField(TailField(tail, 0));
  const int route = LenientField(TailField(tail, 1));
  if (route == kRichPlaceSearchCode) {
    if (target < static_cast<int>(RichPlaceSearch::kAll) ||
        target > static_cast<int>(RichPlaceSearch::kMonsters)) {
      return std::nullopt;
    }
    place.search = true;
    place.search_shows = static_cast<RichPlaceSearch>(target);
    return place;
  }
  if (target < static_cast<int>(RichPlaceTarget::kCell) ||
      target > static_cast<int>(RichPlaceTarget::kMonster)) {
    return std::nullopt;
  }
  place.target = static_cast<RichPlaceTarget>(target);
  ReadRoute(route, place);
  place.open_window = LenientField(TailField(tail, 2)) != 0;
  place.monster_class = static_cast<std::uint32_t>(std::max(0, LenientField(TailField(tail, 3))));
  return place;
}

std::optional<std::uint32_t> ReadRichItem(std::string_view payload) {
  std::uint32_t item_id = 0;
  const char* const end = payload.data() + payload.size();
  const auto [after, error] = std::from_chars(payload.data(), end, item_id);
  if (error != std::errc() || after != end || item_id == 0) {
    return std::nullopt;
  }
  return item_id;
}

std::optional<std::uint32_t> ReadRichMonster(std::string_view payload) {
  return ReadRichItem(payload);
}

}  // namespace ro::ui
