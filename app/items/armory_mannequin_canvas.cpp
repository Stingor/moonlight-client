#include "items/armory_mannequin_canvas.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <imgui.h>

#include <glm/glm.hpp>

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
    ro::render::ActorOutfit* const outfit = wardrobe_->OutfitFor(look);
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

// La boîte d'un mannequin, à l'échelle un.
[[nodiscard]] ro::render::VignetteBox MannequinBox() noexcept {
  ro::render::VignetteBox box;
  box.width = static_cast<std::int32_t>(ro::ui::kArmoryMannequinWidthPixels);
  box.height = static_cast<std::int32_t>(ro::ui::kArmoryMannequinHeightPixels);
  box.scale = 1.0F;
  return box;
}

// L'image où le mannequin se tient dans `animation` : zéro, le regard droit,
// sauf mort, où c'est la dernière image du corps, à terre.
[[nodiscard]] std::size_t HeldFrame(const ro::render::ActorOutfit& outfit, std::size_t animation,
                                    std::size_t direction) {
  return animation == ro::render::kAnimationDie
             ? outfit.BodyActionFrameCount(animation, direction) - 1
             : 0;
}

// LE RECTANGLE QUI ENFERME UN QUAD, en pixels de sprite.
struct QuadBounds {
  glm::vec2 low{0.0F};
  glm::vec2 high{0.0F};

  [[nodiscard]] bool Encloses(const QuadBounds& inner) const noexcept {
    return low.x <= inner.low.x && low.y <= inner.low.y && high.x >= inner.high.x &&
           high.y >= inner.high.y;
  }
};

[[nodiscard]] QuadBounds BoundsOf(const ro::render::SpriteQuad& quad) noexcept {
  QuadBounds bounds{.low = quad.corners[0], .high = quad.corners[0]};
  for (const glm::vec2& corner : quad.corners) {
    bounds.low = glm::min(bounds.low, corner);
    bounds.high = glm::max(bounds.high, corner);
  }
  return bounds;
}

// CHAQUE QUAD DE `part` TOMBE-T-IL TOUT ENTIER sous le rectangle d'un quad
// d'une autre partie, dessiné après lui ? Sinon, une part de la pièce reste
// à découvert, et elle se voit sans qu'il faille peindre la vue. Une pièce
// sans quad dans cette image est « couverte » : rien d'elle ne se montre.
[[nodiscard]] bool PartMayBeCovered(const ro::render::ComposedActor& composed,
                                    ro::render::ActorPart part) {
  constexpr std::size_t kAlpha = 3;
  const auto part_of = [&composed](std::size_t quad) {
    return quad < composed.parts.size() ? composed.parts[quad] : ro::render::ActorPart::kBody;
  };
  for (std::size_t quad = 0; quad < composed.quads.size(); ++quad) {
    if (part_of(quad) != part || composed.quads[quad].tint[kAlpha] == 0) {
      continue;
    }
    const QuadBounds bounds = BoundsOf(composed.quads[quad]);
    bool covered = false;
    for (std::size_t front = quad + 1; front < composed.quads.size() && !covered; ++front) {
      covered = part_of(front) != part && composed.quads[front].tint[kAlpha] != 0 &&
                BoundsOf(composed.quads[front]).Encloses(bounds);
    }
    if (!covered) {
      return false;
    }
  }
  return true;
}

// CE QUE `outfit` MONTRE DE `piece` dans la vue, telle que la boîte du
// mannequin la peint : un calque qui se dessine, et au moins un pixel que la
// pièce change — un ruban noué derrière la tête a un calque de trois quarts
// face, mais la tête le couvre.
//
// 🔴 LE CAS COURANT NE PEINT RIEN : une pièce dont un quad déborde de tout ce
// qui est dessiné après elle se voit. Seule une pièce que des quads
// recouvrent tout entière fait peindre la vue, avec et sans elle.
[[nodiscard]] bool PieceSeen(ro::render::ActorOutfit& outfit, const ro::render::ActorPiece& piece,
                             const ArmoryMannequinView& view) {
  if (!ArmoryPieceShows(piece, view.animation, view.direction)) {
    return false;
  }
  if (!PartMayBeCovered(
          outfit.Composed(view.animation, view.direction, /*elapsed_ms=*/0.0F,
                          /*loop=*/true, HeldFrame(outfit, view.animation, view.direction)),
          piece.part)) {
    return true;
  }
  const ro::render::VignetteBox box = MannequinBox();
  const ro::render::VignetteFraming framing =
      ro::render::FrameVignette(ro::render::MeasureOutfitSpan(outfit, view.animation), box);
  const ro::render::ComposedActor dressed =
      outfit.Composed(view.animation, view.direction, /*elapsed_ms=*/0.0F, /*loop=*/true,
                      HeldFrame(outfit, view.animation, view.direction));
  ro::render::ComposedActor undressed = dressed;
  undressed.quads.clear();
  undressed.sources.clear();
  undressed.parts.clear();
  for (std::size_t quad = 0; quad < dressed.quads.size(); ++quad) {
    if (quad < dressed.parts.size() && dressed.parts[quad] == piece.part) {
      continue;
    }
    undressed.quads.push_back(dressed.quads[quad]);
    if (quad < dressed.sources.size()) {
      undressed.sources.push_back(dressed.sources[quad]);
    }
    if (quad < dressed.parts.size()) {
      undressed.parts.push_back(dressed.parts[quad]);
    }
  }
  return ro::render::DrawVignette(dressed, box, framing).pixels !=
         ro::render::DrawVignette(undressed, box, framing).pixels;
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

std::size_t ArmoryMannequinTurn(std::size_t direction, std::size_t step) noexcept {
  const std::size_t notches = (step + 1) / 2;
  const std::size_t offset =
      step % 2 == 1 ? notches
                    : (ro::render::kDirectionCount - notches) % ro::render::kDirectionCount;
  return (direction + offset) % ro::render::kDirectionCount;
}

ArmoryMannequinView ArmoryMannequinShownView(ro::render::ActorOutfit& outfit, std::size_t animation,
                                             std::size_t direction) {
  std::vector<const ro::render::ActorPiece*> worn;
  for (const ro::render::ActorPiece& piece : outfit.pieces()) {
    if (WornPart(piece.part)) {
      worn.push_back(&piece);
    }
  }
  const auto shown_count = [&outfit, &worn](const ArmoryMannequinView& view) {
    return static_cast<std::size_t>(
        std::ranges::count_if(worn, [&outfit, &view](const ro::render::ActorPiece* piece) {
          return PieceSeen(outfit, *piece, view);
        }));
  };
  ArmoryMannequinView best{.animation = animation, .direction = direction};
  std::size_t best_count = shown_count(best);
  // Ce qui se montre tout entier dans la vue demandée la garde, sans tour.
  if (best_count == worn.size()) {
    return best;
  }
  std::array<std::size_t, 1 + kArmoryMannequinFallbackAnimations.size()> animations{animation};
  std::ranges::copy(kArmoryMannequinFallbackAnimations, animations.begin() + 1);
  for (const std::size_t tried_animation : animations) {
    for (std::size_t step = 0; step < ro::render::kDirectionCount; ++step) {
      const ArmoryMannequinView tried{.animation = tried_animation,
                                      .direction = ArmoryMannequinTurn(direction, step)};
      const std::size_t count = shown_count(tried);
      if (count > best_count) {
        best = tried;
        best_count = count;
        if (best_count == worn.size()) {
          return best;
        }
      }
    }
  }
  return best;
}

ro::render::ActorVignette::Pose ArmoryMannequinPose(ro::render::ActorOutfit& outfit,
                                                    const ro::render::ActorLook& look,
                                                    std::size_t direction) {
  ro::render::ActorVignette::Pose pose = ArmoryMannequinPose(look, direction);
  const ArmoryMannequinView view = ArmoryMannequinShownView(outfit, pose.animation, direction);
  pose.animation = view.animation;
  pose.direction = view.direction;
  pose.held_frame = HeldFrame(outfit, pose.animation, pose.direction);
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
  pose.box = MannequinBox();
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
