// Ce qu'un set dit de lui-même, sans rien dessiner : son bilan, son geste,
// son résumé. Voir `armory_parts.h`.

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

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

// Le texte ramené à `most_bytes` octets au plus, sans couper un caractère ni
// garder le blanc qui finirait la coupe.
[[nodiscard]] std::string_view CutAtCharacter(std::string_view text,
                                              std::size_t most_bytes) noexcept {
  if (text.size() <= most_bytes) {
    return text;
  }
  std::size_t cut = most_bytes;
  while (cut > 0 && IsUtf8Continuation(text[cut])) {
    --cut;
  }
  return Trimmed(text.substr(0, cut));
}

void AppendPart(std::string& line, const char* part) {
  if (!line.empty()) {
    line += kArmoryListSeparator;
  }
  line += part;
}

// CE QUI NE SERA PAS PORTÉ, une part par cause : « 1 sur Lyra », « 1 plus
// dans l'Inventory », « 2 pas portables ».
[[nodiscard]] std::vector<std::string> MissingParts(const ArmorySetTally& tally) {
  std::vector<std::string> parts;
  std::array<char, 96> part = {};
  for (const auto& [holder, count] : tally.holders) {
    const std::string name(holder);
    std::snprintf(part.data(), part.size(), core::Tr("%d sur %s"), count, name.c_str());
    parts.emplace_back(part.data());
  }
  if (tally.lost > 0) {
    std::snprintf(part.data(), part.size(), core::Tr("%d plus dans l'Inventory"), tally.lost);
    parts.emplace_back(part.data());
  }
  if (tally.unwearable == 1) {
    parts.emplace_back(core::Tr("1 pas portable"));
  } else if (tally.unwearable > 1) {
    std::snprintf(part.data(), part.size(), core::Tr("%d pas portables"), tally.unwearable);
    parts.emplace_back(part.data());
  }
  return parts;
}

// « 5 sur 8 prêtes », au singulier jusqu'à une.
[[nodiscard]] std::string ReadyPart(const ArmorySetTally& tally) {
  std::array<char, 64> part = {};
  if (tally.ready <= 1) {
    std::snprintf(part.data(), part.size(), core::Tr("%d sur %d prête"), tally.ready,
                  tally.Pieces());
  } else {
    std::snprintf(part.data(), part.size(), core::Tr("%d sur %d prêtes"), tally.ready,
                  tally.Pieces());
  }
  return part.data();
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
  if (tally.lost > 0) {
    std::snprintf(part.data(), part.size(), core::Tr("%d plus dans l'Inventory"), tally.lost);
    AppendPart(line, part.data());
  }
  for (const auto& [holder, count] : tally.holders) {
    const std::string name(holder);
    std::snprintf(part.data(), part.size(), core::Tr("%d sur %s"), count, name.c_str());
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
  return std::string(CutAtCharacter(Trimmed(name), kArmorySetNameBytes));
}

std::string ArmorySetCopyName(std::string_view name) {
  // LA PLACE DU SUFFIXE : le gabarit sans le nom.
  const int suffix_bytes = std::snprintf(nullptr, 0, core::Tr("%s (copie)"), "");
  const std::size_t suffix = suffix_bytes > 0 ? static_cast<std::size_t>(suffix_bytes) : 0;
  const std::size_t room = suffix < kArmorySetNameBytes ? kArmorySetNameBytes - suffix : 0;
  const std::string head(CutAtCharacter(Trimmed(name), room));
  std::string copy(head.size() + suffix + 1, '\0');
  std::snprintf(copy.data(), copy.size(), core::Tr("%s (copie)"), head.c_str());
  copy.resize(copy.size() - 1);
  return ClampArmorySetName(copy);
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
  return layer == ArmoryLayer::kGeneral || ((kArmoryCostumePlaces >> place) & 1U) != 0;
}

bool ArmorySetOffersLayer(ArmoryLayer kind, ArmoryLayer layer) noexcept {
  return kind == ArmoryLayer::kGeneral || layer == kind;
}

bool ArmoryPieceFits(const ArmoryPieceView& piece, ArmoryLayer layer, std::uint8_t place) noexcept {
  if (!ArmoryLayerHasPlace(layer, place)) {
    return false;
  }
  const std::uint16_t places =
      layer == ArmoryLayer::kCostume ? piece.costume_places : piece.general_places;
  return ((places >> place) & 1U) != 0;
}

const char* ArmoryPlaceLabel(std::uint8_t place) {
  switch (place) {
    case 0:
      return core::Tr("Head bot");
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
      return core::Tr("Head top");
    case 9:
      return core::Tr("Head mid");
    default:
      return "";
  }
}

ArmoryPlaceBar ArmoryBagItemBar(const ArmoryPieceView& piece) noexcept {
  if (!piece.bag_item) {
    return ArmoryPlaceBar::kNone;
  }
  if (piece.rented) {
    return ArmoryPlaceBar::kRental;
  }
  if (piece.in_equip_switch) {
    return ArmoryPlaceBar::kEquipSwitch;
  }
  if (piece.not_storable) {
    return ArmoryPlaceBar::kNotStorable;
  }
  if (piece.shelf_full) {
    return piece.costume ? ArmoryPlaceBar::kCostumesFull : ArmoryPlaceBar::kArmoryFull;
  }
  return ArmoryPlaceBar::kNone;
}

ArmoryPlaceBar ArmoryPlaceBarOf(const ArmoryWindowState& state, const ArmoryView& view,
                                const ArmorySetView& set, const ArmoryPieceView& piece,
                                ArmoryLayer layer, std::uint8_t place) noexcept {
  const ArmorySetPlaceView* const here = FindArmorySetPlace(set, layer, place);
  if (!piece.bag_item && here != nullptr && here->piece_no == piece.piece_no) {
    return ArmoryPlaceBar::kAlreadyHere;
  }
  if (piece.pending) {
    return ArmoryPlaceBar::kPending;
  }
  // L'OBJET DU SAC SE JUGE D'ABORD COMME LE DÉPÔT : refusé, il ne tiendrait
  // aucune place.
  if (const ArmoryPlaceBar refused = ArmoryBagItemBar(piece); refused != ArmoryPlaceBar::kNone) {
    return refused;
  }
  if (layer != ArmoryLayer::kGeneral) {
    return ArmoryPlaceBar::kNone;
  }
  if (place == kArmoryShieldPlace && ArmoryShieldHeld(state, view, set)) {
    return ArmoryPlaceBar::kTwoHandsHeld;
  }
  // La pièce de la main gauche, si ce n'est pas elle qui en part.
  const ArmorySetPlaceView* const left_hand =
      FindArmorySetPlace(set, ArmoryLayer::kGeneral, kArmoryShieldPlace);
  if (place == kArmoryWeaponPlace && piece.two_handed && left_hand != nullptr &&
      left_hand->piece_no.has_value() &&
      (piece.bag_item || *left_hand->piece_no != piece.piece_no)) {
    return ArmoryPlaceBar::kLeftHandTaken;
  }
  return ArmoryPlaceBar::kNone;
}

const ArmoryPieceView* ArmoryPieceAtBagSlot(const ArmoryView& view,
                                            std::uint16_t bag_slot) noexcept {
  if (bag_slot == 0) {
    return nullptr;
  }
  for (const ArmoryPieceView& piece : view.pieces) {
    if (piece.place == ArmoryPlace::kOnMe && !piece.lost && piece.bag_slot == bag_slot) {
      return &piece;
    }
  }
  for (const ArmoryPieceView& item : view.bag_items) {
    if (item.bag_slot == bag_slot) {
      return &item;
    }
  }
  return nullptr;
}

const char* ArmoryPlaceBarReason(ArmoryPlaceBar bar) {
  switch (bar) {
    case ArmoryPlaceBar::kNone:
      return "";
    case ArmoryPlaceBar::kAlreadyHere:
      return core::Tr("Elle tient déjà cette place.");
    case ArmoryPlaceBar::kPending:
      return core::Tr("Une commande sur cette pièce attend sa réponse.");
    case ArmoryPlaceBar::kTwoHandsHeld:
      return core::Tr("L'arme à deux mains du set tient cette place.");
    case ArmoryPlaceBar::kLeftHandTaken:
      return core::Tr("Le set tient déjà la main gauche : ôtez-la d'abord.");
    case ArmoryPlaceBar::kRental:
      return core::Tr("Un item loué n'entre pas dans l'armurerie.");
    case ArmoryPlaceBar::kEquipSwitch:
      return core::Tr("Elle est enregistrée pour l'échange d'équipement : l'armurerie la refuse.");
    case ArmoryPlaceBar::kNotStorable:
      return core::Tr("Cet item ne se range pas : l'armurerie le refuse comme le storage.");
    case ArmoryPlaceBar::kArmoryFull:
      return core::Tr("L'armurerie n'a plus de place pour les pièces.");
    case ArmoryPlaceBar::kCostumesFull:
      return core::Tr("L'armurerie n'a plus de place pour les costumes.");
  }
  return "";
}

ArmoryPlaceChoices ArmoryPlaceChoicesOf(const ArmoryWindowState& state, const ArmoryView& view,
                                        const ArmorySetView& set, ArmoryLayer layer,
                                        std::uint8_t place, std::string_view needle) {
  ArmoryPlaceChoices found;
  for (std::size_t rank = 0; rank < view.pieces.size(); ++rank) {
    const ArmoryPieceView& piece = view.pieces[rank];
    if (!ArmoryPieceFits(piece, layer, place)) {
      continue;
    }
    ++found.fitting;
    if (!ArmoryPieceMatches(piece, view.sets, needle)) {
      continue;
    }
    ArmoryPlaceChoice choice{.rank = static_cast<int>(rank),
                             .bar = ArmoryPlaceBarOf(state, view, set, piece, layer, place)};
    for (const ArmorySetPlaceView& declared : set.places) {
      if (declared.piece_no == piece.piece_no &&
          (declared.layer != layer || declared.place != place)) {
        choice.leaves_place = declared.place;
      }
    }
    found.choices.push_back(choice);
  }
  std::ranges::stable_sort(
      found.choices, [&](const ArmoryPlaceChoice& left, const ArmoryPlaceChoice& right) {
        const ArmoryPieceView& first = view.pieces[static_cast<std::size_t>(left.rank)];
        const ArmoryPieceView& second = view.pieces[static_cast<std::size_t>(right.rank)];
        if (first.place != second.place) {
          return first.place < second.place;
        }
        return CompareArmoryPieces(first, second, state.sort, state.sort_descending, view.sets) < 0;
      });

  for (std::size_t rank = 0; rank < view.bag_items.size(); ++rank) {
    const ArmoryPieceView& item = view.bag_items[rank];
    if (!ArmoryPieceFits(item, layer, place)) {
      continue;
    }
    ++found.fitting;
    if (ArmoryPieceMatches(item, view.sets, needle)) {
      found.bag_choices.push_back(
          ArmoryPlaceChoice{.rank = static_cast<int>(rank),
                            .bar = ArmoryPlaceBarOf(state, view, set, item, layer, place)});
    }
  }
  std::ranges::stable_sort(
      found.bag_choices, [&](const ArmoryPlaceChoice& left, const ArmoryPlaceChoice& right) {
        return CompareArmoryPieces(view.bag_items[static_cast<std::size_t>(left.rank)],
                                   view.bag_items[static_cast<std::size_t>(right.rank)], state.sort,
                                   state.sort_descending, view.sets) < 0;
      });
  return found;
}

bool ArmorySetHasFreePlace(const ArmoryWindowState& state, const ArmoryView& view,
                           const ArmorySetView& set) noexcept {
  const bool shield_held = ArmoryShieldHeld(state, view, set);
  for (std::size_t rank = 0; rank < kArmoryLayerCount; ++rank) {
    const auto layer = static_cast<ArmoryLayer>(rank);
    if (!ArmorySetOffersLayer(set.kind, layer)) {
      continue;
    }
    for (std::uint8_t place = 0; place < kArmoryPlaceCount; ++place) {
      if (!ArmoryLayerHasPlace(layer, place) ||
          (shield_held && layer == ArmoryLayer::kGeneral && place == kArmoryShieldPlace)) {
        continue;
      }
      const ArmorySetPlaceView* const declared = FindArmorySetPlace(set, layer, place);
      if (declared == nullptr || !declared->piece_no.has_value()) {
        return true;
      }
    }
  }
  return false;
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
        ++(piece->wearable_here ? tally.ready : tally.unwearable);
        break;
      case ArmoryPlace::kOnMe:
        if (piece->lost) {
          ++tally.lost;
          break;
        }
        ++tally.on_me;
        tally.worn += piece->worn ? 1 : 0;
        ++(piece->worn || piece->wearable_here ? tally.ready : tally.unwearable);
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
  std::array<char, 256> line = {};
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
  if (!tally.AllReady()) {
    const std::string ready = ArmorySetReadiness(tally);
    if (set.kind != ArmoryLayer::kCostume) {
      return ready;
    }
    std::snprintf(line.data(), line.size(), core::Tr("Costume · %s"), ready.c_str());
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

std::array<const ArmoryPieceView*, 2> ArmoryWornAlongside(const ArmoryView& view,
                                                          const ArmoryPieceView& piece) {
  std::array<const ArmoryPieceView*, 2> worn{};
  if (piece.worn) {
    return worn;
  }
  std::size_t found = 0;
  const auto alongside = [&piece](const ArmoryPieceView& other) {
    if (!other.worn || other.family != piece.family) {
      return false;
    }
    // Une coiffe a trois places, un costume quatre : il faut en partager une.
    if (piece.family == ArmoryFamily::kHead) {
      return (other.general_places & piece.general_places) != 0;
    }
    if (piece.family == ArmoryFamily::kCostume) {
      return (other.costume_places & piece.costume_places) != 0;
    }
    return true;
  };
  for (const std::span<const ArmoryPieceView> rows : {view.pieces, view.bag_items}) {
    for (const ArmoryPieceView& other : rows) {
      if (found < worn.size() && alongside(other)) {
        worn[found++] = &other;
      }
    }
  }
  return worn;
}

std::string ArmorySetReadiness(const ArmorySetTally& tally) {
  std::string line = ReadyPart(tally);
  for (const std::string& part : MissingParts(tally)) {
    AppendPart(line, part.c_str());
  }
  if (tally.free_places == 1) {
    AppendPart(line, core::Tr("1 place libre"));
  } else if (tally.free_places > 1) {
    std::array<char, 64> part = {};
    std::snprintf(part.data(), part.size(), core::Tr("%d places libres"), tally.free_places);
    AppendPart(line, part.data());
  }
  return line;
}

std::string ArmorySetWearLabel(const ArmorySetTally& tally, const char* whole) {
  if (tally.AllReady()) {
    return whole;
  }
  std::array<char, 64> label = {};
  std::snprintf(label.data(), label.size(), core::Tr("Porter %d sur %d"), tally.ready,
                tally.Pieces());
  return label.data();
}

std::string ArmorySetReadinessDetail(const ArmorySetTally& tally) {
  if (tally.AllReady()) {
    return {};
  }
  std::array<char, 96> head = {};
  std::snprintf(head.data(), head.size(), core::Tr("%s. Le set se portera sans :"),
                ReadyPart(tally).c_str());
  std::string detail = head.data();
  for (const std::string& part : MissingParts(tally)) {
    detail += "\n- ";
    detail += part;
  }
  detail += '\n';
  detail += core::Tr("Une annonce : le serveur décide au moment du geste.");
  return detail;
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
      state.set_order_sets_revision == view.sets_revision && state.set_order_search == needle &&
      state.set_order_wearable_only == state.sets_wearable_only) {
    return;
  }
  state.set_order_ready = true;
  state.set_order_revision = view.revision;
  state.set_order_sets_revision = view.sets_revision;
  state.set_order_search.assign(needle);
  state.set_order_wearable_only = state.sets_wearable_only;
  state.set_order.clear();
  state.set_order_hidden = 0;
  for (std::size_t rank = 0; rank < view.sets.size(); ++rank) {
    const ArmorySetView& set = view.sets[rank];
    if (!ArmorySetMatches(state, view, set, needle)) {
      continue;
    }
    if (state.sets_wearable_only && !set.job_here) {
      ++state.set_order_hidden;
      continue;
    }
    state.set_order.push_back(static_cast<int>(rank));
  }
  std::ranges::stable_sort(state.set_order, [&](int left, int right) {
    return ArmorySetComesFirst(view.sets[static_cast<std::size_t>(left)],
                               view.sets[static_cast<std::size_t>(right)]);
  });
}

bool ArmorySetComesFirst(const ArmorySetView& left, const ArmorySetView& right) noexcept {
  return left.order != right.order ? left.order < right.order : left.set_no < right.set_no;
}

}  // namespace ro::ui
