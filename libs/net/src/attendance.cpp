// La présence sur le fil. Voir l'en-tête.

#include "ro/net/attendance.h"

#include <utility>

#include "ro/proto/attendance_packets.h"
#include "ro/proto/map_packets.h"

#include "frame_apply.h"
#include "send_encoded.h"

namespace ro::net {
namespace {

// Le dernier résultat que le serveur écrive ; au-delà, un simple état.
constexpr std::uint8_t kLastResult =
    static_cast<std::uint8_t>(sim::AttendanceResult::kCollectedByMail);

constexpr std::uint8_t kMilestoneFlag = 0x01;
constexpr std::uint8_t kEventPointsFlag = 0x02;

[[nodiscard]] sim::AttendanceSnapshot SnapshotOf(const proto::ZcMoonlightAttendance& packet) {
  sim::AttendanceSnapshot state;
  state.open_asked = packet.open != 0;
  state.result = packet.result <= kLastResult ? static_cast<sim::AttendanceResult>(packet.result)
                                              : sim::AttendanceResult::kState;
  state.cycle_length = packet.cycleLength;
  state.claimed_days = packet.claimedDays;
  state.claimed_today = packet.claimedToday != 0;
  state.days_left = packet.daysLeft;
  state.web_charges_left = packet.webChargesLeft;
  state.web_charges_max = packet.webChargesMax;
  state.web_claimed_mask = packet.webClaimedMask;
  state.web_pending_mask = packet.webPendingMask;
  state.web_pending_count = packet.webPendingCount;
  state.seconds_until_reset = packet.secondsUntilReset;
  state.cycle_start_yyyymmdd = packet.cycleStart;
  state.rewards.reserve(packet.entries.size());
  for (const proto::ZcMoonlightAttendanceSub& entry : packet.entries) {
    state.rewards.push_back(
        sim::AttendanceReward{.day = entry.day,
                              .milestone = (entry.flags & kMilestoneFlag) != 0,
                              .event_points = (entry.flags & kEventPointsFlag) != 0,
                              .item_id = entry.itemId,
                              .amount = entry.amount});
  }
  return state;
}

}  // namespace

FrameOutcome ApplyAttendanceFrame(const Frame& frame, sim::Attendance& attendance,
                                  std::uint32_t now_ms) {
  if (frame.opcode != proto::ZcMoonlightAttendance::kOpcode) {
    return FrameOutcome::kUnhandled;
  }
  return Decoded<proto::ZcMoonlightAttendance>(frame, [&attendance, now_ms](const auto& packet) {
    attendance.TellState(SnapshotOf(packet), now_ms);
    return FrameOutcome::kApplied;
  });
}

core::Result<void> RequestAttendance(Connection& link) {
  return SendEncoded(link, proto::Encode(proto::AttendanceOpenRequest{}));
}

core::Result<void> ClaimAttendance(Connection& link, sim::Attendance& attendance) {
  if (!attendance.CanClaim()) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "aucun jour de présence à réclamer");
  }
  core::Result<void> sent = SendEncoded(link, proto::Encode(proto::AttendanceClaimRequest{}));
  if (sent) {
    attendance.MarkClaimSent();
  }
  return sent;
}

core::Result<void> CollectAttendance(Connection& link, sim::Attendance& attendance) {
  if (!attendance.CanCollect()) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "aucune récompense du site à récupérer");
  }
  core::Result<void> sent = SendEncoded(link, proto::Encode(proto::AttendanceCollectRequest{}));
  if (sent) {
    attendance.MarkClaimSent();
  }
  return sent;
}

}  // namespace ro::net
