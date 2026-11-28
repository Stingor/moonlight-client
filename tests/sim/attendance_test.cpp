// La présence : l'état de chaque case d'après le cycle, la porte de la
// réclamation, et le compte à rebours.

#include "ro/sim/attendance.h"

#include <cstdint>

#include <catch2/catch_test_macros.hpp>

using ro::sim::Attendance;
using ro::sim::AttendanceDayState;
using ro::sim::AttendanceResult;
using ro::sim::AttendanceSnapshot;
using ro::sim::DayStateOf;
using ro::sim::ReachableDays;

namespace {

constexpr std::uint8_t kCycle = 28;

[[nodiscard]] AttendanceSnapshot StateOf(std::uint8_t claimed, bool today, std::uint8_t days_left) {
  AttendanceSnapshot state;
  state.cycle_length = kCycle;
  state.claimed_days = claimed;
  state.claimed_today = today;
  state.days_left = days_left;
  return state;
}

}  // namespace

TEST_CASE("Présence : un cycle à ouvrir atteint tout, et sa première case est la réclamable",
          "[sim][attendance]") {
  const AttendanceSnapshot fresh = StateOf(0, false, kCycle);
  CHECK(ReachableDays(fresh) == kCycle);
  CHECK(DayStateOf(fresh, 1) == AttendanceDayState::kToday);
  CHECK(DayStateOf(fresh, 2) == AttendanceDayState::kAhead);
  CHECK(DayStateOf(fresh, kCycle) == AttendanceDayState::kAhead);
}

TEST_CASE("Présence : un jour manqué met la dernière case hors d'atteinte", "[sim][attendance]") {
  // Troisième jour du cycle, une seule récompense prise : un jour est perdu.
  const AttendanceSnapshot state = StateOf(1, false, kCycle - 2);
  CHECK(ReachableDays(state) == kCycle - 1);
  CHECK(DayStateOf(state, 2) == AttendanceDayState::kToday);
  CHECK(DayStateOf(state, kCycle - 1) == AttendanceDayState::kAhead);
  CHECK(DayStateOf(state, kCycle) == AttendanceDayState::kOutOfReach);
}

TEST_CASE("Présence : le jour pris ne compte plus parmi les réclamables", "[sim][attendance]") {
  const AttendanceSnapshot state = StateOf(3, true, kCycle - 2);
  CHECK(ReachableDays(state) == kCycle);
  CHECK(DayStateOf(state, 3) == AttendanceDayState::kClaimedInGame);
  CHECK(DayStateOf(state, 4) == AttendanceDayState::kAhead);
}

TEST_CASE("Présence : une récompense prise sur le site le dit", "[sim][attendance]") {
  AttendanceSnapshot state = StateOf(3, false, kCycle - 3);
  state.web_claimed_mask = 1U << 1U;
  CHECK(DayStateOf(state, 1) == AttendanceDayState::kClaimedInGame);
  CHECK(DayStateOf(state, 2) == AttendanceDayState::kClaimedOnWeb);
}

TEST_CASE("Présence : la porte de la réclamation", "[sim][attendance]") {
  Attendance attendance;
  CHECK_FALSE(attendance.CanClaim());
  attendance.TellState(StateOf(0, false, kCycle), 0);
  CHECK(attendance.CanClaim());
  attendance.MarkClaimSent();
  CHECK_FALSE(attendance.CanClaim());
  // LA RÉPONSE lève l'attente ; le jour est pris.
  attendance.TellState(StateOf(1, true, kCycle), 0);
  CHECK_FALSE(attendance.waiting());
  CHECK_FALSE(attendance.CanClaim());
  // FERMÉE, la présence ne se réclame pas.
  AttendanceSnapshot closed = StateOf(0, false, kCycle);
  closed.result = AttendanceResult::kClosed;
  attendance.TellState(closed, 0);
  CHECK_FALSE(attendance.CanClaim());
}

TEST_CASE("Présence : l'ouverture et le compte à rebours", "[sim][attendance]") {
  Attendance attendance;
  AttendanceSnapshot state = StateOf(0, false, kCycle);
  state.seconds_until_reset = 90;
  attendance.TellState(state, 1000);
  CHECK(attendance.opening_seq() == 0);
  CHECK(attendance.SecondsUntilReset(1000) == 90);
  CHECK(attendance.SecondsUntilReset(31'000) == 60);
  CHECK(attendance.SecondsUntilReset(200'000) == 0);
  state.open_asked = true;
  attendance.TellState(state, 0);
  CHECK(attendance.opening_seq() == 1);
}
