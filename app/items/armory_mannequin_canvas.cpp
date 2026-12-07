#include "items/armory_mannequin_canvas.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <imgui.h>

#include "ro/formats/act.h"
#include "ro/render/actor_layers.h"
#include "ro/render/sprite_frame.h"
#include "ro/render/sprite_vignette.h"
#include "ro/ui/armory_window.h"

namespace moonclient {
namespace {

class VignetteMannequinCanvas final : public ArmoryMannequinCanvas {
 public:
  VignetteMannequinCanvas(ro::render::ActorWardrobe& wardrobe, std::size_t direction)
      : wardrobe_(&wardrobe), vignette_(wardrobe), direction_(direction) {}

  [[nodiscard]] ro::ui::SkinImage Paint(const ro::render::ActorLook& look) override {
    const ro::render::ActorOutfit* const outfit = wardrobe_->OutfitFor(look);
    pose_ = outfit != nullptr ? ArmoryMannequinPose(*outfit, look, direction_)
                              : ArmoryMannequinPose(look, direction_);
    const ro::ui::SkinImage image = Draw();
    loop_ms_ = outfit == nullptr ? 0 : ArmoryMannequinLoopMs(outfit->OwnClocks(pose_->animation));
    animated_ = image.usable() && loop_ms_ != 0;
    return image;
  }

  [[nodiscard]] ro::ui::SkinImage Animate(float elapsed_ms) override {
    if (!pose_.has_value() || !animated_) {
      return {};
    }
    pose_->elapsed_ms = elapsed_ms;
    return Draw();
  }

  [[nodiscard]] bool animated() const noexcept override { return animated_; }
  [[nodiscard]] std::uint32_t loop_ms() const noexcept override { return loop_ms_; }

  [[nodiscard]] ro::render::VignetteFraming framing() const noexcept override {
    return vignette_.framing();
  }

 private:
  [[nodiscard]] ro::ui::SkinImage Draw() {
    const ro::render::IconTexture& drawn = vignette_.Get(*pose_);
    if (!drawn.usable()) {
      return {};
    }
    return ro::ui::SkinImage{.id = static_cast<ImTextureID>(drawn.texture.name()),
                             .width = ro::ui::kArmoryMannequinWidthPixels,
                             .height = ro::ui::kArmoryMannequinHeightPixels};
  }

  ro::render::ActorWardrobe* wardrobe_;
  ro::render::ActorVignette vignette_;
  std::size_t direction_ = kArmoryMannequinFacing;
  // La pose peinte en dernier, que l'animation reprend.
  std::optional<ro::render::ActorVignette::Pose> pose_;
  bool animated_ = false;
  std::uint32_t loop_ms_ = 0;
};

[[nodiscard]] bool WornPart(ro::render::ActorPart part) noexcept {
  return part == ro::render::ActorPart::kHeadgearLow ||
         part == ro::render::ActorPart::kHeadgearMiddle ||
         part == ro::render::ActorPart::kHeadgearTop || part == ro::render::ActorPart::kGarment;
}

}  // namespace

bool ArmoryPieceShows(const ro::render::ActorPiece& piece, std::size_t animation,
                      std::size_t direction) {
  if (piece.sprite == nullptr || piece.animation == nullptr) {
    return false;
  }
  const std::size_t action = ro::render::ActionIndex(animation, direction);
  if (action >= piece.animation->actions().size()) {
    return false;
  }
  const std::size_t frames = piece.animation->actions()[action].frames.size();
  constexpr std::size_t kAlpha = 3;
  for (std::size_t frame = 0; frame < frames; ++frame) {
    const std::vector<ro::render::SpriteQuad> quads = ro::render::BuildFrameQuads(
        *piece.sprite, *piece.animation, action, frame, /*apply_rotation=*/false);
    if (std::ranges::any_of(
            quads, [](const ro::render::SpriteQuad& quad) { return quad.tint[kAlpha] != 0; })) {
      return true;
    }
  }
  return false;
}

std::size_t ArmoryMannequinShownAnimation(const ro::render::ActorOutfit& outfit,
                                          std::size_t animation, std::size_t direction) {
  for (const std::size_t fallback : kArmoryMannequinFallbackAnimations) {
    if (std::ranges::any_of(
            outfit.pieces(), [animation, fallback, direction](const ro::render::ActorPiece& piece) {
              return WornPart(piece.part) && !ArmoryPieceShows(piece, animation, direction) &&
                     ArmoryPieceShows(piece, fallback, direction);
            })) {
      return fallback;
    }
  }
  return animation;
}

ro::render::ActorVignette::Pose ArmoryMannequinPose(const ro::render::ActorOutfit& outfit,
                                                    const ro::render::ActorLook& look,
                                                    std::size_t direction) {
  ro::render::ActorVignette::Pose pose = ArmoryMannequinPose(look, direction);
  pose.animation = ArmoryMannequinShownAnimation(outfit, pose.animation, direction);
  if (pose.animation == ro::render::kAnimationDie) {
    pose.held_frame = outfit.BodyActionFrameCount(pose.animation, direction) - 1;
  }
  return pose;
}

ro::render::ActorVignette::Pose ArmoryMannequinPose(const ro::render::ActorLook& look,
                                                    std::size_t direction) {
  ro::render::ActorVignette::Pose pose;
  pose.look = look;
  // 🔴 LE JEU NE MONTRE L'ARME ET LE BOUCLIER QU'EN GARDE : au repos, ni l'un ni
  // l'autre ne se dessine. Un set qui tient quelque chose en main se montre donc
  // en garde, les autres au repos.
  const bool holds = look.weapon != 0 || look.shield != 0;
  pose.animation = holds ? ro::render::kAnimationReady : ro::render::kAnimationIdle;
  pose.direction = direction;
  pose.animated = false;
  pose.held_frame = 0;
  pose.box.width = static_cast<std::int32_t>(ro::ui::kArmoryMannequinWidthPixels);
  pose.box.height = static_cast<std::int32_t>(ro::ui::kArmoryMannequinHeightPixels);
  pose.box.scale = 1.0F;
  return pose;
}

ro::formats::Image DrawArmoryMannequin(ro::render::ActorWardrobe& wardrobe,
                                       const ro::render::ActorLook& look, std::size_t direction) {
  // ⚠ LE MÊME CHEMIN QUE `ActorVignette::Get` pour une pose figée en pied :
  // l'enveloppe de l'animation, le cadrage de la boîte, l'image imposée.
  ro::render::ActorOutfit* const outfit = wardrobe.OutfitFor(look);
  if (outfit == nullptr) {
    return {};
  }
  const ro::render::ActorVignette::Pose pose = ArmoryMannequinPose(*outfit, look, direction);
  const ro::render::OutfitSpan span = ro::render::MeasureOutfitSpan(*outfit, pose.animation);
  const ro::render::VignetteFraming framing = ro::render::FrameVignette(span, pose.box);
  const ro::render::ComposedActor& composed = outfit->Composed(
      pose.animation, pose.direction, pose.elapsed_ms, /*loop=*/true, pose.held_frame);
  return ro::render::DrawVignette(composed, pose.box, framing);
}

std::unique_ptr<ArmoryMannequinCanvas> MakeVignetteMannequinCanvas(
    ro::render::ActorWardrobe& wardrobe, std::size_t direction) {
  return std::make_unique<VignetteMannequinCanvas>(wardrobe, direction);
}

}  // namespace moonclient
