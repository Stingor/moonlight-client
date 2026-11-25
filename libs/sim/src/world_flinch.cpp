#include <cstdint>
#include <optional>

#include "ro/sim/movement.h"
#include "ro/sim/walk_path.h"
#include "ro/sim/world.h"

namespace ro::sim {

void World::PendFlinchHalt(const Strike& strike) {
  const std::uint32_t delay_ms = strike_landing_ ? strike_landing_(*this, strike) : 0;
  const std::uint32_t lands_ms = strike.started_ms + delay_ms;
  const auto [due, fresh] = flinch_halt_due_ms_.try_emplace(strike.target, lands_ms);
  if (!fresh && lands_ms < due->second) {
    due->second = lands_ms;
  }
  // Sans instant d'impact, le coup touche à son arrivée.
  if (delay_ms == 0) {
    LandFlinchHalts(strike.started_ms);
  }
}

void World::LandFlinchHalts(std::uint32_t now_ms) {
  for (auto due = flinch_halt_due_ms_.begin(); due != flinch_halt_due_ms_.end();) {
    const std::uint32_t lands_ms = due->second;
    if (now_ms < lands_ms) {
      ++due;
      continue;
    }
    const auto target = actors_.find(due->first);
    due = flinch_halt_due_ms_.erase(due);
    if (target == actors_.end() || !target->second.movement.has_value()) {
      continue;
    }
    Actor& actor = target->second;
    if (actor.movement_started_ms > lands_ms) {
      continue;
    }
    const CellMovement& movement = *actor.movement;
    const std::optional<WalkPath> found =
        walk_map_ != nullptr ? FindWalkPath(*walk_map_, movement.from, movement.to) : std::nullopt;
    const WalkPath path = found.has_value() ? *found : StraightWalkPath(movement.from, movement.to);
    // Là où l'acteur se trouvait QUAND le coup a touché, et non au battement
    // qui le constate : un battement en retard ne le fait pas glisser plus loin.
    Halt(actor, StoppedCell(actor, path, lands_ms));
  }
}

}  // namespace ro::sim
