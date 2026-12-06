#include "items/armory_look_vignettes.h"

#include <algorithm>
#include <limits>

#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"

#include "items/armory_mannequin_canvas.h"

namespace moonclient {
namespace {

// L'armurerie d'un seul set, qui ne tient que ce costume à son étage Costume :
// une coiffe à la place de la coiffe haute, une cape à la sienne.
constexpr std::uint16_t kSetNo = 1;
constexpr std::uint32_t kPieceNo = 1;
constexpr std::uint16_t kOnePiece = 1;
constexpr std::uint8_t kHeadTopPlace = 8;
constexpr std::uint8_t kGarmentPlace = 2;
constexpr std::uint32_t kCostumeHeadBits =
    ro::sim::kEquipCostumeHeadTop | ro::sim::kEquipCostumeHeadMid | ro::sim::kEquipCostumeHeadLow;

}  // namespace

std::size_t ArmoryLookDirection(const ArmoryLookSprite& look) noexcept {
  return look.slot == ro::ui::ArmoryLookSlot::kGarment ? kArmoryLookGarmentDirection
                                                       : kArmoryMannequinFacing;
}

ro::render::ActorLook ArmoryLookAppearance(const ArmoryLookSprite& look,
                                           ro::render::ActorLook body) {
  if (look.sprite == 0) {
    return body;
  }
  const bool garment = look.slot == ro::ui::ArmoryLookSlot::kGarment;
  ro::sim::ArmoryPiece piece;
  piece.piece_no = kPieceNo;
  piece.item.amount = 1;
  piece.item.identified = true;
  piece.item.wearable_at = garment ? ro::sim::kEquipCostumeGarment : kCostumeHeadBits;
  piece.item.view_id = look.sprite;
  ro::sim::ArmorySet set;
  set.set_no = kSetNo;
  set.places.push_back(ro::sim::ArmorySetPlace{.layer = ro::sim::ArmorySetLayer::kCostume,
                                               .place = garment ? kGarmentPlace : kHeadTopPlace,
                                               .piece_no = kPieceNo});
  ro::sim::Armory armory;
  armory.BeginList(kOnePiece, kOnePiece, {});
  armory.ReceiveListChunk(std::span(&piece, 1));
  armory.EndList(kOnePiece);
  armory.ReceiveSetList(kOnePiece, {set});
  const ro::sim::ArmorySet* const held = armory.FindSet(kSetNo);
  return held != nullptr ? ArmoryMannequinLook(*held, armory, body) : body;
}

void ArmoryLookVignettes::Refresh(const ro::render::ActorLook* body, bool tab_drawn,
                                  std::span<const ArmoryLookSprite> drawn) {
  if (body == nullptr) {
    Release();
    return;
  }
  if (!tab_drawn) {
    return;
  }
  ++frame_;
  for (const ArmoryLookSprite& look : drawn) {
    if (Shelf* const shelf = Find(look); shelf != nullptr) {
      shelf->seen_frame = frame_;
    }
  }
  std::size_t budget = kPaintsPerFrame;
  for (const ArmoryLookSprite& look : drawn) {
    if (budget == 0) {
      break;
    }
    if (look.sprite == 0) {
      continue;
    }
    if (const Shelf* const shelf = Find(look);
        shelf != nullptr && SameArmoryMannequinLook(shelf->body, *body)) {
      continue;
    }
    if (studio_ != nullptr && studio_paints_ >= kPaintsPerStudio) {
      // L'ATELIER USÉ PART SEUL : cette image ne peint pas.
      studio_.reset();
      studio_paints_ = 0;
      break;
    }
    Shelf& shelf = Place(look);
    shelf.body = *body;
    shelf.seen_frame = frame_;
    shelf.canvas = MakeCanvas(look);
    shelf.image = shelf.canvas != nullptr ? shelf.canvas->Paint(ArmoryLookAppearance(look, *body))
                                          : ro::ui::SkinImage{};
    ++paints_;
    --budget;
  }
  Evict();
}

ro::ui::SkinImage ArmoryLookVignettes::ImageOf(const ArmoryLookSprite& look) const noexcept {
  const Shelf* const shelf = Find(look);
  return shelf != nullptr ? shelf->image : ro::ui::SkinImage{};
}

ArmoryLookVignettes::Shelf* ArmoryLookVignettes::Find(const ArmoryLookSprite& look) noexcept {
  const auto at = std::ranges::find(shelves_, look, &Shelf::look);
  return at != shelves_.end() ? &*at : nullptr;
}

const ArmoryLookVignettes::Shelf* ArmoryLookVignettes::Find(
    const ArmoryLookSprite& look) const noexcept {
  const auto at = std::ranges::find(shelves_, look, &Shelf::look);
  return at != shelves_.end() ? &*at : nullptr;
}

ArmoryLookVignettes::Shelf& ArmoryLookVignettes::Place(const ArmoryLookSprite& look) {
  if (Shelf* const shelf = Find(look); shelf != nullptr) {
    return *shelf;
  }
  Shelf& shelf = shelves_.emplace_back();
  shelf.look = look;
  return shelf;
}

std::unique_ptr<ArmoryMannequinCanvas> ArmoryLookVignettes::MakeCanvas(
    const ArmoryLookSprite& look) {
  if (studio_ == nullptr) {
    // L'ancien atelier est déjà parti, à une image à lui : deux garde-robes
    // pleines à la fois doubleraient le pire.
    studio_paints_ = 0;
    studio_ = make_ ? make_() : nullptr;
    if (studio_ == nullptr) {
      return nullptr;
    }
    ++studios_;
  }
  ++studio_paints_;
  return studio_->MakeCanvas(ArmoryLookDirection(look));
}

void ArmoryLookVignettes::Release() noexcept {
  shelves_.clear();
  studio_.reset();
  studio_paints_ = 0;
}

void ArmoryLookVignettes::Evict() {
  while (shelves_.size() > kMostHeld) {
    // La plus ancienne qui ne s'est pas posée à cette image.
    auto oldest = shelves_.end();
    std::uint64_t oldest_frame = std::numeric_limits<std::uint64_t>::max();
    for (auto at = shelves_.begin(); at != shelves_.end(); ++at) {
      if (at->seen_frame < frame_ && at->seen_frame < oldest_frame) {
        oldest = at;
        oldest_frame = at->seen_frame;
      }
    }
    if (oldest == shelves_.end()) {
      return;
    }
    shelves_.erase(oldest);
  }
}

}  // namespace moonclient
