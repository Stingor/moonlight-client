#include "world/jump_tuning.h"

#include <algorithm>
#include <cstdint>

namespace moonclient {
namespace {

[[nodiscard]] int MsOf(std::uint32_t ms) { return static_cast<int>(ms); }

[[nodiscard]] std::uint32_t MsOf(int ms) { return static_cast<std::uint32_t>(std::max(ms, 0)); }

}  // namespace

ro::sim::JumpShape TunedJumpShape(ro::ui::StaffJumpShape& staff_jump, bool staff_tools) {
  const ro::sim::JumpShape game;
  if (!staff_tools || !staff_jump.tuned || staff_jump.reset_asked) {
    staff_jump.reset_asked = false;
    staff_jump.crest_units = game.crest_units;
    staff_jump.crouch_ms = MsOf(game.crouch_ms);
    staff_jump.push_ms = MsOf(game.push_ms);
    staff_jump.landing_ms = MsOf(game.landing_ms);
    staff_jump.impact_ms = MsOf(game.impact_ms);
    staff_jump.crouch_height = game.crouch_height;
    staff_jump.push_height = game.push_height;
    staff_jump.fall_height = game.fall_height;
    staff_jump.landing_height = game.landing_height;
    staff_jump.volume_keeping = game.volume_keeping;
    staff_jump.shadow_shrink_at_crest = game.shadow_shrink_at_crest;
    return game;
  }
  return {.crest_units = staff_jump.crest_units,
          .crouch_ms = MsOf(staff_jump.crouch_ms),
          .push_ms = MsOf(staff_jump.push_ms),
          .landing_ms = MsOf(staff_jump.landing_ms),
          .impact_ms = MsOf(staff_jump.impact_ms),
          .crouch_height = staff_jump.crouch_height,
          .push_height = staff_jump.push_height,
          .fall_height = staff_jump.fall_height,
          .landing_height = staff_jump.landing_height,
          .volume_keeping = staff_jump.volume_keeping,
          .shadow_shrink_at_crest = staff_jump.shadow_shrink_at_crest};
}

}  // namespace moonclient
