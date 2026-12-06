#include "items/armory_look_views.h"

#include <algorithm>
#include <optional>
#include <string_view>

#include "game/skin_image_of.h"

namespace moonclient {

namespace {

// Le préfixe que l'album retire du nom : l'onglet dit déjà qu'on est dans les
// costumes.
constexpr std::string_view kCostumePrefix = "Costume ";

}  // namespace

ArmoryLookSprite ArmoryLookSpriteOf(const ro::sim::ArmoryLook& look) noexcept {
  // Le corps seul est le même pour une coiffe et pour une cape.
  return ArmoryLookSprite{.slot = look.garment && look.sprite != 0
                                      ? ro::ui::ArmoryLookSlot::kGarment
                                      : ro::ui::ArmoryLookSlot::kHead,
                          .sprite = look.sprite};
}

ro::sim::HatEffectId ArmoryLookEffectOf(std::uint32_t item_id, const ArmoryTables& tables) {
  if (tables.hat_effects == nullptr) {
    return 0;
  }
  const std::int16_t ordinal = tables.hat_effects->OrdinalOf(item_id);
  return ordinal > 0 ? static_cast<ro::sim::HatEffectId>(ordinal) : ro::sim::HatEffectId{0};
}

ArmoryItemSprite ArmoryItemSpriteOf(const ArmoryTables& tables) {
  return [server_db = tables.server_db, items = tables.items](std::uint32_t item_id) {
    if (server_db != nullptr) {
      if (const ro::vfs::ServerItem* const item = server_db->FindItem(item_id); item != nullptr) {
        return item->view;
      }
    }
    return items != nullptr ? std::uint32_t{items->ViewOf(item_id)} : std::uint32_t{0};
  };
}

std::string ArmoryLookName(std::uint32_t item_id, const ArmoryTables& tables) {
  if (tables.items != nullptr) {
    if (const ro::vfs::ItemEntry* entry = tables.items->Find(item_id);
        entry != nullptr && !entry->name.empty()) {
      std::string_view name = entry->name;
      if (name.size() > kCostumePrefix.size() && name.starts_with(kCostumePrefix)) {
        name.remove_prefix(kCostumePrefix.size());
      }
      return std::string(name);
    }
  }
  return "#" + std::to_string(item_id);
}

void ArmoryLookViews::Refresh(const ro::sim::ArmoryLooks& looks, const ArmoryTables& tables) {
  const std::uint32_t hat_revision =
      tables.hat_effects != nullptr ? tables.hat_effects->revision() : 0;
  if (composed_ && looks.revision() == seen_list_revision_ && tables.items == seen_items_ &&
      tables.hat_effects == seen_hat_effects_ && hat_revision == seen_hat_revision_) {
    return;
  }
  composed_ = true;
  seen_list_revision_ = looks.revision();
  seen_items_ = tables.items;
  seen_hat_effects_ = tables.hat_effects;
  seen_hat_revision_ = hat_revision;
  ++revision_;
  FollowIcons(tables.icons == nullptr ? 0 : tables.icons->generation());

  const std::span<const ro::sim::ArmoryLook> list = looks.looks();
  // LES NOMS D'ABORD, entiers : les vues les désignent, et un vecteur qui
  // grandirait encore les déplacerait.
  names_.clear();
  names_.reserve(list.size());
  for (const ro::sim::ArmoryLook& look : list) {
    names_.push_back(ArmoryLookName(look.item_id, tables));
  }
  views_.clear();
  views_.reserve(list.size());
  sprites_.clear();
  sprites_.reserve(list.size());
  dressed_.clear();
  icon_cursor_ = 0;
  for (std::size_t rank = 0; rank < list.size(); ++rank) {
    const ro::sim::ArmoryLook& look = list[rank];
    const ArmoryLookSprite sprite = ArmoryLookSpriteOf(look);
    ro::ui::ArmoryLookView& view = views_.emplace_back();
    view.item_id = look.item_id;
    view.name = names_[rank];
    view.slot = look.garment ? ro::ui::ArmoryLookSlot::kGarment : ro::ui::ArmoryLookSlot::kHead;
    view.acquired = look.acquired;
    view.has_sprite = look.sprite != 0;
    view.has_effect = ArmoryLookEffectOf(look.item_id, tables) != 0;
    if (!view.has_sprite && icons_read_.contains(look.item_id)) {
      view.icon = ItemIconImage(tables.icons, look.item_id);
    }
    sprites_.push_back(sprite);
  }
}

void ArmoryLookViews::Dress(const ArmoryLookVignettes& vignettes, const ArmoryLookEffects& effects,
                            std::span<const std::uint32_t> drawn, const ArmoryIcons& icons) {
  for (const std::size_t rank : dressed_) {
    views_[rank].vignette = {};
    views_[rank].effect = {};
  }
  dressed_.clear();
  for (const std::uint32_t item_id : drawn) {
    const auto view =
        std::ranges::lower_bound(views_, item_id, {}, &ro::ui::ArmoryLookView::item_id);
    if (view == views_.end() || view->item_id != item_id ||
        !(view->has_sprite || view->has_effect)) {
      continue;
    }
    const auto rank = static_cast<std::size_t>(view - views_.begin());
    view->vignette = vignettes.ImageOf(sprites_[rank]);
    view->effect = effects.OverlayOf(item_id);
    dressed_.push_back(rank);
  }

  FollowIcons(icons.generation);
  if (!icons.read) {
    return;
  }
  std::size_t budget = kIconsPerFrame;
  for (; icon_cursor_ < views_.size() && budget > 0; ++icon_cursor_) {
    ro::ui::ArmoryLookView& view = views_[icon_cursor_];
    if (view.has_sprite || view.icon.usable()) {
      continue;
    }
    view.icon = icons.read(view.item_id);
    icons_read_.insert(view.item_id);
    --budget;
  }
}

void ArmoryLookViews::FollowIcons(std::uint64_t icons_generation) {
  if (icons_generation == icons_generation_) {
    return;
  }
  icons_generation_ = icons_generation;
  icons_read_.clear();
  for (ro::ui::ArmoryLookView& view : views_) {
    view.icon = {};
  }
  icon_cursor_ = 0;
}

void ArmoryLookViews::JoinPieces(const ro::sim::ArmoryLooks& looks,
                                 std::span<const ro::ui::ArmoryPieceView> pieces,
                                 std::uint32_t pieces_revision, const ArmoryItemSprite& sprite_of) {
  if (joined_ && joined_revision_ == revision_ && joined_pieces_revision_ == pieces_revision) {
    return;
  }
  joined_ = true;
  joined_revision_ = revision_;
  joined_pieces_revision_ = pieces_revision;

  const std::span<const ro::sim::ArmoryLook> list = looks.looks();
  const std::vector<std::optional<std::size_t>> found =
      list.size() == views_.size() ? ArmoryLookPiecesOf(list, pieces, sprite_of)
                                   : std::vector<std::optional<std::size_t>>(views_.size());
  // LES NOMS D'ABORD, entiers : les vues les désignent.
  piece_names_.assign(views_.size(), std::string());
  piece_holders_.assign(views_.size(), std::string());
  for (std::size_t rank = 0; rank < views_.size(); ++rank) {
    if (found[rank].has_value()) {
      const ro::ui::ArmoryPieceView& piece = pieces[*found[rank]];
      piece_names_[rank] = piece.name;
      piece_holders_[rank] = piece.holder;
    }
  }
  for (std::size_t rank = 0; rank < views_.size(); ++rank) {
    ro::ui::ArmoryLookView& view = views_[rank];
    view.piece_where = ro::ui::ArmoryLookPieceWhere::kNone;
    view.piece_name = piece_names_[rank];
    view.piece_holder = piece_holders_[rank];
    if (!found[rank].has_value()) {
      continue;
    }
    switch (pieces[*found[rank]].place) {
      case ro::ui::ArmoryPlace::kStored:
        view.piece_where = ro::ui::ArmoryLookPieceWhere::kStored;
        break;
      case ro::ui::ArmoryPlace::kOnMe:
        view.piece_where = ro::ui::ArmoryLookPieceWhere::kOnMe;
        break;
      case ro::ui::ArmoryPlace::kElsewhere:
        view.piece_where = ro::ui::ArmoryLookPieceWhere::kElsewhere;
        break;
    }
  }
}

void ArmoryLookViews::Forget() {
  views_.clear();
  piece_names_.clear();
  piece_holders_.clear();
  joined_ = false;
  names_.clear();
  sprites_.clear();
  dressed_.clear();
  icon_cursor_ = 0;
  composed_ = false;
  ++revision_;
}

}  // namespace moonclient
