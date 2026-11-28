#include "survivors/arena_devotion_links.h"

#include <cstddef>
#include <cstdint>
#include <optional>

#include "ro/sim/survivors_run.h"

#include "effects/effect_draw_gate.h"
#include "effects/effect_node_view.h"

namespace moonclient {
namespace {

// LES DEUX BOUTS DE CHAQUE TRAIT, des acteurs du monde privé des effets, un de
// chaque par protégé : le proche se tient sur le protecteur, le lointain sur le
// protégé. Loin des orbes, qui comptent depuis le héros, et sous les lueurs des
// cartes.
constexpr std::uint32_t kFirstNearEndActorId = 0x30000000U;
constexpr std::uint32_t kFirstFarEndActorId = kFirstNearEndActorId + ro::sim::kMostHeroes;

[[nodiscard]] std::uint32_t NearEndOf(std::size_t ward_index) {
  return kFirstNearEndActorId + static_cast<std::uint32_t>(ward_index);
}

[[nodiscard]] std::uint32_t FarEndOf(std::size_t ward_index) {
  return kFirstFarEndActorId + static_cast<std::uint32_t>(ward_index);
}

// L'orientation que le trait reçoit de son porteur : aucune, il se tend d'un
// point à l'autre.
constexpr float kLinkFacingDegrees = 0.0F;

}  // namespace

void ArenaDevotionLinks::Keep(const ro::sim::SurvivorsField& field, const GroundOf& ground_of,
                              EffectNodesInPlay& nodes, bool shown) {
  for (std::size_t ward = 0; ward < guard_of_.size(); ++ward) {
    const std::optional<std::size_t> guard = shown && ward < ro::sim::HeroCount(field)
                                                 ? ro::sim::DevotionGuardOf(field, ward)
                                                 : std::nullopt;
    if (guard != guard_of_[ward]) {
      if (guard_of_[ward].has_value()) nodes.StopEffect(kDevotionLinkEffect, NearEndOf(ward));
      guard_of_[ward] = guard;
      if (guard.has_value()) {
        static_cast<void>(nodes.PlayProcedural(
            kDevotionLinkEffect, ground_of(ro::sim::HeroAt(field, *guard).position),
            ground_of(ro::sim::HeroAt(field, ward).position), kLinkFacingDegrees, NearEndOf(ward),
            kRawEffectParam, 0, 0, 0.0F, FarEndOf(ward)));
      }
    }
    if (!guard_of_[ward].has_value()) continue;
    nodes.FollowActor(NearEndOf(ward), ground_of(ro::sim::HeroAt(field, *guard_of_[ward]).position),
                      kLinkFacingDegrees);
    nodes.FollowActor(FarEndOf(ward), ground_of(ro::sim::HeroAt(field, ward).position),
                      kLinkFacingDegrees);
  }
}

}  // namespace moonclient
