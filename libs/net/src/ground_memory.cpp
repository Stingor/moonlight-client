#include "ro/net/ground_memory.h"

#include "ro/proto/map_packets.h"

#include "frame_apply.h"

namespace ro::net {
namespace {

constexpr std::int64_t kMsPerAgeUnit = 100;
constexpr std::uint8_t kDirections = 8;

}  // namespace

FrameOutcome ApplyGroundMemoryFrame(const Frame& frame, sim::GroundMemory& memory,
                                    std::uint32_t now_ms) {
  if (frame.opcode == proto::ZcMoonlightWeather::kOpcode) {
    return Decoded<proto::ZcMoonlightWeather>(frame, [&memory](const auto& packet) {
      memory.weather = sim::WeatherAges{.snow_ms = packet.snowMs, .rain_ms = packet.rainMs};
      return FrameOutcome::kApplied;
    });
  }
  if (frame.opcode != proto::ZcMoonlightGroundMarks::kOpcode) {
    return FrameOutcome::kUnhandled;
  }
  return Decoded<proto::ZcMoonlightGroundMarks>(frame, [&memory, now_ms](const auto& packet) {
    for (const proto::ZcMoonlightGroundMarksSub& entry : packet.entries) {
      if (entry.kind > static_cast<std::uint8_t>(sim::RememberedMarkKind::kStruckSkill) ||
          entry.dir >= kDirections) {
        continue;
      }
      memory.marks.push_back(sim::RememberedMark{
          .cell_x = entry.x,
          .cell_y = entry.y,
          .born_ms = std::int64_t{now_ms} - std::int64_t{entry.ageDs} * kMsPerAgeUnit,
          .kind = static_cast<sim::RememberedMarkKind>(entry.kind),
          .direction = entry.dir,
          .subject = entry.what});
    }
    return FrameOutcome::kApplied;
  });
}

}  // namespace ro::net
