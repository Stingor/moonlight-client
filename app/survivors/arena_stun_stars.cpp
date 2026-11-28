#include "survivors/arena_stun_stars.h"

#include <algorithm>
#include <string>

#include "ro/core/log.h"
#include "ro/render/ailment_sprites.h"
#include "ro/render/sleep_bubbles.h"
#include "ro/sim/survivors_state.h"

namespace moonclient {

bool ArenaStunStars::Loaded() {
  if (tried_) return sprite_.has_value() && animation_.has_value();
  tried_ = true;
  const std::string base(ro::render::kStunStarsSpritePath);
  auto spr_bytes = vfs_->Read(base + ".spr");
  auto act_bytes = vfs_->Read(base + ".act");
  if (spr_bytes && act_bytes) {
    auto sprite = ro::formats::SprSprite::Parse(*spr_bytes);
    auto animation = ro::formats::ActAnimation::Parse(*act_bytes);
    if (sprite && animation) {
      sprite_ = std::move(*sprite);
      animation_ = std::move(*animation);
    }
  }
  if (!sprite_.has_value()) {
    ro::core::LogWarning(
        "survivors : sprite des étoiles {} illisible — les étourdis n'en porteront "
        "pas",
        base);
  }
  return sprite_.has_value() && animation_.has_value();
}

void ArenaStunStars::Compose(const ro::sim::SurvivorsField& field, std::span<const HordePose> poses,
                             const GroundOfCell& ground_of, std::uint32_t now_ms) {
  frames_.clear();
  drawn_.clear();
  stunned_serials_.clear();
  for (const ro::sim::SurvivorsFoe& foe : field.foes) {
    if (foe.hp > 0 && field.step < foe.stun_until_step) stunned_serials_.push_back(foe.serial);
  }
  if (stunned_serials_.empty() || !Loaded()) return;
  std::ranges::sort(stunned_serials_);
  // Réservé d'avance : `drawn_` garde l'adresse de chaque composition.
  frames_.reserve(stunned_serials_.size());
  for (const HordePose& pose : poses) {
    if (pose.kind != HordeBodyKind::kFoe ||
        !std::ranges::binary_search(stunned_serials_, pose.sim_id) ||
        frames_.size() == stunned_serials_.size()) {
      continue;
    }
    ro::render::ComposedActor frame = ro::render::ComposeHeldChildSprite(
        *sprite_, *animation_, ro::render::kStunStarsAction, static_cast<float>(now_ms));
    if (frame.quads.empty()) continue;
    frames_.push_back(std::move(frame));
    glm::vec3 above = ground_of(pose.cell);
    above.y += ro::render::kStunStarsRiseUnits;
    drawn_.push_back(ro::render::DrawnActor{
        .actor = &frames_.back(), .ground_position = above, .tint = pose.tint});
  }
}

}  // namespace moonclient
