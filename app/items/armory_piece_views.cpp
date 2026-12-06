#include "items/armory_piece_views.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>
#include <utility>

#include "ro/core/i18n.h"
#include "ro/sim/equip_location.h"
#include "ro/vfs/item_name.h"

#include "game/skin_image_of.h"
#include "items/creator_names.h"
#include "items/reported_item.h"

namespace moonclient {
namespace {

using ro::sim::ArmoryPiece;
using ro::sim::ArmoryWhere;
using ro::sim::InventoryItem;
using ro::ui::ArmoryFamily;
using ro::ui::ArmoryPlace;

// L'emplacement de la base du serveur que déclare une arme à deux mains.
constexpr std::string_view kBothHandsLocation = "Both_Hand";

[[nodiscard]] ArmoryPlace PlaceOf(ArmoryWhere where) noexcept {
  switch (where) {
    case ArmoryWhere::kStored:
      return ArmoryPlace::kStored;
    case ArmoryWhere::kOnMe:
      return ArmoryPlace::kOnMe;
    case ArmoryWhere::kAway:
      return ArmoryPlace::kElsewhere;
  }
  return ArmoryPlace::kStored;
}

// Deux objets sont le même exemplaire, autant que le client puisse le dire :
// le serveur ne lui confie pas l'identifiant d'exemplaire.
[[nodiscard]] bool SameItem(const InventoryItem& left, const InventoryItem& right) noexcept {
  if (left.item_id != right.item_id || left.refine_level != right.refine_level ||
      left.grade != right.grade || left.cards != right.cards) {
    return false;
  }
  for (std::size_t rank = 0; rank < left.options.size(); ++rank) {
    if (left.options[rank].id != right.options[rank].id ||
        left.options[rank].value != right.options[rank].value) {
      return false;
    }
  }
  return true;
}

}  // namespace

std::string ArmoryPieceName(const InventoryItem& item, const ArmoryTables& tables) {
  if (tables.items != nullptr && tables.words != nullptr) {
    std::string name = ReportedItemName(item, CreatorNames{}, *tables.items, *tables.words);
    if (!name.empty()) {
      return name;
    }
  }
  if (tables.items != nullptr) {
    if (const ro::vfs::ItemEntry* entry = tables.items->Find(item.item_id); entry != nullptr) {
      return entry->name;
    }
  }
  return "#" + std::to_string(item.item_id);
}

namespace {

// LES CARDS SERTIES, par leur nom, et les emplacements restés libres. Un objet
// forgé n'en a pas : ses quatre nombres nomment son forgeron.
void CardsOf(const InventoryItem& item, const ArmoryTables& tables, std::vector<std::string>& into,
             int& free_slots) {
  const ro::vfs::ItemEntry* entry =
      tables.items != nullptr ? tables.items->Find(item.item_id) : nullptr;
  const int slots = entry != nullptr ? static_cast<int>(entry->card_slots) : 0;
  if (ro::sim::ItemIsForged(item)) {
    free_slots = 0;
    return;
  }
  int filled = 0;
  for (const std::uint32_t card : item.cards) {
    if (card == 0) {
      continue;
    }
    ++filled;
    const ro::vfs::ItemEntry* known = tables.items != nullptr ? tables.items->Find(card) : nullptr;
    into.push_back(known != nullptr ? known->name : "#" + std::to_string(card));
  }
  free_slots = std::max(0, slots - filled);
}

void OptionsOf(const InventoryItem& item, const ArmoryTables& tables,
               std::vector<std::string>& into) {
  for (const ro::sim::ItemOption& option : item.options) {
    if (!option.filled()) {
      continue;
    }
    std::string text = tables.option_names != nullptr
                           ? tables.option_names->Format(option.id, option.value)
                           : std::string();
    if (text.empty()) {
      text = "#" + std::to_string(option.id) + " " + std::to_string(option.value);
    }
    into.push_back(std::move(text));
  }
}

}  // namespace

ArmoryFamily ArmoryFamilyOf(std::uint32_t wearable_at) noexcept {
  using namespace ro::sim;
  if ((wearable_at & (kEquipCostumeMask | kEquipCostumeFloor)) != 0) {
    return ArmoryFamily::kCostume;
  }
  if ((wearable_at & kEquipWeapon) != 0) {
    return ArmoryFamily::kWeapon;
  }
  if ((wearable_at & (kEquipHeadTop | kEquipHeadMid | kEquipHeadLow)) != 0) {
    return ArmoryFamily::kHead;
  }
  if ((wearable_at & kEquipShield) != 0) {
    return ArmoryFamily::kShield;
  }
  if ((wearable_at & kEquipGarment) != 0) {
    return ArmoryFamily::kGarment;
  }
  if ((wearable_at & kEquipShoes) != 0) {
    return ArmoryFamily::kShoes;
  }
  if ((wearable_at & (kEquipAccessoryLeft | kEquipAccessoryRight)) != 0) {
    return ArmoryFamily::kAccessory;
  }
  return ArmoryFamily::kArmor;
}

ArmorySetPlaces ArmorySetPlacesOf(std::uint32_t wearable_at, bool two_handed) noexcept {
  using namespace ro::sim;
  static_assert(kEquipHeadLow == 1U << 0U && kEquipWeapon == 1U << 1U &&
                    kEquipGarment == 1U << 2U && kEquipAccessoryRight == 1U << 3U &&
                    kEquipArmor == 1U << 4U && kEquipShield == 1U << 5U &&
                    kEquipShoes == 1U << 6U && kEquipAccessoryLeft == 1U << 7U &&
                    kEquipHeadTop == 1U << 8U && kEquipHeadMid == 1U << 9U,
                "les places générales d'un set suivent le rang des bits d'emplacement");
  constexpr std::uint32_t kGeneralBits = (1U << ro::ui::kArmoryPlaceCount) - 1U;
  constexpr std::uint32_t kShieldBit = 1U << ro::ui::kArmoryShieldPlace;
  ArmorySetPlaces places;
  std::uint32_t general = wearable_at & kGeneralBits;
  if ((wearable_at & kEquipWeapon) != 0) {
    general = two_handed ? general & ~kShieldBit : general | kShieldBit;
  }
  places.general = static_cast<std::uint16_t>(general);
  struct CostumeBit {
    std::uint32_t bit = 0;
    unsigned place = 0;
  };
  constexpr std::array<CostumeBit, 4> kCostume = {{{.bit = kEquipCostumeHeadLow, .place = 0},
                                                   {.bit = kEquipCostumeGarment, .place = 2},
                                                   {.bit = kEquipCostumeHeadTop, .place = 8},
                                                   {.bit = kEquipCostumeHeadMid, .place = 9}}};
  for (const auto& [bit, place] : kCostume) {
    if ((wearable_at & bit) != 0) {
      places.costume = static_cast<std::uint16_t>(places.costume | (1U << place));
    }
  }
  return places;
}

bool ArmoryTwoHanded(const ro::vfs::ServerDb* db, std::uint32_t item_id) {
  const ro::vfs::ServerItem* const item =
      db != nullptr && db->known() ? db->FindItem(item_id) : nullptr;
  return item != nullptr && std::ranges::contains(item->locations, kBothHandsLocation);
}

std::vector<const InventoryItem*> ArmoryPiecesInBag(std::span<const ArmoryPiece> pieces,
                                                    const ro::sim::Inventory& bag) {
  std::vector<const InventoryItem*> found(pieces.size(), nullptr);
  std::unordered_set<const InventoryItem*> taken;
  // D'ABORD LES PHOTOS : une pièce dont la place tient encore son objet le garde.
  for (std::size_t rank = 0; rank < pieces.size(); ++rank) {
    const ArmoryPiece& piece = pieces[rank];
    if (piece.where != ArmoryWhere::kOnMe) {
      continue;
    }
    const InventoryItem* const at_photo = bag.Find(piece.item.client_slot);
    if (at_photo != nullptr && SameItem(*at_photo, piece.item) && taken.insert(at_photo).second) {
      found[rank] = at_photo;
    }
  }
  // PUIS LES AUTRES, chacune sur un objet identique que nulle n'a pris.
  for (std::size_t rank = 0; rank < pieces.size(); ++rank) {
    const ArmoryPiece& piece = pieces[rank];
    if (piece.where != ArmoryWhere::kOnMe || found[rank] != nullptr) {
      continue;
    }
    for (const InventoryItem& item : bag.items()) {
      if (SameItem(item, piece.item) && taken.insert(&item).second) {
        found[rank] = &item;
        break;
      }
    }
  }
  return found;
}

bool ArmoryTakes(const InventoryItem& item) noexcept {
  using namespace ro::sim;
  constexpr std::uint32_t kRefused = kEquipAmmo | kEquipShadowMask;
  return ro::vfs::ItemTypeIsDecorated(item.type) && item.amount == 1 && item.wearable_at != 0 &&
         (item.wearable_at & kRefused) == 0 && !item.rented();
}

bool ArmoryTakesUnworn(const InventoryItem& item) noexcept {
  return ArmoryTakes(item) && !item.equipped() && !item.favorite;
}

ArmoryIcons ArmoryIconsOf(ro::render::ItemIcons* icons) {
  if (icons == nullptr) {
    return {};
  }
  return ArmoryIcons{.generation = icons->generation(), .read = [icons](std::uint32_t item_id) {
                       return ItemIconImage(icons, item_id);
                     }};
}

int ArmoryUnwornCount(const ro::sim::Inventory& bag) {
  return static_cast<int>(std::ranges::count_if(bag.items(), ArmoryTakesUnworn));
}

bool ArmoryPieceViews::Refresh(const ro::sim::Armory& armory, const ro::sim::Inventory& bag,
                               const ArmoryTables& tables) {
  const Sources now{.pieces = armory.revision(),
                    .orders = armory.orders_revision(),
                    .bag = bag.revision(),
                    .language = ro::core::LanguageSerial(),
                    .items = tables.items,
                    .option_names = tables.option_names,
                    .server_db_known = tables.server_db != nullptr && tables.server_db->known()};
  if (composed_ && now == sources_) {
    return false;
  }
  sources_ = now;
  composed_ = true;
  ++revision_;
  FollowIcons(tables.icons == nullptr ? 0 : tables.icons->generation());

  const std::span<const ArmoryPiece> pieces = armory.pieces();
  views_.assign(pieces.size(), ro::ui::ArmoryPieceView{});
  names_.clear();
  card_texts_.clear();
  option_texts_.clear();
  names_.reserve(pieces.size());

  const std::vector<const InventoryItem*> in_bag = ArmoryPiecesInBag(pieces, bag);

  // PREMIER PASSAGE : les textes, et les rangs où chaque pièce prend les siens.
  std::vector<std::size_t> card_starts(pieces.size() + 1, 0);
  std::vector<std::size_t> option_starts(pieces.size() + 1, 0);
  for (std::size_t rank = 0; rank < pieces.size(); ++rank) {
    const ArmoryPiece& piece = pieces[rank];
    ro::ui::ArmoryPieceView& view = views_[rank];
    names_.push_back(ArmoryPieceName(piece.item, tables));
    card_starts[rank] = card_texts_.size();
    CardsOf(piece.item, tables, card_texts_, view.free_card_slots);
    option_starts[rank] = option_texts_.size();
    OptionsOf(piece.item, tables, option_texts_);

    view.piece_no = piece.piece_no;
    view.item_id = piece.item.item_id;
    if (icons_read_.contains(piece.item.item_id)) {
      view.icon = ItemIconImage(tables.icons, piece.item.item_id);
    }
    view.family = ArmoryFamilyOf(piece.item.wearable_at);
    view.place = PlaceOf(piece.where);
    view.wearable_here = piece.wearable_here;
    view.two_handed = ArmoryTwoHanded(tables.server_db, piece.item.item_id);
    const ArmorySetPlaces places = ArmorySetPlacesOf(piece.item.wearable_at, view.two_handed);
    view.general_places = places.general;
    view.costume_places = places.costume;
    view.holder = armory.HolderName(piece);
    view.pending = armory.PiecePending(piece.piece_no);
    // SUR MOI : le sac dit si elle est portée, et si un dépôt de sa place est
    // parti. La photo du serveur ne vaut qu'à défaut.
    if (piece.where == ArmoryWhere::kOnMe) {
      const InventoryItem* const held = in_bag[rank];
      view.lost = held == nullptr;
      view.worn = held != nullptr && held->equipped();
      view.pending = view.pending || (held != nullptr && armory.BagSlotPending(held->client_slot));
    }
  }
  card_starts[pieces.size()] = card_texts_.size();
  option_starts[pieces.size()] = option_texts_.size();

  // LES SETS QUI CITENT CHAQUE PIÈCE : des couples (pièce, set) triés, que les
  // pièces, triées elles aussi, parcourent d'un seul pas.
  std::vector<std::pair<std::uint32_t, std::uint16_t>> citations;
  for (const ro::sim::ArmorySet& set : armory.sets()) {
    for (const ro::sim::ArmorySetPlace& place : set.places) {
      citations.emplace_back(place.piece_no, set.set_no);
    }
  }
  std::ranges::sort(citations);
  const auto repeated = std::ranges::unique(citations);
  citations.erase(repeated.begin(), repeated.end());
  set_nos_.clear();
  set_nos_.reserve(citations.size());
  std::vector<std::size_t> set_starts(pieces.size() + 1, 0);
  std::size_t cited = 0;
  for (std::size_t rank = 0; rank < pieces.size(); ++rank) {
    while (cited < citations.size() && citations[cited].first < pieces[rank].piece_no) {
      ++cited;
    }
    set_starts[rank] = set_nos_.size();
    for (; cited < citations.size() && citations[cited].first == pieces[rank].piece_no; ++cited) {
      set_nos_.push_back(citations[cited].second);
    }
  }
  set_starts[pieces.size()] = set_nos_.size();

  // SECOND PASSAGE : les vues, sur des textes qui ne bougeront plus.
  card_views_.assign(card_texts_.begin(), card_texts_.end());
  option_views_.assign(option_texts_.begin(), option_texts_.end());
  const std::span<const std::string_view> cards = card_views_;
  const std::span<const std::string_view> options = option_views_;
  const std::span<const std::uint16_t> set_nos = set_nos_;
  for (std::size_t rank = 0; rank < pieces.size(); ++rank) {
    ro::ui::ArmoryPieceView& view = views_[rank];
    view.name = names_[rank];
    view.cards = cards.subspan(card_starts[rank], card_starts[rank + 1] - card_starts[rank]);
    view.options =
        options.subspan(option_starts[rank], option_starts[rank + 1] - option_starts[rank]);
    view.set_nos = set_nos.subspan(set_starts[rank], set_starts[rank + 1] - set_starts[rank]);
  }
  return true;
}

void ArmoryPieceViews::LoadIcons(std::span<const std::uint32_t> drawn, const ArmoryIcons& icons) {
  FollowIcons(icons.generation);
  if (!icons.read) {
    return;
  }
  for (const std::uint32_t piece_no : drawn) {
    const auto view =
        std::ranges::lower_bound(views_, piece_no, {}, &ro::ui::ArmoryPieceView::piece_no);
    if (view == views_.end() || view->piece_no != piece_no || view->icon.usable()) {
      continue;
    }
    view->icon = icons.read(view->item_id);
    icons_read_.insert(view->item_id);
  }
}

void ArmoryPieceViews::FollowIcons(std::uint64_t icons_generation) {
  if (icons_generation == icons_generation_) {
    return;
  }
  icons_generation_ = icons_generation;
  icons_read_.clear();
  for (ro::ui::ArmoryPieceView& view : views_) {
    view.icon = {};
  }
}

}  // namespace moonclient
