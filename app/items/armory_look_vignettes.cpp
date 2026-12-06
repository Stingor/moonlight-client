#include "items/armory_look_vignettes.h"

#include <algorithm>
#include <limits>

#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
#include "ro/ui/armory_window.h"

#include "items/armory_mannequin_canvas.h"

namespace moonclient {
namespace {

// L'armurerie d'un seul set, qui ne tient que ce costume à son étage Costume :
// une coiffe à la place de la coiffe haute, une cape à la sienne.
constexpr std::uint16_t kSetNo = 1;
constexpr std::uint32_t kPieceNo = 1;
constexpr std::uint16_t kOnePiece = 1;
constexpr std::uint32_t kCostumeHeadBits =
    ro::sim::kEquipCostumeHeadTop | ro::sim::kEquipCostumeHeadMid | ro::sim::kEquipCostumeHeadLow;

}  // namespace

std::size_t ArmoryLookDirection(const ArmoryLookSprite& look) noexcept {
  return look.slot == ro::ui::ArmoryLookSlot::kGarment && look.sprite != 0
             ? kArmoryLookGarmentDirection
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
  set.places.push_back(ro::sim::ArmorySetPlace{
      .layer = ro::sim::ArmorySetLayer::kCostume,
      .place = garment ? ro::ui::kArmoryGarmentPlace : ro::ui::kArmoryHeadTopPlace,
      .piece_no = kPieceNo});
  ro::sim::Armory armory;
  armory.BeginList(kOnePiece, kOnePiece, kOnePiece, {});
  armory.ReceiveListChunk(std::span(&piece, 1));
  armory.EndList(kOnePiece);
  armory.ReceiveSetList(kOnePiece, {set});
  const ro::sim::ArmorySet* const held = armory.FindSet(kSetNo);
  return held != nullptr ? ArmoryMannequinLook(*held, armory, body) : body;
}

void ArmoryLookVignettes::Refresh(const ro::render::ActorLook* body, bool tab_drawn,
                                  std::span<const ArmoryLookSprite> drawn, std::uint32_t now_ms) {
  animated_ = 0;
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
  // L'IMAGE DE CET INSTANT pour les pantins animés posés, chacun sur son
  // horloge décalée, à tour de rôle et dans la limite de l'image.
  const std::size_t count = shelves_.size();
  std::size_t step = 0;
  for (; step < count && animated_ < kAnimatedRepaintsPerFrame; ++step) {
    Shelf& shelf = shelves_[(animation_turn_ + step) % count];
    if (shelf.seen_frame != frame_ || !Alive(shelf) || !shelf.canvas->animated()) {
      continue;
    }
    const std::uint32_t loop_ms = shelf.canvas->loop_ms();
    if (loop_ms == 0) {
      continue;
    }
    // Sur 64 bits : le décalage ne reboucle pas avec l'horloge.
    const std::uint64_t shifted_ms =
        std::uint64_t{now_ms} + std::uint64_t{shelf.look.sprite} * kAnimationPhaseMsPerSprite;
    const auto phase_ms = static_cast<std::uint32_t>(shifted_ms % loop_ms);
    const ro::ui::SkinImage image = shelf.canvas->Animate(static_cast<float>(phase_ms));
    if (!image.usable()) {
      continue;
    }
    if (image.id != shelf.image.id) {
      ++animated_;
    }
    shelf.image = image;
  }
  animation_turn_ = count == 0 ? 0 : (animation_turn_ + step) % count;
  std::size_t budget = kPaintsPerFrame;
  for (const ArmoryLookSprite& look : drawn) {
    if (budget == 0) {
      break;
    }
    // À REPEINDRE : jamais peint, peint sur un autre corps, ou animé sur la
    // toile d'un atelier parti.
    if (const Shelf* const shelf = Find(look);
        shelf != nullptr && SameArmoryMannequinLook(shelf->body, *body) &&
        (Alive(*shelf) || shelf->canvas == nullptr || !shelf->canvas->animated())) {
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
    shelf.studio_no = studios_;
    shelf.image = shelf.canvas != nullptr ? shelf.canvas->Paint(ArmoryLookAppearance(look, *body))
                                          : ro::ui::SkinImage{};
    shelf.framing =
        shelf.canvas != nullptr ? shelf.canvas->framing() : ro::render::VignetteFraming{};
    ++paints_;
    --budget;
  }
  Evict();
}

ro::ui::SkinImage ArmoryLookVignettes::ImageOf(const ArmoryLookSprite& look) const noexcept {
  const Shelf* const shelf = Find(look);
  return shelf != nullptr ? shelf->image : ro::ui::SkinImage{};
}

ro::render::VignetteFraming ArmoryLookVignettes::FramingOf(
    const ArmoryLookSprite& look) const noexcept {
  const Shelf* const shelf = Find(look);
  return shelf != nullptr ? shelf->framing : ro::render::VignetteFraming{};
}

bool ArmoryLookVignettes::Alive(const Shelf& shelf) const noexcept {
  return shelf.canvas != nullptr && studio_ != nullptr && shelf.studio_no == studios_;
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
