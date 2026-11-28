// La carte « Aujourd'hui » de la présence : quel jour elle montre, et le
// prochain palier qu'elle annonce.

#include "ro/ui/attendance_window.h"

#include <vector>

#include <catch2/catch_test_macros.hpp>

using ro::ui::AttendanceDayLook;
using ro::ui::AttendanceDayView;
using ro::ui::AttendanceHeroMode;
using ro::ui::AttendanceHeroOf;
using ro::ui::AttendanceView;

namespace {

constexpr int kCycle = 28;
constexpr int kWeek = 7;

[[nodiscard]] std::vector<AttendanceDayView> Calendar() {
  std::vector<AttendanceDayView> days;
  for (int day = 1; day <= kCycle; ++day) {
    days.push_back(AttendanceDayView{
        .day = day, .look = AttendanceDayLook::kAhead, .milestone = day % kWeek == 0});
  }
  return days;
}

[[nodiscard]] AttendanceView ViewOf(const std::vector<AttendanceDayView>& days, int claimed,
                                    bool today, int reachable) {
  return AttendanceView{.known = true,
                        .days = days,
                        .claimed_days = claimed,
                        .cycle_length = kCycle,
                        .reachable_days = reachable,
                        .claimed_today = today,
                        .can_claim = !today};
}

}  // namespace

TEST_CASE("Présence : la carte montre le jour à réclamer et le prochain palier",
          "[ui][attendance]") {
  const std::vector<AttendanceDayView> days = Calendar();
  const auto hero = AttendanceHeroOf(ViewOf(days, 2, false, kCycle));
  CHECK(hero.mode == AttendanceHeroMode::kClaim);
  CHECK(hero.day == 3);
  CHECK(hero.next_milestone == kWeek);
  CHECK(hero.claims_to_milestone == 5);
}

TEST_CASE("Présence : le jour pris, la carte montre demain", "[ui][attendance]") {
  const std::vector<AttendanceDayView> days = Calendar();
  // Le sixième jour pris : demain est le palier, à la prochaine réclamation.
  const auto hero = AttendanceHeroOf(ViewOf(days, 6, true, kCycle));
  CHECK(hero.mode == AttendanceHeroMode::kTomorrow);
  CHECK(hero.day == kWeek);
  // Le palier que la carte montre déjà n'est pas annoncé deux fois.
  CHECK(hero.next_milestone == 2 * kWeek);
  CHECK(hero.claims_to_milestone == 8);
}

TEST_CASE("Présence : un palier hors d'atteinte ne s'annonce pas", "[ui][attendance]") {
  const std::vector<AttendanceDayView> days = Calendar();
  // Vingt-deux jours pris, vingt-sept au plus : le jour 28 est perdu.
  const auto hero = AttendanceHeroOf(ViewOf(days, 22, false, 27));
  CHECK(hero.day == 23);
  CHECK(hero.next_milestone == 0);
}

TEST_CASE("Présence : un cycle complet n'a plus de jour à montrer", "[ui][attendance]") {
  const std::vector<AttendanceDayView> days = Calendar();
  const auto hero = AttendanceHeroOf(ViewOf(days, kCycle, true, kCycle));
  CHECK(hero.mode == AttendanceHeroMode::kComplete);
  CHECK(hero.day == 0);
  CHECK(hero.next_milestone == 0);
}

TEST_CASE("Présence : en aperçu, le premier jour et le premier palier", "[ui][attendance]") {
  const std::vector<AttendanceDayView> days = Calendar();
  AttendanceView view = ViewOf(days, 0, false, kCycle);
  view.closed = true;
  view.preview = true;
  view.can_claim = false;
  const auto hero = AttendanceHeroOf(view);
  CHECK(hero.mode == AttendanceHeroMode::kPreview);
  CHECK(hero.day == 1);
  CHECK(hero.next_milestone == kWeek);
  CHECK(hero.claims_to_milestone == kWeek);
}
