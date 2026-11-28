#include "ro/render/item_icons.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ro/formats/bmp.h"
#include "ro/formats/icon_tint.h"
#include "ro/formats/image.h"

namespace ro::render {

ItemIcons::ItemIcons(vfs::Vfs& vfs, const vfs::ItemTable& items,
                     const vfs::CardIllustrations* cards)
    : vfs_(&vfs), items_(&items), cards_(cards) {}

namespace {

// Lit un bitmap du jeu, transparence posée ; vide quand il manque.
// `on_paper` : une illustration de collection, peinte sur du papier blanc ; son
// fond se détoure, pour qu'elle se pose sur n'importe quel panneau. `tint` :
// la couleur posée sur l'image, après sa transparence.
std::optional<formats::Image> ReadImage(vfs::Vfs& vfs, const std::string& path, bool on_paper,
                                        formats::IconTint tint = formats::IconTint::kNone) {
  if (path.empty()) {
    return std::nullopt;
  }
  auto bytes = vfs.ReadRaw(path);
  if (!bytes) {
    return std::nullopt;
  }
  auto image = formats::DecodeBmp(*bytes);
  if (!image) {
    return std::nullopt;
  }
  // Les bitmaps du client n'ont aucun canal alpha : le magenta pur EST leur
  // transparence, et c'est antérieur à l'alpha.
  formats::ApplyMagentaColorKey(*image);
  if (on_paper) {
    formats::MattePaperBackground(*image);
  }
  formats::ApplyIconTint(*image, tint);
  return std::move(*image);
}

// Charge un bitmap du jeu dans une texture, ou laisse la case vide.
// `greyed` : l'image éteinte en niveaux de gris, après sa teinte.
void LoadInto(vfs::Vfs& vfs, const std::string& path, IconTexture& into, bool on_paper = false,
              formats::IconTint tint = formats::IconTint::kNone, bool greyed = false) {
  auto image = ReadImage(vfs, path, on_paper, tint);
  if (!image) {
    return;
  }
  if (greyed) {
    formats::ApplyIconGreyscale(*image);
  }
  // ⚠ AU PLUS PROCHE, comme le client : le bitmap fait vingt-quatre pixels dans
  // une case de trente-deux. Interpolée, l'icône se ramollit visiblement.
  auto texture = GlTexture::Upload(*image, GlTexture::Filtering::kPixelArt);
  if (!texture) {
    return;
  }
  into.texture = std::move(*texture);
  into.width_px = image->width;
  into.height_px = image->height;
}

}  // namespace

const IconTexture& ItemIcons::GetCardIllustration(std::uint32_t item_id) {
  const auto known = illustrations_.find(item_id);
  if (known != illustrations_.end()) {
    return known->second;
  }
  IconTexture& art = illustrations_[item_id];
  if (vfs_ == nullptr || cards_ == nullptr) {
    return art;
  }
  LoadInto(*vfs_, CardIllustrationPath(*cards_, item_id), art);
  return art;
}

const IconTexture& ItemIcons::GetCollection(std::uint32_t item_id) {
  const auto known = collections_.find(item_id);
  if (known != collections_.end()) {
    return known->second;
  }
  IconTexture& art = collections_[item_id];
  if (vfs_ == nullptr || items_ == nullptr) {
    return art;
  }
  LoadInto(*vfs_, ItemCollectionPath(*items_, item_id), art, /*on_paper=*/true);
  return art;
}

ItemIcons::DescriptionPicture ItemIcons::GetDescriptionPicture(std::uint32_t item_id) {
  const IconTexture& drawn = GetCardIllustration(item_id);
  if (drawn.usable()) {
    return DescriptionPicture{.texture = &drawn, .card = true};
  }
  const IconTexture& art = GetCollection(item_id);
  const IconTexture& shown = art.usable() ? art : Get(item_id);
  return DescriptionPicture{.texture = shown.usable() ? &shown : nullptr, .card = false};
}

std::optional<formats::Image> ItemIcons::ReadCollection(std::uint32_t item_id) {
  if (vfs_ == nullptr || items_ == nullptr) {
    return std::nullopt;
  }
  return ReadImage(*vfs_, ItemCollectionPath(*items_, item_id), /*on_paper=*/true);
}

const std::vector<std::uint32_t>& ItemIcons::CollectionItems() {
  if (!collection_items_.has_value()) {
    collection_items_ = (vfs_ == nullptr || items_ == nullptr)
                            ? std::vector<std::uint32_t>()
                            : ItemsWithCollection(*vfs_, *items_);
  }
  return *collection_items_;
}

void ItemIcons::Clear() {
  loaded_.clear();
  greyed_.clear();
  collections_.clear();
  illustrations_.clear();
  previews_.clear();
  collection_previews_.clear();
  ++generation_;
}

const IconTexture& ItemIcons::Preview(const std::string& resource, formats::IconTint tint) {
  auto key = std::make_pair(resource, tint);
  const auto known = previews_.find(key);
  if (known != previews_.end()) {
    return known->second;
  }
  if (previews_.size() >= kPreviewMost) {
    previews_.clear();
  }
  IconTexture& icon = previews_[std::move(key)];
  if (vfs_ != nullptr) {
    LoadInto(*vfs_, ItemIconPathOfResource(resource), icon, /*on_paper=*/false, tint);
  }
  return icon;
}

const IconTexture& ItemIcons::PreviewCollection(const std::string& resource) {
  const auto known = collection_previews_.find(resource);
  if (known != collection_previews_.end()) {
    return known->second;
  }
  if (collection_previews_.size() >= kPreviewMost) {
    collection_previews_.clear();
  }
  IconTexture& art = collection_previews_[resource];
  if (vfs_ != nullptr) {
    LoadInto(*vfs_, ItemCollectionPathOfResource(resource), art, /*on_paper=*/true);
  }
  return art;
}

const IconTexture& ItemIcons::Get(std::uint32_t item_id) { return Icon(item_id, /*greyed=*/false); }

const IconTexture& ItemIcons::GetGreyed(std::uint32_t item_id) {
  return Icon(item_id, /*greyed=*/true);
}

const IconTexture& ItemIcons::Icon(std::uint32_t item_id, bool greyed) {
  auto& cache = greyed ? greyed_ : loaded_;
  const auto known = cache.find(item_id);
  if (known != cache.end()) {
    return known->second;
  }
  // ⚠ LA CASE SE POSE D'ABORD, ET VIDE. C'est elle qui retient l'absence : sans
  // cela, une icône manquante se redemanderait à chaque image.
  IconTexture& icon = cache[item_id];
  if (vfs_ == nullptr || items_ == nullptr) {
    return icon;
  }
  const vfs::ItemEntry* const entry = items_->Find(item_id);
  LoadInto(*vfs_, ItemIconPath(*items_, item_id), icon, /*on_paper=*/false,
           entry != nullptr ? entry->tint : formats::IconTint::kNone, greyed);
  return icon;
}

}  // namespace ro::render
