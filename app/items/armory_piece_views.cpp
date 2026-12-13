#include "items/armory_piece_views.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <string_view>
#include <utility>

#include "ro/core/i18n.h"
#include "ro/sim/equip_location.h"
#include "ro/vfs/item_name.h"

#include "game/skin_image_of.h"
#include "items/creator_names.h"
#include "items/reported_item.h"
#include "items/storage_alike.h"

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

// LES CARDS SERTIES PUIS LES ENCHANTS, par leur nom, et les emplacements de
// card restés libres. Un rang sous le nombre d'emplacements de l'objet tient
// une card ; au-delà, un enchant. `enchants_from` reçoit le rang, dans `into`,
// du premier enchant. Un objet forgé n'a ni l'un ni l'autre : ses quatre
// nombres nomment son forgeron.
void CardsOf(const InventoryItem& item, const ArmoryTables& tables, std::vector<std::string>& into,
             std::size_t& enchants_from, int& free_slots) {
  const ro::vfs::ItemEntry* entry =
      tables.items != nullptr ? tables.items->Find(item.item_id) : nullptr;
  const std::size_t slots = entry != nullptr ? entry->card_slots : 0;
  enchants_from = into.size();
  free_slots = 0;
  if (ro::sim::ItemIsForged(item)) {
    return;
  }
  const auto name_of = [&tables](std::uint32_t card) {
    const ro::vfs::ItemEntry* known = tables.items != nullptr ? tables.items->Find(card) : nullptr;
    return known != nullptr ? known->name : "#" + std::to_string(card);
  };
  for (std::size_t rank = 0; rank < item.cards.size() && rank < slots; ++rank) {
    if (item.cards[rank] == 0) {
      ++free_slots;
    } else {
      into.push_back(name_of(item.cards[rank]));
    }
  }
  enchants_from = into.size();
  for (std::size_t rank = slots; rank < item.cards.size(); ++rank) {
    if (item.cards[rank] != 0) {
      into.push_back(name_of(item.cards[rank]));
    }
  }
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

// L'OBJET POURRAIT-IL ÊTRE UNE PIÈCE ? `ArmoryTakes`, location comprise : le
// sélecteur montre l'objet loué, grisé, plutôt que de le taire.
[[nodiscard]] bool ArmoryCandidate(const InventoryItem& item) noexcept {
  using namespace ro::sim;
  constexpr std::uint32_t kRefused = kEquipAmmo | kEquipShadowMask;
  return ro::vfs::ItemTypeIsDecorated(item.type) && item.amount == 1 && item.wearable_at != 0 &&
         (item.wearable_at & kRefused) == 0;
}

// LES OBJETS DU SAC QUI NE SONT PAS DES PIÈCES : ceux qu'aucune pièce sur moi
// ne tient (`in_bag`), dans l'ordre du sac.
[[nodiscard]] std::vector<const InventoryItem*> LooseBagItems(
    const ro::sim::Inventory& bag, std::span<const InventoryItem* const> in_bag) {
  const std::unordered_set<const InventoryItem*> held(in_bag.begin(), in_bag.end());
  std::vector<const InventoryItem*> loose;
  for (const InventoryItem& item : bag.items()) {
    if (ArmoryCandidate(item) && !held.contains(&item)) {
      loose.push_back(&item);
    }
  }
  return loose;
}

// LE STORAGE INTERDIT-IL L'OBJET, ou l'une de ses cards ? Le serveur juge
// l'armurerie comme lui. Sans table, rien ne s'interdit d'avance.
[[nodiscard]] bool StorageForbids(const InventoryItem& item, const ArmoryTables& tables) {
  if (!tables.trade_rules) {
    return false;
  }
  const auto forbids = [&](std::uint32_t item_id) {
    const ro::vfs::ItemTradeRules* const rules = tables.trade_rules(item_id);
    return rules != nullptr && rules->no_storage && rules->Binds(tables.group_level);
  };
  if (forbids(item.item_id)) {
    return true;
  }
  if (ro::sim::ItemIsForged(item)) {
    return false;
  }
  return std::ranges::any_of(item.cards,
                             [&](std::uint32_t card) { return card != 0 && forbids(card); });
}

// LA PLACE QUI RESTE SUR CHAQUE ÉTAGÈRE, sous son plafond.
[[nodiscard]] std::array<int, ro::sim::kArmoryShelfCount> ShelfRoom(const ro::sim::Armory& armory) {
  const std::array<int, ro::sim::kArmoryShelfCount> rows = armory.ShelfRows();
  std::array<int, ro::sim::kArmoryShelfCount> room{};
  for (const ro::sim::ArmoryShelf shelf :
       {ro::sim::ArmoryShelf::kPieces, ro::sim::ArmoryShelf::kCostumes}) {
    const std::size_t rank = ro::sim::ArmoryShelfRank(shelf);
    room[rank] = std::max(0, armory.Capacity(shelf) - rows[rank]);
  }
  return room;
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
  constexpr std::array<CostumeBit, 4> kCostume = {
      {{.bit = kEquipCostumeHeadLow, .place = ro::ui::kArmoryHeadLowPlace},
       {.bit = kEquipCostumeGarment, .place = ro::ui::kArmoryGarmentPlace},
       {.bit = kEquipCostumeHeadTop, .place = ro::ui::kArmoryHeadTopPlace},
       {.bit = kEquipCostumeHeadMid, .place = ro::ui::kArmoryHeadMidPlace}}};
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

bool ArmorySameItem(const InventoryItem& left, const InventoryItem& right) noexcept {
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
    if (at_photo != nullptr && ArmorySameItem(*at_photo, piece.item) &&
        taken.insert(at_photo).second) {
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
      if (ArmorySameItem(item, piece.item) && taken.insert(&item).second) {
        found[rank] = &item;
        break;
      }
    }
  }
  // ENFIN LES PHOTOS DE LA MÊME SORTE : raffiner, sertir une carte ou changer
  // une option refait l'objet à sa place, sans que le serveur refasse la
  // photo. Faute d'un exemplaire identique ailleurs, la place et la sorte
  // disent encore l'exemplaire.
  for (std::size_t rank = 0; rank < pieces.size(); ++rank) {
    const ArmoryPiece& piece = pieces[rank];
    if (piece.where != ArmoryWhere::kOnMe || found[rank] != nullptr) {
      continue;
    }
    const InventoryItem* const at_photo = bag.Find(piece.item.client_slot);
    if (at_photo != nullptr && at_photo->item_id == piece.item.item_id &&
        taken.insert(at_photo).second) {
      found[rank] = at_photo;
    }
  }
  return found;
}

bool ArmoryTakes(const InventoryItem& item) noexcept {
  return ArmoryCandidate(item) && !item.rented();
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

void ArmoryPieceViews::JudgeShelves(std::span<const ArmoryPiece> pieces,
                                    std::span<const InventoryItem* const> in_bag,
                                    std::span<const InventoryItem* const> loose,
                                    const std::array<int, ro::sim::kArmoryShelfCount>& room) {
  shelf_full_slots_.clear();
  returning_slots_.clear();
  // UNE PIÈCE SUR MOI QUI REVIENT garde sa ligne : aucun plafond ne la retient.
  unworn_count_ = static_cast<int>(std::ranges::count_if(in_bag, [](const InventoryItem* item) {
    return item != nullptr && ArmoryTakesUnworn(*item);
  }));
  unworn_costume_slots_.clear();
  for (std::size_t rank = 0; rank < pieces.size(); ++rank) {
    if (in_bag[rank] != nullptr && ArmoryTakesUnworn(*in_bag[rank]) &&
        ro::sim::ArmoryShelfOf(pieces[rank]) == ro::sim::ArmoryShelf::kCostumes) {
      unworn_costume_slots_.push_back(in_bag[rank]->client_slot);
    }
  }
  int costume_room = room[ro::sim::ArmoryShelfRank(ro::sim::ArmoryShelf::kCostumes)];
  // LES PIÈCES SUR MOI QUE LE SAC NE RETROUVE PLUS, par sorte : modifiées
  // ailleurs qu'à leur place, elles ne ressemblent plus à leur photo. Un objet
  // sans ligne de la même sorte en prend une, à tour de rôle.
  std::vector<std::uint32_t> lost_item_ids;
  for (std::size_t rank = 0; rank < pieces.size(); ++rank) {
    if (pieces[rank].where == ArmoryWhere::kOnMe && in_bag[rank] == nullptr) {
      lost_item_ids.push_back(pieces[rank].item.item_id);
    }
  }
  std::array<int, ro::sim::kArmoryShelfCount> unworn_new{};
  for (const InventoryItem* const item : loose) {
    if (const auto lost = std::ranges::find(lost_item_ids, item->item_id);
        lost != lost_item_ids.end() && ArmoryTakes(*item)) {
      lost_item_ids.erase(lost);
      returning_slots_.push_back(item->client_slot);
      if (ArmoryTakesUnworn(*item)) {
        ++unworn_count_;
        if (ro::sim::ArmoryShelfOf(*item) == ro::sim::ArmoryShelf::kCostumes) {
          unworn_costume_slots_.push_back(item->client_slot);
        }
      }
      continue;
    }
    const ro::sim::ArmoryShelf item_shelf = ro::sim::ArmoryShelfOf(*item);
    const std::size_t shelf = ro::sim::ArmoryShelfRank(item_shelf);
    if (room[shelf] == 0 && ArmoryTakes(*item)) {
      shelf_full_slots_.push_back(item->client_slot);
    }
    if (ArmoryTakesUnworn(*item)) {
      ++unworn_new[shelf];
      if (item_shelf == ro::sim::ArmoryShelf::kCostumes && costume_room > 0) {
        --costume_room;
        unworn_costume_slots_.push_back(item->client_slot);
      }
    }
  }
  // UN OBJET NEUF ENTRE TANT QUE SON ÉTAGÈRE A DE LA PLACE ; l'autre étagère
  // se range quand même.
  for (std::size_t shelf = 0; shelf < ro::sim::kArmoryShelfCount; ++shelf) {
    unworn_count_ += std::min(unworn_new[shelf], room[shelf]);
    unworn_left_[shelf] = std::max(0, unworn_new[shelf] - room[shelf]);
  }
  std::ranges::sort(shelf_full_slots_);
  std::ranges::sort(returning_slots_);
  std::ranges::sort(unworn_costume_slots_);
}

bool ArmoryPieceViews::Refresh(const ro::sim::Armory& armory, const ro::sim::Inventory& bag,
                               const ArmoryTables& tables) {
  std::vector<std::uint16_t> equip_switch_slots;
  for (const ro::sim::EquipSwitchPiece& piece : tables.equip_switch) {
    equip_switch_slots.push_back(piece.client_slot);
  }
  Sources now{.pieces = armory.revision(),
              .orders = armory.orders_revision(),
              .bag = bag.revision(),
              .language = ro::core::LanguageSerial(),
              .items = tables.items,
              .option_names = tables.option_names,
              .server_db_known = tables.server_db != nullptr && tables.server_db->known(),
              .trade_rules_known = static_cast<bool>(tables.trade_rules),
              .group_level = tables.group_level,
              .equip_switch_slots = std::move(equip_switch_slots),
              .icons_generation = tables.icons == nullptr ? 0 : tables.icons->generation()};
  if (composed_ && now == sources_) {
    return false;
  }
  sources_ = now;
  composed_ = true;
  ++revision_;
  FollowIcons(tables.icons == nullptr ? 0 : tables.icons->generation());

  const std::span<const ArmoryPiece> pieces = armory.pieces();
  const std::vector<const InventoryItem*> in_bag = ArmoryPiecesInBag(pieces, bag);
  const std::vector<const InventoryItem*> loose = LooseBagItems(bag, in_bag);
  const std::array<int, ro::sim::kArmoryShelfCount> room = ShelfRoom(armory);
  JudgeShelves(pieces, in_bag, loose, room);
  views_.assign(pieces.size(), ro::ui::ArmoryPieceView{});
  bag_views_.assign(loose.size(), ro::ui::ArmoryPieceView{});
  names_.clear();
  card_texts_.clear();
  option_texts_.clear();
  const std::size_t total = pieces.size() + loose.size();
  names_.reserve(total);

  // PREMIER PASSAGE : les textes, et les rangs où chaque vue prend les siens —
  // les pièces, puis les objets du sac.
  // Les cards d'une vue, puis ses enchants, se suivent dans `card_texts_`.
  std::vector<std::size_t> card_starts(total + 1, 0);
  std::vector<std::size_t> enchant_starts(total, 0);
  std::vector<std::size_t> option_starts(total + 1, 0);
  // LA SORTE DE CHAQUE EXEMPLAIRE, par la clé du Storage, sans l'étoile : la
  // fenêtre laisse seules les favorites. Une pièce sur moi se juge sur l'objet
  // que le sac tient, plus frais que la photo.
  std::map<AlikeKey, std::uint32_t> sorts;
  for (std::size_t rank = 0; rank < total; ++rank) {
    const bool of_bag = rank >= pieces.size();
    const InventoryItem& item = of_bag ? *loose[rank - pieces.size()] : pieces[rank].item;
    ro::ui::ArmoryPieceView& view = of_bag ? bag_views_[rank - pieces.size()] : views_[rank];
    const InventoryItem& seen = !of_bag && in_bag[rank] != nullptr ? *in_bag[rank] : item;
    view.alike =
        sorts.try_emplace(AlikeKeyOf(seen, false), static_cast<std::uint32_t>(sorts.size() + 1))
            .first->second;
    names_.push_back(ArmoryPieceName(item, tables));
    card_starts[rank] = card_texts_.size();
    CardsOf(item, tables, card_texts_, enchant_starts[rank], view.free_card_slots);
    option_starts[rank] = option_texts_.size();
    OptionsOf(item, tables, option_texts_);
    view.refine_level = seen.refine_level;
    if (of_bag) {
      ComposeBagItem(item, armory, tables, view);
      view.costume = ro::sim::ArmoryShelfOf(item) == ro::sim::ArmoryShelf::kCostumes;
      view.shelf_full = room[ro::sim::ArmoryShelfRank(ro::sim::ArmoryShelfOf(item))] == 0 &&
                        !std::ranges::binary_search(returning_slots_, item.client_slot);
      continue;
    }

    const ArmoryPiece& piece = pieces[rank];
    view.piece_no = piece.piece_no;
    view.item_id = piece.item.item_id;
    if (icons_read_.contains(piece.item.item_id)) {
      view.icon = ItemIconImage(tables.icons, piece.item.item_id);
    }
    view.family = ArmoryFamilyOf(piece.item.wearable_at);
    view.place = PlaceOf(piece.where);
    view.wearable_here = piece.wearable_here;
    view.costume = piece.costume;
    view.bound = piece.item.bind_on_equip == ro::sim::kItemBoundToOwner;
    view.two_handed = ArmoryTwoHanded(tables.server_db, piece.item.item_id);
    const ArmorySetPlaces places = ArmorySetPlacesOf(piece.item.wearable_at, view.two_handed);
    view.general_places = places.general;
    view.costume_places = places.costume;
    view.holder = armory.HolderName(piece);
    view.parked = piece.parked == ro::sim::ArmoryParked::kStorage ? ro::ui::ArmoryParkedAt::kStorage
                  : piece.parked == ro::sim::ArmoryParked::kCart ? ro::ui::ArmoryParkedAt::kCart
                                                                 : ro::ui::ArmoryParkedAt::kNowhere;
    view.pending = armory.PiecePending(piece.piece_no);
    view.favorite = piece.item.favorite;
    view.favorite_pending = armory.InFlight(ro::sim::ArmoryCommand::kFavorite, piece.piece_no);
    // SUR MOI : le sac dit si elle est portée, si un dépôt de sa place est
    // parti, et son étoile — celle que l'Inventory change sans que la ligne
    // le sache. La photo du serveur ne vaut qu'à défaut.
    if (piece.where == ArmoryWhere::kOnMe) {
      const InventoryItem* const held = in_bag[rank];
      view.lost = held == nullptr;
      view.worn = held != nullptr && held->equipped();
      view.favorite = held != nullptr ? held->favorite : view.favorite;
      view.pending = view.pending || (held != nullptr && armory.BagSlotPending(held->client_slot));
      view.bag_slot = held != nullptr ? held->client_slot : std::uint16_t{0};
    }
  }
  card_starts[total] = card_texts_.size();
  option_starts[total] = option_texts_.size();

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
  for (std::size_t rank = 0; rank < total; ++rank) {
    const bool of_bag = rank >= pieces.size();
    ro::ui::ArmoryPieceView& view = of_bag ? bag_views_[rank - pieces.size()] : views_[rank];
    view.name = names_[rank];
    view.cards = cards.subspan(card_starts[rank], enchant_starts[rank] - card_starts[rank]);
    view.enchants =
        cards.subspan(enchant_starts[rank], card_starts[rank + 1] - enchant_starts[rank]);
    view.options =
        options.subspan(option_starts[rank], option_starts[rank + 1] - option_starts[rank]);
    if (!of_bag) {
      view.set_nos = set_nos.subspan(set_starts[rank], set_starts[rank + 1] - set_starts[rank]);
    }
  }
  return true;
}

void ArmoryPieceViews::ComposeBagItem(const InventoryItem& item, const ro::sim::Armory& armory,
                                      const ArmoryTables& tables, ro::ui::ArmoryPieceView& view) {
  view.bag_item = true;
  view.item_id = item.item_id;
  view.bag_slot = item.client_slot;
  view.place = ArmoryPlace::kOnMe;
  view.worn = item.equipped();
  view.favorite = item.favorite;
  view.icon = ItemIconImage(tables.icons, item.item_id);
  view.family = ArmoryFamilyOf(item.wearable_at);
  view.two_handed = ArmoryTwoHanded(tables.server_db, item.item_id);
  const ArmorySetPlaces places = ArmorySetPlacesOf(item.wearable_at, view.two_handed);
  view.general_places = places.general;
  view.costume_places = places.costume;
  view.pending = armory.BagSlotPending(item.client_slot);
  view.rented = item.rented();
  view.not_storable = StorageForbids(item, tables);
  view.in_equip_switch = std::ranges::contains(tables.equip_switch, item.client_slot,
                                               &ro::sim::EquipSwitchPiece::client_slot);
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
  for (ro::ui::ArmoryPieceView& view : bag_views_) {
    view.icon = {};
  }
}

}  // namespace moonclient
