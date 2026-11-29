// Les événements en cours sur le fil. Voir l'en-tête.

#include "ro/net/server_events.h"

#include <utility>
#include <vector>

#include "ro/core/text.h"
#include "ro/proto/map_packets.h"

#include "frame_apply.h"

namespace ro::net {
namespace {

constexpr std::uint32_t kMsPerSecond = 1000;

}  // namespace

FrameOutcome ApplyServerEventsFrame(const Frame& frame, sim::ServerEvents& events,
                                    std::uint32_t now_ms) {
  if (frame.opcode != proto::ZcMoonlightEvents::kOpcode) {
    return FrameOutcome::kUnhandled;
  }
  return Decoded<proto::ZcMoonlightEvents>(frame, [&events, now_ms](const auto& packet) {
    std::vector<sim::ServerEvent> told;
    told.reserve(packet.entries.size());
    for (const proto::ZcMoonlightEventsSub& entry : packet.entries) {
      if (!sim::IsKnownServerEvent(entry.kind)) {
        continue;
      }
      sim::ServerEvent event{.kind = static_cast<sim::ServerEventKind>(entry.kind),
                             .percent = entry.value,
                             .detail = core::Utf8FromCp1252(entry.detail)};
      if (entry.secondsLeft > 0) {
        event.ends_at_ms = now_ms + entry.secondsLeft * kMsPerSecond;
      }
      told.push_back(std::move(event));
    }
    events.Tell(std::move(told));
    return FrameOutcome::kApplied;
  });
}

}  // namespace ro::net
