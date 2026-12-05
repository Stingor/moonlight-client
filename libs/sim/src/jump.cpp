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

// Les hauteurs du corps, en part de sa hauteur debout, au bout de chaque
// phase : tassé au décollage, étiré en poussant, étiré en retombant, écrasé à
// la réception.
constexpr float kCrouchHeight = 0.82F;
constexpr float kPushHeight = 1.10F;
constexpr float kFallHeight = 1.06F;
constexpr float kLandingHeight = 0.88F;

// Le temps que met le corps tassé à s'étirer en quittant le sol.
constexpr std::uint32_t kPushMs = 30;
// Le temps que met le corps à s'écraser en touchant le sol ; le reste de la
// réception le redresse.
constexpr std::uint32_t kImpactMs = 20;

// LA LARGEUR SUIT LA HAUTEUR À CETTE PUISSANCE, en sens contraire : 0 laisse la
// largeur intacte, 1 garde l'aire du sprite. Entre les deux, le corps
// s'élargit sans paraître enfler.
constexpr float kVolumeKeeping = 0.6F;

// La part de sa taille que l'ombre perd quand le corps est au sommet.
constexpr float kShadowShrinkAtCrest = 0.45F;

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

[[nodiscard]] float HeightScaleAt(std::uint32_t elapsed_ms) {
  constexpr std::uint32_t kPushedMs = kJumpCrouchMs + kPushMs;
  constexpr std::uint32_t kImpactedMs = kJumpTouchdownMs + kImpactMs;
  if (elapsed_ms < kJumpCrouchMs) {
    return Between(1.0F, kCrouchHeight, EaseOut(PartOf(elapsed_ms, 0, kJumpCrouchMs)));
  }
  if (elapsed_ms < kPushedMs) {
    return Between(kCrouchHeight, kPushHeight,
                   Smooth(PartOf(elapsed_ms, kJumpCrouchMs, kPushedMs)));
  }
  if (elapsed_ms < kJumpCrestMs) {
    return Between(kPushHeight, 1.0F, Smooth(PartOf(elapsed_ms, kPushedMs, kJumpCrestMs)));
  }
  if (elapsed_ms < kJumpTouchdownMs) {
    return Between(1.0F, kFallHeight, Smooth(PartOf(elapsed_ms, kJumpCrestMs, kJumpTouchdownMs)));
  }
  if (elapsed_ms < kImpactedMs) {
    return Between(kFallHeight, kLandingHeight,
                   Smooth(PartOf(elapsed_ms, kJumpTouchdownMs, kImpactedMs)));
  }
  return Between(kLandingHeight, 1.0F, EaseOut(PartOf(elapsed_ms, kImpactedMs, kJumpDurationMs)));
}

}  // namespace

bool Airborne(const Actor& actor, std::uint32_t now_ms) {
  return actor.jump_since_ms.has_value() && now_ms >= *actor.jump_since_ms &&
         now_ms - *actor.jump_since_ms < kJumpDurationMs;
}

float JumpLiftAt(const Actor& actor, std::uint32_t now_ms) {
  if (!Airborne(actor, now_ms)) {
    return 0.0F;
  }
  const std::uint32_t elapsed_ms = now_ms - *actor.jump_since_ms;
  if (elapsed_ms <= kJumpCrouchMs || elapsed_ms >= kJumpTouchdownMs) {
    return 0.0F;
  }
  const float progress = PartOf(elapsed_ms, kJumpCrouchMs, kJumpTouchdownMs);
  return kJumpCrestUnits * kParabolaPeakFactor * progress * (1.0F - progress);
}

JumpStretch JumpStretchAt(const Actor& actor, std::uint32_t now_ms) {
  if (!Airborne(actor, now_ms)) {
    return {};
  }
  const float height_scale = HeightScaleAt(now_ms - *actor.jump_since_ms);
  return {
      .height_scale = height_scale,
      .width_scale = std::pow(height_scale, -kVolumeKeeping),
      .shadow_scale = 1.0F - (kShadowShrinkAtCrest * JumpLiftAt(actor, now_ms) / kJumpCrestUnits)};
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
