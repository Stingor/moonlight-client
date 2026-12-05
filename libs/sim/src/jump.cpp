// Le saut cosmétique. Voir l'en-tête.

#include "ro/sim/jump.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "ro/sim/world.h"

namespace ro::sim {
namespace {

// `4t(1 − t)` vaut zéro au départ et à l'arrivée, et un au milieu de l'arc.
constexpr float kParabolaPeakFactor = 4.0F;

// LE PLUS LONG TASSEMENT ET LA PLUS LONGUE RÉCEPTION : chacun un tiers du saut,
// pour qu'il reste toujours un arc en l'air.
constexpr std::uint32_t kLongestGroundPhaseMs = kJumpDurationMs / 3;

// Les instants qui bornent les phases d'un saut, depuis son début.
struct JumpTimeline {
  std::uint32_t crouched_ms = 0;
  std::uint32_t pushed_ms = 0;
  std::uint32_t crest_ms = 0;
  std::uint32_t touchdown_ms = 0;
  std::uint32_t impacted_ms = 0;
};

// LES PHASES DE `shape`, ramenées à des bornes où chacune dure au moins une
// milliseconde et où elles se suivent dans l'ordre.
[[nodiscard]] JumpTimeline TimelineOf(const JumpShape& shape) {
  JumpTimeline timeline;
  timeline.crouched_ms = std::min(shape.crouch_ms, kLongestGroundPhaseMs);
  const std::uint32_t landing_ms = std::clamp(shape.landing_ms, 2U, kLongestGroundPhaseMs);
  timeline.touchdown_ms = kJumpDurationMs - landing_ms;
  timeline.crest_ms = (timeline.crouched_ms + timeline.touchdown_ms) / 2;
  timeline.pushed_ms = timeline.crouched_ms +
                       std::clamp(shape.push_ms, 1U, timeline.crest_ms - timeline.crouched_ms - 1);
  timeline.impacted_ms = timeline.touchdown_ms + std::clamp(shape.impact_ms, 1U, landing_ms - 1);
  return timeline;
}

[[nodiscard]] float Clamped(float progress) { return std::clamp(progress, 0.0F, 1.0F); }

// Rapide au départ, posé à l'arrivée.
[[nodiscard]] float EaseOut(float progress) {
  const float left = 1.0F - Clamped(progress);
  return 1.0F - (left * left);
}

// Lent aux deux bouts.
[[nodiscard]] float Smooth(float progress) {
  const float clamped = Clamped(progress);
  return clamped * clamped * (3.0F - (2.0F * clamped));
}

[[nodiscard]] float Between(float from, float to, float weight) {
  return from + ((to - from) * weight);
}

// La part écoulée de `elapsed_ms` entre `from_ms` et `to_ms`.
[[nodiscard]] float PartOf(std::uint32_t elapsed_ms, std::uint32_t from_ms, std::uint32_t to_ms) {
  return static_cast<float>(elapsed_ms - from_ms) / static_cast<float>(to_ms - from_ms);
}

[[nodiscard]] float HeightScaleAt(std::uint32_t elapsed_ms, const JumpShape& shape,
                                  const JumpTimeline& at) {
  if (elapsed_ms < at.crouched_ms) {
    return Between(1.0F, shape.crouch_height, EaseOut(PartOf(elapsed_ms, 0, at.crouched_ms)));
  }
  // LA POUSSÉE PART DE LA HAUTEUR ATTEINTE : sans tassement, le corps debout.
  if (elapsed_ms < at.pushed_ms) {
    const float pushed_from = at.crouched_ms > 0 ? shape.crouch_height : 1.0F;
    return Between(pushed_from, shape.push_height,
                   Smooth(PartOf(elapsed_ms, at.crouched_ms, at.pushed_ms)));
  }
  if (elapsed_ms < at.crest_ms) {
    return Between(shape.push_height, 1.0F, Smooth(PartOf(elapsed_ms, at.pushed_ms, at.crest_ms)));
  }
  if (elapsed_ms < at.touchdown_ms) {
    return Between(1.0F, shape.fall_height,
                   Smooth(PartOf(elapsed_ms, at.crest_ms, at.touchdown_ms)));
  }
  if (elapsed_ms < at.impacted_ms) {
    return Between(shape.fall_height, shape.landing_height,
                   Smooth(PartOf(elapsed_ms, at.touchdown_ms, at.impacted_ms)));
  }
  return Between(shape.landing_height, 1.0F,
                 EaseOut(PartOf(elapsed_ms, at.impacted_ms, kJumpDurationMs)));
}

}  // namespace

bool Airborne(const Actor& actor, std::uint32_t now_ms) {
  return actor.jump_since_ms.has_value() && now_ms >= *actor.jump_since_ms &&
         now_ms - *actor.jump_since_ms < kJumpDurationMs;
}

float JumpLiftAt(const Actor& actor, std::uint32_t now_ms, const JumpShape& shape) {
  if (!Airborne(actor, now_ms)) {
    return 0.0F;
  }
  const JumpTimeline at = TimelineOf(shape);
  const std::uint32_t elapsed_ms = now_ms - *actor.jump_since_ms;
  if (elapsed_ms <= at.crouched_ms || elapsed_ms >= at.touchdown_ms) {
    return 0.0F;
  }
  const float progress = PartOf(elapsed_ms, at.crouched_ms, at.touchdown_ms);
  return shape.crest_units * kParabolaPeakFactor * progress * (1.0F - progress);
}

JumpStretch JumpStretchAt(const Actor& actor, std::uint32_t now_ms, const JumpShape& shape) {
  if (!Airborne(actor, now_ms)) {
    return {};
  }
  const float height_scale = HeightScaleAt(now_ms - *actor.jump_since_ms, shape, TimelineOf(shape));
  // L'ombre rétrécit en part de la hauteur du sommet : un arc plus haut ne
  // l'efface pas davantage à son sommet.
  const float crest_share =
      shape.crest_units > 0.0F ? JumpLiftAt(actor, now_ms, shape) / shape.crest_units : 0.0F;
  return {.height_scale = height_scale,
          .width_scale = std::pow(height_scale, -shape.volume_keeping),
          .shadow_scale = 1.0F - (shape.shadow_shrink_at_crest * crest_share)};
}

bool World::RecordJump(std::uint32_t id, std::uint32_t since_ms) {
  const auto found = actors_.find(id);
  if (found == actors_.end() || Airborne(found->second, since_ms)) {
    return false;
  }
  found->second.jump_since_ms = since_ms;
  return true;
}

}  // namespace ro::sim
