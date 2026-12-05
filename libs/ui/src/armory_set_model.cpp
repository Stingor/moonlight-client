// Ce qu'un set dit de lui-même, sans rien dessiner : son bilan, son geste,
// son résumé. Voir `armory_parts.h`.

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>

#include "ro/core/ascii.h"
#include "ro/core/i18n.h"

#include "armory_parts.h"

namespace ro::ui {
namespace {

// Un octet de suite d'UTF-8 : `10xxxxxx`. Couper avant lui couperait un
// caractère en deux.
[[nodiscard]] bool IsUtf8Continuation(char byte) noexcept {
  constexpr unsigned kTopTwoBits = 0xC0U;
  constexpr unsigned kContinuationBits = 0x80U;
  return (static_cast<unsigned char>(byte) & kTopTwoBits) == kContinuationBits;
}

[[nodiscard]] bool IsBlank(char byte) noexcept {
  return byte == ' ' || byte == '\t' || byte == '\n' || byte == '\r';
}

[[nodiscard]] std::string_view Trimmed(std::string_view text) noexcept {
  while (!text.empty() && IsBlank(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && IsBlank(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

// LA FAMILLE QUE CHAQUE PLACE GÉNÉRALE PREND, par rang de place.
constexpr std::array<ArmoryFamily, kArmoryPlaceCount> kPlaceFamilies = {
    ArmoryFamily::kHead,  ArmoryFamily::kWeapon, ArmoryFamily::kGarment, ArmoryFamily::kAccessory,
    ArmoryFamily::kArmor, ArmoryFamily::kShield, ArmoryFamily::kShoes,   ArmoryFamily::kAccessory,
    ArmoryFamily::kHead,  ArmoryFamily::kHead};

// LES PLACES DE L'ÉTAGE COSTUME, un bit par rang : coiffe basse, cape, coiffe
// haute, coiffe du milieu.
constexpr std::uint16_t kCostumePlaces = (1U << 0U) | (1U << 2U) | (1U << 8U) | (1U << 9U);

void AppendPart(std::string& line, const char* part) {
  if (!line.empty()) {
    line += kArmoryListSeparator;
  }
  line += part;
}

// Les comptes d'un bilan, joints ; `with_stored` y ajoute les pièces rangées.
[[nodiscard]] std::string CountParts(const ArmorySetTally& tally, bool with_stored) {
  std::string line;
  std::array<char, 96> part = {};
  if (with_stored && tally.stored > 0) {
    if (tally.stored == 1) {
      std::snprintf(part.data(), part.size(), "%s", core::Tr("1 rangée"));
    } else {
      std::snprintf(part.data(), part.size(), core::Tr("%d rangées"), tally.stored);
    }
    AppendPart(line, part.data());
  }
  if (tally.on_me > 0) {
    std::snprintf(part.data(), part.size(), core::Tr("%d sur moi"), tally.on_me);
    AppendPart(line, part.data());
  }
  for (const auto& [holder, count] : tally.holders) {
    const std::string name(holder);
    std::snprintf(part.data(), part.size(), core::Tr("%d chez %s"), count, name.c_str());
    AppendPart(line, part.data());
  }
  if (tally.free_places == 1) {
    AppendPart(line, core::Tr("1 place libre"));
  } else if (tally.free_places > 1) {
    std::snprintf(part.data(), part.size(), core::Tr("%d places libres"), tally.free_places);
    AppendPart(line, part.data());
  }
  return line;
}

}  // namespace

std::string ClampArmorySetName(std::string_view name) {
  name = Trimmed(name);
  if (name.size() > kArmorySetNameBytes) {
    std::size_t cut = kArmorySetNameBytes;
    while (cut > 0 && IsUtf8Continuation(name[cut])) {
      --cut;
    }
    name = Trimmed(name.substr(0, cut));
  }
  return std::string(name);
}

void RefreshArmoryPieceIndex(ArmoryWindowState& state, const ArmoryView& view) {
  if (state.piece_index_ready && state.piece_index_revision == view.revision &&
      state.piece_index.size() == view.pieces.size()) {
    return;
  }
  state.piece_index_ready = true;
  state.piece_index_revision = view.revision;
  state.piece_index.clear();
  state.piece_index.reserve(view.pieces.size());
  for (std::size_t rank = 0; rank < view.pieces.size(); ++rank) {
    state.piece_index.emplace_back(view.pieces[rank].piece_no, static_cast<int>(rank));
  }
  std::ranges::sort(state.piece_index);
}

const ArmoryPieceView* FindArmoryPiece(const ArmoryWindowState& state, const ArmoryView& view,
                                       std::uint32_t piece_no) noexcept {
  const auto found = std::ranges::lower_bound(
      state.piece_index, piece_no, {},
      [](const std::pair<std::uint32_t, int>& entry) { return entry.first; });
  if (found == state.piece_index.end() || found->first != piece_no) {
    return nullptr;
  }
  const auto rank = static_cast<std::size_t>(found->second);
  return rank < view.pieces.size() ? &view.pieces[rank] : nullptr;
}

const ArmoryPieceView* ArmoryPlacePiece(const ArmoryWindowState& state, const ArmoryView& view,
                                        const ArmorySetPlaceView& place) noexcept {
  return place.piece_no.has_value() ? FindArmoryPiece(state, view, *place.piece_no) : nullptr;
}

const ArmorySetPlaceView* FindArmorySetPlace(const ArmorySetView& set, ArmoryLayer layer,
                                             std::uint8_t place) noexcept {
  for (const ArmorySetPlaceView& declared : set.places) {
    if (declared.layer == layer && declared.place == place) {
      return &declared;
    }
  }
  return nullptr;
}

bool ArmoryShieldHeld(const ArmoryWindowState& state, const ArmoryView& view,
                      const ArmorySetView& set) noexcept {
  const ArmorySetPlaceView* weapon =
      FindArmorySetPlace(set, ArmoryLayer::kGeneral, kArmoryWeaponPlace);
  const ArmoryPieceView* held =
      weapon != nullptr ? ArmoryPlacePiece(state, view, *weapon) : nullptr;
  if (held == nullptr || !held->two_handed) {
    return false;
  }
  const ArmorySetPlaceView* shield =
      FindArmorySetPlace(set, ArmoryLayer::kGeneral, kArmoryShieldPlace);
  return shield == nullptr || !shield->piece_no.has_value();
}

ArmoryMark ArmoryPlaceMark(const ArmoryPieceView* piece) noexcept {
  return piece != nullptr ? ArmoryMarkOf(piece->place) : ArmoryMark::kFreeSlot;
}

bool ArmoryLayerHasPlace(ArmoryLayer layer, std::uint8_t place) noexcept {
  if (place >= kArmoryPlaceCount) {
    return false;
  }
  return layer == ArmoryLayer::kGeneral || ((kCostumePlaces >> place) & 1U) != 0;
}

bool ArmorySetOffersLayer(ArmoryLayer kind, ArmoryLayer layer) noexcept {
  return kind == ArmoryLayer::kGeneral || layer == kind;
}

bool ArmoryPieceFits(const ArmoryPieceView& piece, ArmoryLayer layer, std::uint8_t place) noexcept {
  if (!ArmoryLayerHasPlace(layer, place)) {
    return false;
  }
  if (layer == ArmoryLayer::kCostume) {
    return piece.family == ArmoryFamily::kCostume;
  }
  if (place == kArmoryShieldPlace && piece.family == ArmoryFamily::kWeapon) {
    return !piece.two_handed;
  }
  return piece.family == kPlaceFamilies[place];
}

const char* ArmoryPlaceLabel(std::uint8_t place) {
  switch (place) {
    case 0:
      return core::Tr("Coiffe basse");
    case 1:
      return core::Tr("Arme");
    case 2:
      return core::Tr("Cape");
    case 3:
    case 7:
      return core::Tr("Accessoire");
    case 4:
      return core::Tr("Armure");
    case 5:
      return core::Tr("Bouclier");
    case 6:
      return core::Tr("Chaussures");
    case 8:
      return core::Tr("Coiffe haute");
    case 9:
      return core::Tr("Coiffe du milieu");
    default:
      return "";
  }
}

ArmorySetTally TallyArmorySet(const ArmoryWindowState& state, const ArmoryView& view,
                              const ArmorySetView& set) {
  ArmorySetTally tally;
  const bool shield_held = ArmoryShieldHeld(state, view, set);
  for (const ArmorySetPlaceView& place : set.places) {
    if (shield_held && place.layer == ArmoryLayer::kGeneral && place.place == kArmoryShieldPlace) {
      continue;
    }
    const ArmoryPieceView* piece = ArmoryPlacePiece(state, view, place);
    if (piece == nullptr) {
      ++tally.free_places;
      continue;
    }
    ++tally.layer_pieces[static_cast<std::size_t>(place.layer)];
    switch (piece->place) {
      case ArmoryPlace::kStored:
        ++tally.stored;
        break;
      case ArmoryPlace::kOnMe:
        ++tally.on_me;
        tally.worn += piece->worn ? 1 : 0;
        break;
      case ArmoryPlace::kElsewhere: {
        ++tally.elsewhere;
        const auto known = std::ranges::find(tally.holders, piece->holder,
                                             &std::pair<std::string_view, int>::first);
        if (known != tally.holders.end()) {
          ++known->second;
        } else {
          tally.holders.emplace_back(piece->holder, 1);
        }
        break;
      }
    }
  }
  return tally;
}

ArmorySetGesture ArmorySetGestureOf(const ArmorySetView& set,
                                    const ArmorySetTally& tally) noexcept {
  if (tally.WornWhole()) {
    return ArmorySetGesture::kStore;
  }
  return set.wearable_here ? ArmorySetGesture::kWear : ArmorySetGesture::kTake;
}

bool ArmorySetGestureUseful(ArmorySetGesture gesture, const ArmorySetTally& tally) noexcept {
  switch (gesture) {
    case ArmorySetGesture::kWear:
      return tally.stored > 0 || tally.on_me > tally.worn;
    case ArmorySetGesture::kTake:
      return tally.stored > 0;
    case ArmorySetGesture::kStore:
      return tally.on_me > 0;
  }
  return false;
}

const char* ArmorySetGestureLabel(ArmorySetGesture gesture) {
  switch (gesture) {
    case ArmorySetGesture::kWear:
      return core::Tr("Prendre et porter");
    case ArmorySetGesture::kTake:
      return core::Tr("Prendre");
    case ArmorySetGesture::kStore:
      return core::Tr("Ranger");
  }
  return "";
}

void PerformArmorySetGesture(ArmorySetGesture gesture, const ArmorySetView& set,
                             const ArmoryWindowState& state, ArmoryWindowAction& action) {
  action.set_no = set.set_no;
  switch (gesture) {
    case ArmorySetGesture::kWear:
      action.verb = ArmoryVerb::kWearSet;
      action.store_replaced = state.store_replaced;
      break;
    case ArmorySetGesture::kTake:
      action.verb = ArmoryVerb::kTakeSet;
      break;
    case ArmorySetGesture::kStore:
      action.verb = ArmoryVerb::kStoreSet;
      break;
  }
}

std::string ArmorySetSummary(const ArmorySetView& set, const ArmorySetTally& tally,
                             const ArmoryView& view) {
  if (tally.Pieces() == 0) {
    return core::Tr("Set vide");
  }
  if (tally.WornWhole()) {
    return core::Tr("Porté en ce moment");
  }
  std::array<char, 160> line = {};
  if (!set.wearable_here) {
    const std::string job(set.job);
    const std::string character(view.character_name);
    if (job.empty() && character.empty()) {
      return core::Tr("Pas pour ce personnage");
    }
    if (job.empty()) {
      std::snprintf(line.data(), line.size(), core::Tr("Pas pour %s"), character.c_str());
    } else if (character.empty()) {
      std::snprintf(line.data(), line.size(), core::Tr("%s · pas pour ce personnage"), job.c_str());
    } else {
      std::snprintf(line.data(), line.size(), core::Tr("%s · pas pour %s"), job.c_str(),
                    character.c_str());
    }
    return line.data();
  }
  const std::string parts = CountParts(tally, false);
  if (set.kind != ArmoryLayer::kCostume) {
    return parts.empty() ? std::string(core::Tr("Tout est rangé")) : parts;
  }
  if (parts.empty()) {
    return core::Tr("Costume · tout est rangé");
  }
  std::snprintf(line.data(), line.size(), core::Tr("Costume · %s"), parts.c_str());
  return line.data();
}

std::string ArmorySetCounts(const ArmorySetTally& tally) {
  std::string parts = CountParts(tally, true);
  return parts.empty() ? std::string(core::Tr("Set vide")) : parts;
}

bool ArmorySetMatches(const ArmoryWindowState& state, const ArmoryView& view,
                      const ArmorySetView& set, std::string_view needle) {
  if (needle.empty() || core::AsciiContainsFolded(set.name, needle)) {
    return true;
  }
  return std::ranges::any_of(set.places, [&](const ArmorySetPlaceView& place) {
    const ArmoryPieceView* piece = ArmoryPlacePiece(state, view, place);
    return piece != nullptr && ArmoryPieceMatches(*piece, {}, needle);
  });
}

void RefreshArmorySetOrder(ArmoryWindowState& state, const ArmoryView& view) {
  RefreshArmoryPieceIndex(state, view);
  const std::string_view needle(state.search);
  if (state.set_order_ready && state.set_order_revision == view.revision &&
      state.set_order_search == needle) {
    return;
  }
  state.set_order_ready = true;
  state.set_order_revision = view.revision;
  state.set_order_search.assign(needle);
  state.set_order.clear();
  for (std::size_t rank = 0; rank < view.sets.size(); ++rank) {
    if (ArmorySetMatches(state, view, view.sets[rank], needle)) {
      state.set_order.push_back(static_cast<int>(rank));
    }
  }
  std::ranges::stable_sort(state.set_order, [&](int left, int right) {
    const ArmorySetView& first = view.sets[static_cast<std::size_t>(left)];
    const ArmorySetView& second = view.sets[static_cast<std::size_t>(right)];
    return first.order != second.order ? first.order < second.order : first.set_no < second.set_no;
  });
}

}  // namespace ro::ui
