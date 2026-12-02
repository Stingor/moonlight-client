#include "game/debug_console_route.h"

#include <array>
#include <optional>

#include "ro/sim/world.h"

#include "debug/debug_console.h"
#include "debug/glide_watch.h"
#include "game/companion_ai_stage.h"
#include "game/game_pieces.h"
#include "game/quest_stage.h"

namespace moonclient {

void ServeDebugConsole(GamePieces& pieces, ro::ui::StaffToolsState& staff_tools, bool staff_allowed,
                       const ro::sim::World& world, const ro::net::FrameTally& frames,
                       std::uint32_t now_ms) {
  using ro::sim::AiCompanion;
  const CompanionAiStage& companions = *pieces.companion_ai;
  DebugConsole& console = *pieces.debug_console;
  const std::array<DebugCompanion, 2> seen = {
      DebugCompanion{.name = "homunculus",
                     .actor_id = companions.actor_of(AiCompanion::kHomunculus),
                     .brain = &companions.brain_of(AiCompanion::kHomunculus)},
      DebugCompanion{.name = "mercenary",
                     .actor_id = companions.actor_of(AiCompanion::kMercenary),
                     .brain = &companions.brain_of(AiCompanion::kMercenary)}};
  console.Serve(staff_tools.look.debug_console && staff_allowed,
                DebugSources{.world = &world,
                             .frames = &frames,
                             .companions = seen,
                             .glide_watch = &*pieces.glide_watch,
                             .quests = &pieces.quests->log(),
                             .now_ms = now_ms});
  const std::optional<std::uint16_t> port = console.port();
  staff_tools.debug_console_port = port.has_value() ? *port : 0;
  staff_tools.debug_console_connected = console.connected();
  staff_tools.debug_console_failure = console.failure();
}

}  // namespace moonclient
