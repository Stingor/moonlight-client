// La présence. Voir l'en-tête.

#include "ro/sim/attendance.h"

#include <algorithm>
#include <utility>

namespace ro::sim {
namespace {

constexpr std::uint32_t kMsPerSecond = 1000;

}  // namespace

std::uint8_t ReachableDays(const AttendanceSnapshot& state) noexcept {
  // Le jour courant ne compte plus s'il est déjà pris.
  const int claimable_left = std::max(0, state.days_left - (state.claimed_today ? 1 : 0));
  return static_cast<std::uint8_t>(
      std::min<int>(state.cycle_length, state.claimed_days + claimable_left));
}

AttendanceDayState DayStateOf(const AttendanceSnapshot& state, std::uint8_t day) noexcept {
  if (day >= 1 && day <= state.claimed_days) {
    const std::uint32_t bit = 1U << static_cast<unsigned>(day - 1);
    if ((state.web_pending_mask & bit) != 0) {
      return AttendanceDayState::kToCollect;
    }
    return (state.web_claimed_mask & bit) != 0 ? AttendanceDayState::kClaimedOnWeb
                                               : AttendanceDayState::kClaimedInGame;
  }
  if (day > ReachableDays(state)) {
    return AttendanceDayState::kOutOfReach;
  }
  if (day == state.claimed_days + 1 && !state.claimed_today) {
    return AttendanceDayState::kToday;
  }
  return AttendanceDayState::kAhead;
}

void Attendance::TellState(AttendanceSnapshot state, std::uint32_t now_ms) {
  if (state.open_asked) {
    ++opening_seq_;
  }
  state_ = std::move(state);
  received_at_ms_ = now_ms;
  ++state_seq_;
  waiting_ = false;
}

bool Attendance::CanClaim() const noexcept {
  return state_.has_value() && !waiting_ && !state_->claimed_today &&
         state_->result != AttendanceResult::kClosed &&
         DayStateOf(*state_, static_cast<std::uint8_t>(state_->claimed_days + 1)) ==
             AttendanceDayState::kToday;
}

bool Attendance::CanCollect() const noexcept {
  return state_.has_value() && !waiting_ && state_->web_pending_count > 0;
}

std::uint32_t Attendance::SecondsUntilReset(std::uint32_t now_ms) const noexcept {
  if (!state_.has_value()) {
    return 0;
  }
  const std::uint32_t elapsed_s = (now_ms - received_at_ms_) / kMsPerSecond;
  return elapsed_s >= state_->seconds_until_reset ? 0 : state_->seconds_until_reset - elapsed_s;
}

void Attendance::Reset() noexcept {
  state_.reset();
  received_at_ms_ = 0;
  waiting_ = false;
}

}  // namespace ro::sim
